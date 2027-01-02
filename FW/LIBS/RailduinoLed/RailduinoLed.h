// Copyright (C) 2026-2027  Ondřej Hala
// SPDX-License-Identifier: GPL-3.0-or-later
/*
  RailduinoLed - one WS2811 LED on an output

  FastLED makes its own copy of the sending code for every pin, 16 outputs took about 19 kB of flash.
  This is one code for all of them. The signal is the same as from FastLED at 16 MHz: 20 cycles per bit,
  high for 6 cycles = 0, for 14 cycles = 1. The simulator (tests/sim) checks it on all outputs.
*/
#ifndef RAILDUINO_LED_H
#define RAILDUINO_LED_H

#include <Arduino.h>

#if F_CPU != 16000000L
#error "The timing is for 16 MHz only"
#endif

// Interrupts are off for 30 us, the same as with FastLED. The pause between two calls for one pin has to be at least 50 us.
void sendLed(byte pin, byte red, byte green, byte blue);

#endif
