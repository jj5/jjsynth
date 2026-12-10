// TinyUSB configuration: full-speed USB MIDI device on the STM32G4

#pragma once

#define CFG_TUSB_MCU              OPT_MCU_STM32G4
#define CFG_TUSB_OS               OPT_OS_NONE
#define CFG_TUSB_DEBUG            0

#define CFG_TUD_ENABLED           1
#define CFG_TUD_MAX_SPEED         OPT_MODE_FULL_SPEED
#define CFG_TUD_ENDPOINT0_SIZE    64

#define CFG_TUSB_MEM_SECTION
#define CFG_TUSB_MEM_ALIGN        __attribute__ ((aligned(4)))

#define CFG_TUD_MIDI              1

// Room for 64 four-byte USB MIDI packets each way, so a dense burst from
// the host (e.g. a chord on every channel) doesn't stall the endpoint
#define CFG_TUD_MIDI_RX_BUFSIZE   256
#define CFG_TUD_MIDI_TX_BUFSIZE   64
