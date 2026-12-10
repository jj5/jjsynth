#include "audio.h"

#include "stm32g4xx.h"
#include "synth.h"

// Both channels per frame, as DHR12RD wants them: left in bits 11:0, right
// in bits 27:16
static uint32_t dma_buf[2 * AUDIO_BLOCK];

volatile uint32_t audio_load_max;

// Values from ST's LL drivers (LL_DMAMUX_REQ_DAC1_CH1, LL_DAC_TRIG_EXT_TIM6_TRGO)
#define DMAMUX_REQ_DAC1_CH1 6u
#define DAC_TSEL_TIM6_TRGO  7u

void audio_init(void) {

  RCC->AHB1ENR |= RCC_AHB1ENR_DMA1EN | RCC_AHB1ENR_DMAMUX1EN;
  RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN | RCC_AHB2ENR_DAC1EN;
  RCC->APB1ENR1 |= RCC_APB1ENR1_TIM6EN;
  (void)RCC->APB1ENR1;

  // Cycle counter, for measuring render time
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
  DWT->CYCCNT = 0;
  DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

  // PA4, PA5 analog (the reset state, but make sure)
  GPIOA->MODER |= (3u << (4 * 2)) | (3u << (5 * 2));

  // Start from silence: mid-scale on both channels
  for (unsigned i = 0; i < 2 * AUDIO_BLOCK; i++) { dma_buf[i] = (2048u << 16) | 2048u; }

  // DAC: both channels buffered onto their pins (MODE = 0), triggered by
  // TIM6; channel 1's DMA request writes both channels through DHR12RD.
  // HFSEL is required with the AHB clock above 160 MHz.
  DAC1->MCR = (DAC1->MCR & ~(DAC_MCR_HFSEL | DAC_MCR_MODE1 | DAC_MCR_MODE2)) | DAC_MCR_HFSEL_1;
  DAC1->CR =
    (DAC_TSEL_TIM6_TRGO << DAC_CR_TSEL1_Pos) | DAC_CR_TEN1 | DAC_CR_DMAEN1 |
    (DAC_TSEL_TIM6_TRGO << DAC_CR_TSEL2_Pos) | DAC_CR_TEN2;
  DAC1->CR |= DAC_CR_EN1 | DAC_CR_EN2;
  while ((DAC1->SR & (DAC_SR_DAC1RDY | DAC_SR_DAC2RDY)) != (DAC_SR_DAC1RDY | DAC_SR_DAC2RDY)) {}
  DAC1->DHR12RD = dma_buf[0];

  // DMA1 channel 1 (DMAMUX channel 0): memory to DAC, 32-bit, circular,
  // interrupting at half and full so each half can be refilled
  DMAMUX1_Channel0->CCR = DMAMUX_REQ_DAC1_CH1;
  DMA1_Channel1->CPAR = (uint32_t)&DAC1->DHR12RD;
  DMA1_Channel1->CMAR = (uint32_t)dma_buf;
  DMA1_Channel1->CNDTR = 2 * AUDIO_BLOCK;
  DMA1_Channel1->CCR =
    DMA_CCR_MSIZE_1 | DMA_CCR_PSIZE_1 | DMA_CCR_MINC | DMA_CCR_CIRC |
    DMA_CCR_DIR | DMA_CCR_HTIE | DMA_CCR_TCIE | DMA_CCR_PL_1;

  // Below USB, so USB is never held up by rendering
  NVIC_SetPriority(DMA1_Channel1_IRQn, 2);
  NVIC_EnableIRQ(DMA1_Channel1_IRQn);

  DMA1_Channel1->CCR |= DMA_CCR_EN;

  // TIM6: update event at the sample rate, sent out as TRGO
  TIM6->PSC = 0;
  TIM6->ARR = AUDIO_TIMER_PERIOD - 1;
  TIM6->CR2 = TIM_CR2_MMS_1;
  TIM6->EGR = TIM_EGR_UG;
  TIM6->CR1 = TIM_CR1_CEN;

}

void DMA1_Channel1_IRQHandler(void) {

  uint32_t isr = DMA1->ISR;
  uint32_t *half;

  if (isr & DMA_ISR_HTIF1) {

    DMA1->IFCR = DMA_IFCR_CHTIF1;
    half = &dma_buf[0];

  }
  else if (isr & DMA_ISR_TCIF1) {

    DMA1->IFCR = DMA_IFCR_CTCIF1;
    half = &dma_buf[AUDIO_BLOCK];

  }
  else {

    DMA1->IFCR = DMA_IFCR_CGIF1;
    return;

  }

  uint32_t start = DWT->CYCCNT;

  synth_render(half, AUDIO_BLOCK);

  uint32_t load = (DWT->CYCCNT - start) * 1000u / (AUDIO_BLOCK * AUDIO_TIMER_PERIOD);
  if (load > audio_load_max) { audio_load_max = load; }

}
