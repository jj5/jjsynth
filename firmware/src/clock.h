#pragma once

#include <stdint.h>

// Run the core at 170 MHz from the 8 MHz crystal and start a 1 ms SysTick
void clock_init(void);

// Milliseconds since clock_init()
uint32_t clock_ms(void);
