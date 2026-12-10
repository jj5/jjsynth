#include "clock.h"

#include "stm32g4xx.h"

static volatile uint32_t ms_ticks;

void SysTick_Handler(void) {

  ms_ticks++;

}

uint32_t clock_ms(void) {

  return ms_ticks;

}

// 8 MHz HSE / M2 * N85 / R2 = 170 MHz, following RM0440 section 6.1.5 for
// running above 150 MHz (voltage range 1 boost mode, AHB/2 while switching)
void clock_init(void) {

  // Voltage range 1 boost mode, needed above 150 MHz
  RCC->APB1ENR1 |= RCC_APB1ENR1_PWREN;
  (void)RCC->APB1ENR1;
  PWR->CR5 &= ~PWR_CR5_R1MODE;

  // External 8 MHz crystal
  RCC->CR |= RCC_CR_HSEON;
  while (!(RCC->CR & RCC_CR_HSERDY)) {}

  // Main PLL: VCO = 8 MHz / 2 * 85 = 340 MHz, R output = 340 / 2 = 170 MHz
  RCC->PLLCFGR =
    RCC_PLLCFGR_PLLSRC_HSE |
    ((2 - 1) << RCC_PLLCFGR_PLLM_Pos) |
    (85 << RCC_PLLCFGR_PLLN_Pos) |
    (0 << RCC_PLLCFGR_PLLR_Pos) |  // 0 means divide by 2
    RCC_PLLCFGR_PLLREN;
  RCC->CR |= RCC_CR_PLLON;
  while (!(RCC->CR & RCC_CR_PLLRDY)) {}

  // 4 flash wait states at 170 MHz, with prefetch and caches. Modify rather
  // than assign: ACR also holds DBG_SWEN, and clearing it locks out SWD.
  FLASH->ACR = (FLASH->ACR & ~FLASH_ACR_LATENCY) |
    FLASH_ACR_LATENCY_4WS | FLASH_ACR_PRFTEN | FLASH_ACR_ICEN | FLASH_ACR_DCEN | FLASH_ACR_DBG_SWEN;
  while ((FLASH->ACR & FLASH_ACR_LATENCY) != FLASH_ACR_LATENCY_4WS) {}

  // Switch to the PLL with AHB at /2, then after at least 1 us go to /1
  RCC->CFGR = (RCC->CFGR & ~(RCC_CFGR_HPRE | RCC_CFGR_SW)) | RCC_CFGR_HPRE_DIV2 | RCC_CFGR_SW_PLL;
  while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL) {}
  for (volatile int i = 0; i < 200; i++) {}
  RCC->CFGR &= ~RCC_CFGR_HPRE;

  SystemCoreClockUpdate();

  SysTick_Config(SystemCoreClock / 1000);

}
