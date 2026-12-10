// jjsynth: a USB MIDI synth on the STM32G431.
//
// LED: blinks at 1 Hz until the host has configured the USB device, then
// lights while any MIDI note is held.

#include "board.h"
#include "clock.h"
#include "midi.h"
#include "synth.h"
#include "tusb.h"
#include "usb.h"

static void gpio_init(void) {

  RCC->AHB2ENR |= RCC_AHB2ENR_GPIOCEN;
  (void)RCC->AHB2ENR;

  // LED: general purpose output
  LED_PORT->MODER = (LED_PORT->MODER & ~(3u << (LED_PIN * 2))) | (1u << (LED_PIN * 2));

}

static void led_set(bool on) {

  LED_PORT->BSRR = on ? (1u << LED_PIN) : (1u << (LED_PIN + 16));

}

static void led_task(void) {

  if (tud_mounted()) {

    led_set(synth_active());

  }
  else {

    led_set((clock_ms() / 500) & 1);

  }

}

int main(void) {

  clock_init();
  gpio_init();
  usb_init();

  for (;;) {

    tud_task();
    midi_task();
    led_task();

  }

}
