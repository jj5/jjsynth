// Synth engine interface, driven by MIDI messages from midi.c.
// Channels are 0-15 (MIDI channel 10, the drums, is 9).

#pragma once

#include <stdbool.h>
#include <stdint.h>

void synth_note_on(uint8_t channel, uint8_t note, uint8_t velocity);
void synth_note_off(uint8_t channel, uint8_t note);
void synth_control_change(uint8_t channel, uint8_t controller, uint8_t value);
void synth_program_change(uint8_t channel, uint8_t program);

// Bend is -8192..8191, 0 is centre
void synth_pitch_bend(uint8_t channel, int16_t bend);

// Silence everything (USB disconnect, host suspend)
void synth_reset(void);

// True while any note is held
bool synth_active(void);
