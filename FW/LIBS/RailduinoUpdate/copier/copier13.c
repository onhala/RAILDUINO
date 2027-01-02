// Copyright (C) 2026-2027  Ondřej Hala
// SPDX-License-Identifier: GPL-3.0-or-later
/*
  Copier for the locked bootloader, see ../boot2013.h. The order of writes is the same as in copier.c.

  Every written page ends by a jump to address 0. What is there leads back here: the old firmware, the jumps, or the new
  firmware. So the copier has no state in RAM: it always goes through all steps and writes the first page which differs.
  GPIOR only says which steps are already done, after a power failure it is 0.
  The first instruction is the same as in copier.c, firmwares recognize the stored copier by it.
*/
#include <avr/io.h>
#include <avr/interrupt.h>
#include <avr/pgmspace.h>
#include <avr/wdt.h>
#include <string.h>
#include "../boot2013.h"

uint8_t __attribute__((used)) frame[UPD13_FRAME];
static UpdateRecord rec;

void copierMain(void) __attribute__((noreturn, used));
void __attribute__((naked, section(".first"))) start(void) { asm volatile("jmp 0x3bcba\n"); }
void __attribute__((naked, section(".hop"))) hop(void) {
  asm volatile("cli\n clr r1\n ldi r28,0xff\n ldi r29,0x21\n out __SP_H__,r29\n out __SP_L__,r28\n jmp copierMain\n");
}

static void __attribute__((noreturn, noinline, section(".start"))) writePage(uint32_t addr) {
  memcpy(frame + UPD13_ERASE_ADDR, &addr, 4);
  memcpy(frame + UPD13_WRITE_ADDR, &addr, 4);
  UPD13_UART_ON();
  asm volatile(
    "clr r12\n ldi r24,1\n mov r13,r24\n mov r7,r24\n clr r1\n"
    "ldi r28,lo8(frame)\n ldi r29,hi8(frame)\n jmp " UPD13_ENTRY "\n");
  __builtin_unreachable();
}

static void restart(void) __attribute__((noreturn, noinline, section(".start")));
static void restart(void) {
  GPIOR2 = 0;
  EIND = 0;
  RAMPZ = 0;
  wdt_enable(WDTO_15MS); wdt_reset();
  for (;;);
}

void copierMain(void) {
  UPD_MASK_INTERRUPTS();
  MCUSR = 0;
  wdt_enable(WDTO_8S); wdt_reset();
  for (uint8_t i = 0; i < sizeof(rec); i++) ((uint8_t*)&rec)[i] = pgm_read_byte_far(UPD_RECORD + i);
  if (rec.magic != UPD_MAGIC) restart();
  uint16_t step = (GPIOR2 & 0xFC) == (UPD13_COPIER >> 8) ? (GPIOR2 & 3) << 8 | GPIOR1 : 0;
  for (;; step++) {
    uint32_t addr;
    if (step < 2) {                      // page 1 and then page 0 = jumps to the copier
      addr = step ? 0 : 256;
      for (uint16_t i = 0; i < 256; i += 4) {
        frame[UPD_DATA + i] = 0x0C | ((UPD_COPIER / 2) >> 16 & 1);
        frame[UPD_DATA + i + 1] = 0x94;
        frame[UPD_DATA + i + 2] = (uint8_t)(UPD_COPIER / 2);
        frame[UPD_DATA + i + 3] = (uint8_t)((UPD_COPIER / 2) >> 8);
      }
    } else if (step < rec.pages + 2) {   // pages 2..N, then 0 and 1
      uint16_t page = step < rec.pages ? step : step - rec.pages;
      addr = (uint32_t)page << 8;
      uint32_t from = updStageAddr(rec.stage, page);
      for (uint16_t i = 0; i < 256; i++) frame[UPD_DATA + i] = pgm_read_byte_far(from + i);
    } else {                             // the record is cleared, then there is nothing to come back to
      addr = UPD_RECORD;
      memset(frame + UPD_DATA, 0, 256);
    }
    for (uint16_t i = 0; i < 256; i++) if (pgm_read_byte_far(addr + i) != frame[UPD_DATA + i]) {
      DDRH |= 1;                         // the green light (pin 17) blinks, the blue one is switched off by the bootloader
      if (step & 4) PORTH |= 1; else PORTH &= ~1;
      GPIOR1 = step;
      GPIOR2 = (UPD13_COPIER >> 8) | step >> 8;
      writePage(addr);
    }
  }
}
