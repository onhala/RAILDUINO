// Copyright (C) 2026-2027  Ondřej Hala
// SPDX-License-Identifier: GPL-3.0-or-later
/*
  RailduinoUpdate - update of the firmware over the web without a change of the bootloader and without an ISP programmer

  - page /update: a .hex or .bin file is sent to the unused half of flash while the module works normally
  - the whole firmware is checked (CRC, type of the module), then the copier rewrites the running firmware (about 15 s)
  - outputs keep their state during the copying and switch off with the following restart
  - after a power failure during the copying it continues after start, except for about 18 ms when page 0 is being
    rewritten: then the firmware has to be uploaded over USB
  - a firmware which does not start has to be repaired over USB, the bootloader is never changed

  Flash is written by the code of the stock bootloader of Arduino Mega 2560 (stk500boot_v2_mega2560.hex).
*/
#ifndef RAILDUINO_UPDATE_H
#define RAILDUINO_UPDATE_H

#include <RailduinoWeb.h>
#include <RailduinoDebug.h>
#include "layout.h"

#define UPD_CHUNK 2048

// Once in the sketch: UPDATE_FIRMWARE_MARKER("relay", "22122026")
// A firmware is accepted only when the text up to the third colon is the same
#define UPDATE_FIRMWARE_MARKER(product, version) \
  extern const char firmwareMarker[] PROGMEM; \
  const char firmwareMarker[] PROGMEM = "RAILDUINO-FW:1:" product ":" version " " __DATE__ " " __TIME__ ";";
extern const char firmwareMarker[] PROGMEM;

class FirmwareUpdate {
  public:
    // Returns true if the request was for the update. Call after WebSecurity::authorize().
    bool handleRequest(BufferedClient& client, const String& request);
    bool running() { return size != 0; }
    void setDebug(ModuleDebug* d) { debug = d; }

    // Parts for a webserver which must not wait. Functions with a text return NULL or the reason of the failure.
    static byte lockBits();
    static bool possible();     // false = unknown bootloader, use USB
    void printInfo(Print& client);
    const __FlashStringHelper* begin(uint32_t newSize, uint32_t newCrc, bool force);
    void cancel() { size = 0; }
    const __FlashStringHelper* partBegin(uint32_t offset);
    const __FlashStringHelper* partByte(byte b);
    bool partDone() { return received >= partEnd; }
    const __FlashStringHelper* checkBegin();
    void checkPage();
    bool checkDone() { return checked >= size; }
    const __FlashStringHelper* checkEnd(uint32_t* id);
    void install(uint32_t id);

  private:
    ModuleDebug* debug;
    uint32_t size;       // of the received firmware, 0 = no update
    uint32_t crc;
    uint32_t received;
    uint16_t stage;      // first page
    byte loader;         // 0 = not tested, 1 = OK, 2 = unknown bootloader

    uint32_t partEnd;
    uint16_t pageFill;
    uint32_t checked, checkCrc, markerAt;
    byte same;

    const __FlashStringHelper* receive(BufferedClient& client, uint32_t offset);
    const __FlashStringHelper* check(uint32_t* id);
};

// Number behind a name in the request, 0 = missing
uint32_t updateNumber(const String& request, const __FlashStringHelper* name, byte base);

#endif
