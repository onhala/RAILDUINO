// Copyright (C) 2026-2027  Ondřej Hala
// SPDX-License-Identifier: GPL-3.0-or-later
/*
  Copier of a new firmware - the second stage of the update over the web

  It is stored by the running firmware to the last 1.25 kB of the application section, outside the area of firmwares,
  so it can rewrite the whole firmware. Flash can be written only by code in the boot section, therefore the page is
  written by the code of the stock bootloader (stk500boot_v2_mega2560, CMD_PROGRAM_FLASH_ISP) and the control
  is taken back by the watchdog interrupt.

  Order of writes - a power failure at any moment leaves a way back to the copier:
    1. page 1 = jumps to the copier (an erased page 0 is executed as empty instructions and continues to page 1)
    2. page 0 = vectors with jumps to the copier
    3. pages 2..N of the new firmware
    4. page 0 of the new firmware (its start checks the pending update and returns to the copier)
    5. page 1 of the new firmware
    6. the record of the pending update is deleted

  Build: ./build.sh (creates ../copier.h)
*/
#include <avr/io.h>
#include <avr/interrupt.h>
#include <avr/pgmspace.h>
#include <avr/wdt.h>
#include <string.h>
#include "../layout.h"

uint8_t __attribute__((used)) frame[UPD_FRAME];
uint16_t __attribute__((used)) savedSP;
volatile uint32_t __attribute__((used)) pageAddr;
static UpdateRecord rec;

void copierMain(void) __attribute__((noreturn, used));

void __attribute__((naked, section(".start"))) start(void) {
  asm volatile("jmp copierEntry\n jmp bootReturn\n");
}

void __attribute__((naked, used)) copierEntry(void) {
  asm volatile(
    "cli\n clr r1\n"
    "ldi r28,0xff\n ldi r29,0x21\n out __SP_H__,r29\n out __SP_L__,r28\n"
    "jmp copierMain\n");
}

static void __attribute__((naked, noinline)) callBoot(void) { UPD_CALL_BOOT("savedSP", "pageAddr", "frame", "bootReturn"); }

// frame + UPD_DATA contains the page
static uint8_t writePage(uint32_t addr) {
  pageAddr = addr;
  for (uint8_t attempt = 0; attempt < 5; attempt++) {
    uint8_t ok = 1;
    // Nothing to do if the page is already right (continuing after a power failure)
    for (uint16_t i = 0; i < 256; i++) if (pgm_read_byte_far(addr + i) != frame[UPD_DATA + i]) { ok = 0; break; }
    if (ok) return 1;
    memcpy(frame + UPD_ERASE_ADDR, &addr, 4); // the bootloader moves it to the next page
    UPD_INTERRUPT_ON();
    callBoot();
    cli();
    wdt_enable(WDTO_8S); wdt_reset();
  }
  return 0;
}

static uint8_t copyPage(uint16_t page) {
  uint32_t from = updStageAddr(rec.stage, page);
  for (uint16_t i = 0; i < 256; i++) frame[UPD_DATA + i] = pgm_read_byte_far(from + i);
  return writePage((uint32_t)page << 8);
}

static void jumps(void) {
  for (uint16_t i = 0; i < 256; i += 4) {
    uint32_t target = UPD_COPIER / 2; // words
    if (i == 4 * WDT_vect_num) target += 2;
    frame[UPD_DATA + i] = 0x0C | ((target >> 16) & 1); // jmp
    frame[UPD_DATA + i + 1] = 0x94;
    frame[UPD_DATA + i + 2] = target;
    frame[UPD_DATA + i + 3] = target >> 8;
  }
}

void copierMain(void) {
  UPD_MASK_INTERRUPTS();
  wdt_enable(WDTO_8S); wdt_reset();
  for (uint8_t i = 0; i < sizeof(rec); i++) ((uint8_t*)&rec)[i] = pgm_read_byte_far(UPD_RECORD + i);
  memset(frame, 0, sizeof(frame));
  uint8_t ok = rec.magic == UPD_MAGIC;
  if (ok) {
    jumps();
    ok = writePage(256) && writePage(0);
    for (uint16_t p = 2; ok && p < rec.pages; p++) ok = copyPage(p);
    ok = ok && copyPage(0) && copyPage(1);
    if (ok) {
      memset(frame + UPD_DATA, 0, 256);
      writePage(UPD_RECORD);
    }
  }
  // Start of the new firmware, or another attempt if something has failed
  EIND = 0;
  RAMPZ = 0;
  wdt_enable(WDTO_15MS); wdt_reset();
  for (;;);
}
