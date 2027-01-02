// Copyright (C) 2026-2027  Ondřej Hala
// SPDX-License-Identifier: GPL-3.0-or-later
// Locked bootloader of Arduino (stk500boot_v2_mega2560, Mar 7 2013, lock bits 0xCF): interrupts never come while it runs.
// Its command for writing a page ends by a jump to address 0 when r7 is not 0 ("leave the bootloader"), RAM and the stack stay.
// The start of the firmware (.init1) and the copier recognize this return by GPIOR2, any reset clears it.
#ifndef RAILDUINO_UPDATE_BOOT2013_H
#define RAILDUINO_UPDATE_BOOT2013_H
#include "layout.h"

#define UPD13_ENTRY      "0x3f89e"
#define UPD13_ERASE_ADDR 0x132     // offsets from register Y, data are at UPD_DATA as in the other bootloader
#define UPD13_WRITE_ADDR 0x120
#define UPD13_FRAME      0x13C
#define UPD13_MS         61        // the page is written in about 9 ms, then the bootloader waits 50 ms

// GPIOR2:GPIOR1
#define UPD13_FIRMWARE   0x5AC3    // return to the firmware
#define UPD13_COPIER     0xB400    // + number of the step, return to the copier

// The bootloader answers over UART 0 and waits until it is sent, pin 13 is its LED
#define UPD13_UART_ON() do { UCSR0A |= _BV(TXC0); UCSR0B = _BV(TXEN0); } while (0)
#endif
