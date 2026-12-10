// Stereo audio output through DAC1: channel 1 on PA4 (left), channel 2 on
// PA5 (right). TIM6 triggers both DACs at the sample rate and DMA feeds them
// from a double buffer; each half is refilled by synth_render() in the DMA
// interrupt while the other half plays.

#pragma once

#include <stdint.h>

// TIM6 runs from the 170 MHz APB1 timer clock
#define AUDIO_TIMER_CLOCK  170000000u
#define AUDIO_TIMER_PERIOD 5313u
#define SAMPLE_RATE        ((float)AUDIO_TIMER_CLOCK / AUDIO_TIMER_PERIOD) // ~32 kHz

// Frames rendered per DMA interrupt: 64 frames = 2 ms
#define AUDIO_BLOCK 64

void audio_init(void);

// Highest share of the CPU used rendering one block, in tenths of a percent
// (so 1000 means rendering took as long as playing). Readable from gdb.
extern volatile uint32_t audio_load_max;
