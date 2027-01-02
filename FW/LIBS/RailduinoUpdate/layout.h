// Copyright (C) 2026-2027  Ondřej Hala
// SPDX-License-Identifier: GPL-3.0-or-later
// Shared by the firmware and the copier - flash layout and the call of the bootloader
#ifndef RAILDUINO_UPDATE_LAYOUT_H
#define RAILDUINO_UPDATE_LAYOUT_H
#include <stdint.h>

#define UPD_COPIER  0x3BB00UL      // copier, 4 pages (the stock bootloader erases pages below 0x3C000 only)
#define UPD_RECORD  0x3BF00UL      // record of the pending update, 1 page
// After a watchdog reset the stock bootloader starts the application by EICALL with EIND = 1, so it jumps to 0x20000
// instead of 0. With empty flash the program runs through it back to the bootloader and starts at the second attempt,
// but a stored firmware would be executed there. So this page contains jumps to 0 and the stored firmware skips it.
#define UPD_TRAMPOLINE_PAGE 0x200
#define UPD_MAGIC   0x31555244UL   // "DRU1"

typedef struct {
  uint32_t magic;
  uint32_t oldId, newId;           // identification of the old and the new firmware
  uint16_t stage;                  // first page of the received firmware
  uint16_t pages;
} UpdateRecord;

static inline uint16_t updStage(uint16_t pages) { // first page of the area for a firmware of this length
  uint16_t stage = (UPD_COPIER >> 8) - pages;
  return stage <= UPD_TRAMPOLINE_PAGE ? stage - 1 : stage;
}
static inline uint32_t updStageAddr(uint16_t stage, uint16_t page) {
  uint16_t p = stage + page;
  if (stage < UPD_TRAMPOLINE_PAGE && p >= UPD_TRAMPOLINE_PAGE) p++;
  return (uint32_t)p << 8;
}

// Local variables of the bootloader's main() as its code expects them at register Y
#define UPD_DATA       11          // data of the page
#define UPD_ERASE_ADDR 0x122       // address of the page to erase
#define UPD_FRAME      0x130
#define UPD_BOOT_ENTRY "0x3f3e8"   // CMD_PROGRAM_FLASH_ISP, the page size is already in r12-r13

// Interrupt after 32 ms (erase + write take max. 9 ms), a second timeout would reset the board
#define UPD_INTERRUPT_ON() do { \
    MCUSR = 0; \
    asm volatile("wdr\n sts %0,%1\n sts %0,%2\n wdr\n" :: "n"(_SFR_MEM_ADDR(WDTCSR)), "r"((uint8_t)(_BV(WDCE) | _BV(WDE))), \
                 "r"((uint8_t)(_BV(WDIF) | _BV(WDIE) | _BV(WDE) | _BV(WDP0)))); \
  } while (0)

// Code of vectors is not readable during the write, so no other interrupt may come
#define UPD_MASK_INTERRUPTS() do { \
    TIMSK0 = 0; TIMSK1 = 0; TIMSK2 = 0; TIMSK3 = 0; TIMSK4 = 0; TIMSK5 = 0; EIMSK = 0; PCICR = 0; \
    UCSR0B = 0; UCSR1B = 0; UCSR2B = 0; UCSR3B = 0; SPCR &= ~_BV(SPIE); ADCSRA &= ~_BV(ADIE); TWCR = 0; EECR &= ~_BV(EERIE); ACSR &= ~_BV(ACIE); \
  } while (0)

// The interrupt handler jumps to the address in GPIOR0 (EIND), GPIOR2:GPIOR1
#define UPD_CALL_BOOT(savedSP, pageAddr, frame, ret) asm volatile( \
  "push r2\n push r3\n push r4\n push r5\n push r6\n push r7\n push r8\n push r9\n push r10\n push r11\n" \
  "push r12\n push r13\n push r14\n push r15\n push r16\n push r17\n push r28\n push r29\n" \
  "in r24,__RAMPZ__\n push r24\n in r24,0x3c\n push r24\n" \
  "in r24,__SP_L__\n in r25,__SP_H__\n sts " savedSP ",r24\n sts " savedSP "+1,r25\n" \
  "ldi r24,hh8(pm(" ret "))\n out 0x1e,r24\n ldi r24,lo8(pm(" ret "))\n out 0x2a,r24\n ldi r24,hi8(pm(" ret "))\n out 0x2b,r24\n" \
  "lds r2," pageAddr "\n lds r3," pageAddr "+1\n lds r4," pageAddr "+2\n clr r5\n" \
  "clr r12\n ldi r24,1\n mov r13,r24\n clr r1\n" \
  "ldi r28,lo8(" frame ")\n ldi r29,hi8(" frame ")\n" \
  "sei\n jmp " UPD_BOOT_ENTRY "\n" \
  ".global " ret "\n" ret ":\n cli\n wdr\n" \
  "lds r24," savedSP "\n lds r25," savedSP "+1\n out __SP_H__,r25\n out __SP_L__,r24\n clr r1\n" \
  "pop r24\n out 0x3c,r24\n pop r24\n out __RAMPZ__,r24\n" \
  "pop r29\n pop r28\n pop r17\n pop r16\n pop r15\n pop r14\n pop r13\n pop r12\n" \
  "pop r11\n pop r10\n pop r9\n pop r8\n pop r7\n pop r6\n pop r5\n pop r4\n pop r3\n pop r2\n ret\n")
#endif
