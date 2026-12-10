// Placeholder synth: no sound yet, just tracks which notes are held so the
// LED can show MIDI activity, and counts messages for inspection from gdb.

#include "synth.h"

#include <string.h>

// Message counts, readable with gdb: print synth_stats
struct {
  uint32_t note_on;
  uint32_t note_off;
  uint32_t control_change;
  uint32_t program_change;
  uint32_t pitch_bend;
} volatile synth_stats;

// One bit per note per channel
static uint32_t held[16][4];

static void set_held(uint8_t channel, uint8_t note, bool on) {

  uint32_t bit = 1u << (note & 31);

  if (on) { held[channel][note >> 5] |= bit; }
  else    { held[channel][note >> 5] &= ~bit; }

}

void synth_note_on(uint8_t channel, uint8_t note, uint8_t velocity) {

  synth_stats.note_on++;
  set_held(channel, note, velocity > 0);

}

void synth_note_off(uint8_t channel, uint8_t note) {

  synth_stats.note_off++;
  set_held(channel, note, false);

}

void synth_control_change(uint8_t channel, uint8_t controller, uint8_t value) {

  (void)value;

  synth_stats.control_change++;

  // 120 All Sound Off, 123 All Notes Off
  if (controller == 120 || controller == 123) {

    memset(held[channel], 0, sizeof(held[channel]));

  }

}

void synth_program_change(uint8_t channel, uint8_t program) {

  (void)channel;
  (void)program;

  synth_stats.program_change++;

}

void synth_pitch_bend(uint8_t channel, int16_t bend) {

  (void)channel;
  (void)bend;

  synth_stats.pitch_bend++;

}

void synth_reset(void) {

  memset(held, 0, sizeof(held));

}

bool synth_active(void) {

  for (int c = 0; c < 16; c++) {

    for (int w = 0; w < 4; w++) {

      if (held[c][w]) { return true; }

    }

  }

  return false;

}
