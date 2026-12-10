#include "usb.h"

#include "clock.h"
#include "stm32g4xx.h"
#include "tusb.h"

void usb_init(void) {

  // USB runs from the internal 48 MHz oscillator (HSI48, the reset default
  // for CLK48SEL), kept accurate by the clock recovery system (CRS), which
  // trims it against the host's 1 kHz start-of-frame packets. The CRS reset
  // defaults (USB SOF sync, 48 MHz / 1 kHz reload) are what we want.
  RCC->CRRCR |= RCC_CRRCR_HSI48ON;
  while (!(RCC->CRRCR & RCC_CRRCR_HSI48RDY)) {}

  RCC->APB1ENR1 |= RCC_APB1ENR1_CRSEN | RCC_APB1ENR1_USBEN;
  (void)RCC->APB1ENR1;
  CRS->CR |= CRS_CR_AUTOTRIMEN | CRS_CR_CEN;

  // PA11 (D-) and PA12 (D+) connect to the USB peripheral automatically

  tusb_rhport_init_t const dev_init = {
    .role = TUSB_ROLE_DEVICE,
    .speed = TUSB_SPEED_AUTO,
  };
  tusb_init(0, &dev_init);

}

void USB_HP_IRQHandler(void) {

  tud_int_handler(0);

}

void USB_LP_IRQHandler(void) {

  tud_int_handler(0);

}

uint32_t tusb_time_millis_api(void) {

  return clock_ms();

}
