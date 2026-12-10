// WeAct Studio STM32G431CBU6 core board
// (see github.com/WeActStudio/WeActStudio.STM32G431CoreBoard)

#pragma once

#include "stm32g4xx.h"

// Onboard LED, active high (PA8 on the CBT6 variant of this board)
#define LED_PORT GPIOC
#define LED_PIN  6

// Onboard user button to 3V3, reads high when pressed; needs the internal
// pull-down
#define KEY_PORT GPIOC
#define KEY_PIN  13
