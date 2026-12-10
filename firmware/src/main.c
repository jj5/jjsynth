// jjsynth: a USB MIDI synth on the STM32G431.
//
// LED: blinks at 1 Hz until the host has configured the USB device, then
// lights while any voice is sounding.
//
// KEY button: plays A440 (on MIDI channel 1) while held, to test the audio
// path without a computer.

#include "audio.h"
#include "board.h"
#include "clock.h"
#include "midi.h"
#include "synth.h"
#include "tusb.h"
#include "usb.h"

#define TEST_NOTE 69 // A440
#define TEST_CHANNEL 15 // MIDI channel 16, unused by the test song

static void gpio_init(void) {

  RCC->AHB2ENR |= RCC_AHB2ENR_GPIOCEN;
  (void)RCC->AHB2ENR;

  // LED: general purpose output
  LED_PORT->MODER = (LED_PORT->MODER & ~(3u << (LED_PIN * 2))) | (1u << (LED_PIN * 2));

  // Button: input with pull-down. The board has no external resistor, so
  // without this the pin floats and picks up mains hum as phantom presses.
  KEY_PORT->MODER &= ~(3u << (KEY_PIN * 2));
  KEY_PORT->PUPDR = (KEY_PORT->PUPDR & ~(3u << (KEY_PIN * 2))) | (2u << (KEY_PIN * 2));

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

// Polled every 10 ms, which also debounces it
static void key_task(void) {

  static uint32_t next;
  static bool was_down;

  uint32_t now = clock_ms();
  if ((int32_t)(now - next) < 0) { return; }
  next = now + 10;

  bool down = (KEY_PORT->IDR >> KEY_PIN) & 1;
  if (down == was_down) { return; }
  was_down = down;

  // 2026-12-11 claude - NEW: play on its own channel, panned hard left, so it tests the left speaker only.
  // Pan is set on every press so a MIDI reset (CC 121) between presses can't undo it.
  if (down) {
    synth_control_change(TEST_CHANNEL, 10, 0); // CC 10 pan = 0, hard left
    synth_note_on(TEST_CHANNEL, TEST_NOTE, 100);
  }
  else {
    synth_note_off(TEST_CHANNEL, TEST_NOTE);
  }
  // 2026-12-11 claude - OLD:
  //if (down) { synth_note_on(0, TEST_NOTE, 100); }
  //else      { synth_note_off(0, TEST_NOTE); }

}

int main(void) {

  clock_init();
  gpio_init();
  synth_init();
  audio_init();
  usb_init();

  for (;;) {

    tud_task();
    midi_task();
    key_task();
    led_task();

  }
}
