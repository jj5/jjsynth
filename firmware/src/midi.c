#include "midi.h"

#include "synth.h"
#include "tusb.h"

// USB MIDI sends each message as a 4-byte packet: a header byte (cable
// number and code index), then the MIDI message itself, zero padded. The
// message is always complete, so there's no running status to undo.
static void dispatch(uint8_t const p[4]) {

  uint8_t status = p[1];
  uint8_t channel = status & 0x0f;

  switch (status & 0xf0) {

    case 0x80: synth_note_off(channel, p[2] & 0x7f); break;
    case 0x90: synth_note_on(channel, p[2] & 0x7f, p[3] & 0x7f); break;
    case 0xb0: synth_control_change(channel, p[2] & 0x7f, p[3] & 0x7f); break;
    case 0xc0: synth_program_change(channel, p[2] & 0x7f); break;
    case 0xe0: synth_pitch_bend(channel, (int16_t)(((p[3] & 0x7f) << 7 | (p[2] & 0x7f)) - 8192)); break;

    default: break; // aftertouch, SysEx, clock etc. are ignored for now

  }

}

void midi_task(void) {

  uint8_t packet[4];

  while (tud_midi_packet_read(packet)) {

    dispatch(packet);

  }

}

void tud_umount_cb(void) {

  synth_reset();

}

void tud_suspend_cb(bool remote_wakeup_en) {

  (void)remote_wakeup_en;

  synth_reset();

}
