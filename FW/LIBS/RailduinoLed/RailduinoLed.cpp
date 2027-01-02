// Copyright (C) 2026-2027  Ondřej Hala
// SPDX-License-Identifier: GPL-3.0-or-later
#include "RailduinoLed.h"

void sendLed(byte pin, byte red, byte green, byte blue) {
  volatile uint8_t* port = portOutputRegister(digitalPinToPort(pin));
  uint8_t mask = digitalPinToBitMask(pin);
  uint8_t sreg = SREG, bits = 24, next;
  cli();
  uint8_t hi = *port | mask, lo = *port & ~mask;
  asm volatile(
    "1: st %a[port], %[hi] \n\t"    // 2  high at 0
    "mov %[next], %[lo]    \n\t"    // 1
    "sbrc %[red], 7        \n\t"    // 1 or 2
    "mov %[next], %[hi]    \n\t"    // 1 or 0
    "nop                   \n\t"    // 1
    "st %a[port], %[next]  \n\t"    // 2  low at 6 when the bit is 0
    "lsl %[blue]           \n\t"    // 1
    "rol %[green]          \n\t"    // 1
    "rol %[red]            \n\t"    // 1
    "dec %[bits]           \n\t"    // 1  st, rjmp and nop keep the result for brne
    "rjmp .+0              \n\t"    // 2
    "st %a[port], %[lo]    \n\t"    // 2  low at 14 when the bit is 1
    "rjmp .+0              \n\t"    // 2
    "brne 1b               \n\t"    // 2
    : [red] "+r" (red), [green] "+r" (green), [blue] "+r" (blue), [bits] "+r" (bits), [next] "=&r" (next)
    : [port] "e" (port), [hi] "r" (hi), [lo] "r" (lo));
  SREG = sreg;
}
