#include "RailduinoUpdate.h"
#include <EEPROM.h>
#include <avr/boot.h>
#include "copier.h"

extern const char __data_load_end;           // end of the running firmware in flash
static uint32_t firmwareEnd() { return pgm_get_far_address(__data_load_end); }
extern volatile unsigned long timer0_millis;

volatile uint16_t updSavedSP __attribute__((used));
volatile uint32_t updPageAddr __attribute__((used));

// The control comes back from the bootloader by this interrupt, the address is in GPIOR registers.
// The copier uses it too, so it has to stay the same in all firmwares.
ISR(WDT_vect, ISR_NAKED) {
  asm volatile("in r24,0x1e\n out 0x3c,r24\n in r30,0x2a\n in r31,0x2b\n eijmp\n");
}

static void __attribute__((naked, noinline)) callBoot() { UPD_CALL_BOOT("updSavedSP", "updPageAddr", "updFrameArea", "updReturn"); }

byte updFrameArea[UPD_FRAME] __attribute__((used)); // also a buffer for the received data

// ---------------------------------------------------------------- flash
static bool pageOK(uint32_t addr) {
  for (uint16_t i = 0; i < 256; i++) if (pgm_read_byte_far(addr + i) != updFrameArea[UPD_DATA + i]) return false;
  return true;
}

// Writes updFrameArea + UPD_DATA. Interrupts are off for about 32 ms, millis() is corrected.
static bool writePage(uint32_t addr) {
  if (addr < firmwareEnd() || addr > UPD_RECORD) return false; // never into the running firmware
  for (byte attempt = 0; attempt < 3; attempt++) {
    if (pageOK(addr)) return true;
    Serial.flush();
    byte sreg = SREG;
    cli();
    byte t[6] = {TIMSK0, TIMSK1, TIMSK2, TIMSK3, TIMSK4, TIMSK5}, ei = EIMSK, pc = PCICR;
    byte u0 = UCSR0B, u1 = UCSR1B, u2 = UCSR2B, u3 = UCSR3B, sp = SPCR, ad = ADCSRA, tw = TWCR, ee = EECR, ac = ACSR;
    UPD_MASK_INTERRUPTS();
    updPageAddr = addr;
    memcpy(updFrameArea + UPD_ERASE_ADDR, &addr, 4);
    UPD_INTERRUPT_ON();
    callBoot();
    wdt_enable(WDTO_8S); wdt_reset();
    TIMSK0 = t[0]; TIMSK1 = t[1]; TIMSK2 = t[2]; TIMSK3 = t[3]; TIMSK4 = t[4]; TIMSK5 = t[5]; EIMSK = ei; PCICR = pc;
    UCSR0B = u0; UCSR1B = u1; UCSR2B = u2; UCSR3B = u3; SPCR = sp; ADCSRA = ad; TWCR = tw; EECR = ee & ~_BV(EEPE); ACSR = ac;
    timer0_millis += 32;
    SREG = sreg;
  }
  return pageOK(addr);
}

static uint32_t crcByte(uint32_t c, byte b) {
  c ^= b;
  for (byte i = 0; i < 8; i++) c = (c & 1) ? (c >> 1) ^ 0xEDB88320UL : c >> 1;
  return c;
}

// Identification of a firmware = CRC of its marker
static uint32_t markerId(uint32_t addr) {
  uint32_t c = 0xFFFFFFFFUL;
  for (byte i = 0; i < 80; i++) {
    byte b = pgm_read_byte_far(addr + i);
    if (b == ';') break;
    c = crcByte(c, b);
  }
  return c;
}

static uint32_t ownId() { return markerId(pgm_get_far_address(firmwareMarker)); }

// ---------------------------------------------------------------- start
// An interrupted copying continues. The record must belong to this firmware, so a firmware uploaded over USB is never replaced.
extern "C" void __attribute__((used, noinline)) updContinue() {
  if (pgm_read_dword_far(UPD_RECORD) != UPD_MAGIC) return;
  uint32_t id = ownId();
  if (pgm_read_dword_far(UPD_RECORD + 4) != id && pgm_read_dword_far(UPD_RECORD + 8) != id) return;
  if (pgm_read_dword_far(UPD_COPIER) != pgm_read_dword(copierCode)) return;
  cli();
  asm volatile("jmp 0x3bb00");
}
void __attribute__((naked, used, section(".init5"))) updStart() { asm volatile("call updContinue"); }

// ---------------------------------------------------------------- update
#define BOOT_CHECK_FROM 0x3F3C0UL
#define BOOT_CHECK_LEN  228
#define BOOT_CHECK_CRC  0xFF4E07ACUL

static const uint8_t jumpToStart[] PROGMEM = {0x0C, 0x94, 0x00, 0x00}; // jmp 0

byte FirmwareUpdate::lockBits() {
  byte sreg = SREG;
  cli();
  byte b = boot_lock_fuse_bits_get(GET_LOCK_BITS);
  SREG = sreg;
  return b;
}

// With BLB12 programmed (usual setting of Arduino, lock bits 0xCF) the application cannot read the bootloader and interrupts
// are disabled while the bootloader runs, so the control would never come back from it.
bool FirmwareUpdate::possible() { return lockBits() & _BV(BLB12); }

const __FlashStringHelper* FirmwareUpdate::begin(uint32_t newSize, uint32_t newCrc, bool force) {
  size = 0;
  if (!possible()) return F("The bootloader of this module is locked. The update over the web is not possible, use USB.");
  if (newSize < 10000 || newSize > UPD_COPIER / 2) return F("The size of the firmware is wrong.");
  uint16_t pages = (newSize + 255) >> 8;
  stage = updStage(pages);
  if (pages > stage || ((uint32_t)stage << 8) < firmwareEnd()) return F("Not enough free flash.");
  if (loader != 1) {
    // Code of the bootloader may be readable, then it has to be the known one. A locked one is tested by the first write only.
    uint32_t c = 0xFFFFFFFFUL;
    byte first = pgm_read_byte_far(BOOT_CHECK_FROM);
    bool locked = true;
    for (byte i = 0; i < BOOT_CHECK_LEN; i++) {
      byte b = pgm_read_byte_far(BOOT_CHECK_FROM + i);
      if (b != first) locked = false;
      c = crcByte(c, b);
    }
    if (c != BOOT_CHECK_CRC && !locked && !force) { loader = 2; return F("Unknown bootloader. The update over the web is not possible, use USB."); }
    // Test on an unused page, the content differs from the present one
    for (uint16_t i = 0; i < 256; i++) updFrameArea[UPD_DATA + i] = ~pgm_read_byte_far(((uint32_t)stage << 8) + i) ^ (byte)(i >> 4);
    if (!writePage((uint32_t)stage << 8)) { loader = 2; return F("Test write to flash has failed. The update over the web is not possible, use USB."); }
    loader = 1;
  }
  // Must be ready before anything is stored in this part of flash, see layout.h
  for (uint16_t i = 0; i < 256; i++) updFrameArea[UPD_DATA + i] = pgm_read_byte(jumpToStart + (i & 3));
  if (!writePage((uint32_t)UPD_TRAMPOLINE_PAGE << 8)) return F("Write to flash has failed.");
  size = newSize;
  crc = newCrc;
  received = 0;
  if (debug) debug->event(F("firmware update started"));
  return NULL;
}

// One part of the firmware (UPD_CHUNK bytes) is stored page by page: partBegin(), then partByte() until partDone()
const __FlashStringHelper* FirmwareUpdate::partBegin(uint32_t offset) {
  if (!size) return F("The update has not been started.");
  if (offset != received) return F("Unexpected part of the firmware.");
  partEnd = min(offset + UPD_CHUNK, size);
  pageFill = 0;
  memset(updFrameArea, 0, sizeof(updFrameArea));
  return NULL;
}

const __FlashStringHelper* FirmwareUpdate::partByte(byte b) {
  updFrameArea[UPD_DATA + pageFill++] = b;
  if (pageFill < min(partEnd - received, 256UL)) return NULL;
  wdt_reset();
  if (!writePage(updStageAddr(stage, received >> 8))) return F("Write to flash has failed.");
  received += pageFill;
  pageFill = 0;
  memset(updFrameArea, 0, sizeof(updFrameArea));
  return NULL;
}

const __FlashStringHelper* FirmwareUpdate::receive(BufferedClient& client, uint32_t offset) {
  const __FlashStringHelper* error = partBegin(offset);
  unsigned long start = millis();
  while (!error && !partDone()) {
    if (client.available()) { error = partByte(client.read()); start = millis(); }
    else if (!client.connected() || millis() - start > 1500) return F("Data have not arrived.");
  }
  return error;
}

// Checks the whole received firmware page by page: checkBegin(), then checkPage() until checkDone(), then checkEnd()
const __FlashStringHelper* FirmwareUpdate::checkBegin() {
  if (!size || received != size) return F("The firmware is not complete.");
  checked = 0;
  checkCrc = 0xFFFFFFFFUL;
  markerAt = 0;
  same = 0;
  return NULL;
}

void FirmwareUpdate::checkPage() {
  wdt_reset();
  uint32_t from = updStageAddr(stage, checked >> 8), own = pgm_get_far_address(firmwareMarker);
  byte prefix = 0;
  for (byte colons = 0; colons < 3; prefix++) if (pgm_read_byte_far(own + prefix) == ':') colons++;
  for (uint16_t i = 0; i < 256 && checked < size; i++, checked++) {
    byte b = pgm_read_byte_far(from + i);
    checkCrc = crcByte(checkCrc, b);
    if (markerAt) continue;
    if (b == pgm_read_byte_far(own + same)) { if (++same == prefix) markerAt = checked + 1 - prefix; }
    else same = b == pgm_read_byte_far(own) ? 1 : 0;
  }
}

const __FlashStringHelper* FirmwareUpdate::checkEnd(uint32_t* id) {
  if (~checkCrc != crc) return F("Wrong checksum of the firmware.");
  if (!markerAt) return F("This firmware is for another module or it does not support the update over the web.");
  uint32_t c = 0xFFFFFFFFUL;
  for (byte i = 0; i < 80; i++, markerAt++) {
    byte b = pgm_read_byte_far(updStageAddr(stage, markerAt >> 8) + (byte)markerAt);
    if (b == ';') break;
    c = crcByte(c, b);
  }
  *id = c;
  return NULL;
}

const __FlashStringHelper* FirmwareUpdate::check(uint32_t* id) {
  const __FlashStringHelper* error = checkBegin();
  if (error) return error;
  while (!checkDone()) checkPage();
  return checkEnd(id);
}

// Stores the copier and the record, then starts the copier. It returns only if the write to flash has failed.
void FirmwareUpdate::install(uint32_t id) {
  bool ok = true;
  for (uint16_t p = 0; ok && p < sizeof(copierCode); p += 256) {
    memset(updFrameArea, 0, sizeof(updFrameArea));
    for (uint16_t i = 0; i < 256 && p + i < sizeof(copierCode); i++) updFrameArea[UPD_DATA + i] = pgm_read_byte(copierCode + p + i);
    ok = writePage(UPD_COPIER + p);
  }
  UpdateRecord r = {UPD_MAGIC, ownId(), id, stage, (uint16_t)((size + 255) >> 8)};
  memset(updFrameArea, 0, sizeof(updFrameArea));
  memcpy(updFrameArea + UPD_DATA, &r, sizeof(r));
  if (!ok || !writePage(UPD_RECORD)) {
    if (debug) debug->event(F("firmware update failed, the old one stays"));
    size = 0;
    return; // interrupts are still on, the module continues with the old firmware
  }
  if (debug) debug->restart();
  cli();
  asm volatile("jmp 0x3bb00");
}

// ---------------------------------------------------------------- HTTP
static void head(Print& client, const __FlashStringHelper* status, const __FlashStringHelper* type) {
  client.print(F("HTTP/1.1 ")); client.print(status);
  client.print(F("\r\nContent-Type: ")); client.print(type);
  client.println(F("\r\nCache-Control: no-store\r\nConnection: close\r\n"));
}

uint32_t updateNumber(const String& request, const __FlashStringHelper* name, byte base) {
  int i = request.indexOf(name);
  return i == -1 ? 0 : strtoul(request.c_str() + i + strlen_P((PGM_P)name), NULL, base);
}

static const char updatePage[] PROGMEM = R"=====(<!DOCTYPE HTML><html><head><meta charset="UTF-8"><meta name="viewport" content="width=device-width"><title>Railduino Update</title><style>
body{font-family:Arial,sans-serif;font-size:14px;margin:10px;max-width:700px}h2{color:#444}.box{border:1px solid #ccc;border-radius:8px;background:#f8f9fa;padding:8px 12px;margin-bottom:10px}
progress{width:100%}#msg{font-weight:bold}.err{color:#b00}.ok{color:#080}</style></head><body>
<h2>Firmware update <input type="button" value="Back" onclick="location.href='/'"></h2>
<div class="box">Installed: <span id="cur"></span></div>
<div class="box"><input type="file" id="file" accept=".hex,.bin" onchange="load()"><p>New: <span id="new">choose a .hex or .bin file</span></p>
<input type="button" id="go" value="Update" disabled onclick="go()"></div>
<div class="box"><progress id="bar" max="100" value="0"></progress><p id="msg"></p></div>
<p>The module works normally while the file is being sent. Then it rewrites its firmware for about 20 seconds, does not react to commands and restarts with the outputs off. After a power failure it continues after start, only a failure during the rewriting of the first page (about 18 ms) has to be repaired over USB.</p>
<script>
const $=i=>document.getElementById(i),H={'X-Railduino':'1'},CH=2048,wait=t=>new Promise(r=>setTimeout(r,t));let info,fw,busy=false;
const show=(t,c)=>{$('msg').textContent=t;$('msg').className=c||'';},mark=s=>{let m=s.match(/^RAILDUINO-FW:1:(\w+):(.*)$/);return m?[m[1],m[2].replace(/;$/,'')]:null;};
async function getInfo(){let r=await fetch('/update/info');if(!r.ok)throw Error(await r.text());return r.json();}
function parseHex(t){let b=[],hi=0,end=false;for(let l of t.split(/\r?\n/)){if(!l)continue;if(l[0]!=':'||l.length<11||!/^:([0-9a-f]{2})+$/i.test(l))throw Error('The file is damaged.');
let v=l.slice(1).match(/../g).map(x=>parseInt(x,16));if(v.length!=v[0]+5||v.reduce((a,x)=>a+x,0)&255)throw Error('The file is damaged.');let a=v[1]*256+v[2];
if(v[3]==0){for(let i=0;i<v[0];i++)b[hi+a+i]=v[4+i];}else if(v[3]==1)end=true;else if(v[3]==2)hi=(v[4]*256+v[5])*16;else if(v[3]==4)hi=(v[4]*256+v[5])*65536;}
if(!end)throw Error('The file is not complete.');return Uint8Array.from({length:b.length},(_,i)=>b[i]===undefined?255:b[i]);}
function crc32(d){let c=-1;for(let x of d){c^=x;for(let i=0;i<8;i++)c=c&1?(c>>>1)^0xEDB88320:c>>>1;}return (~c>>>0).toString(16);}
async function load(){$('go').disabled=true;fw=null;show('');let f=$('file').files[0];if(!f)return;try{let d=new Uint8Array(await f.arrayBuffer());
if(d[0]==58)d=parseHex(new TextDecoder().decode(d));let m=new TextDecoder('latin1').decode(d).match(/RAILDUINO-FW:1:\w+:[^;]{1,60};/);m=m&&mark(m[0]);
if(!m)throw Error('This is not a firmware of Railduino with support of the update over the web.');$('new').textContent=m[0]+' '+m[1]+', '+d.length+' bytes';
if(m[0]!=mark(info.fw)[0])throw Error('This firmware is for another module ('+m[0]+').');if(d.length>info.max)throw Error('The firmware is too long, maximum is '+info.max+' bytes.');
fw={d:d,m:m,crc:crc32(d)};$('go').disabled=busy;}catch(e){show(e.message,'err');}}
async function post(q,b){for(let n=0;;n++){let r,t;try{r=await fetch('/update?'+q,{method:'POST',headers:H,body:b});t=await r.text();}catch(e){if(n>=5)throw Error('The module does not answer.');await wait(1000);continue;}
if(r.ok)return;throw Error(t);}}
async function go(){if(!fw||!confirm('Update the firmware to '+fw.m[1]+'?'))return;busy=true;$('go').disabled=true;try{show('Checking the bootloader...');
await post('begin='+fw.d.length+'&crc='+fw.crc);for(let p=0,bad=0;p<fw.d.length;){show('Sending, do not close this page...');try{await post('part='+p,fw.d.slice(p,p+CH));p+=CH;bad=0;}
catch(e){if(++bad>5)throw e;await wait(500);let i=await getInfo();if(i.size!=fw.d.length)throw Error('The module was restarted, start again.');p=i.received;}
$('bar').value=Math.min(100,p/fw.d.length*100);}show('Checking...');try{await post('finish=1');}catch(e){if(e.message!='The module does not answer.')throw e;}show('Installing, please wait...');
for(let n=0;n<60;n++){await wait(2000);try{let i=await getInfo();if(mark(i.fw)[1]==fw.m[1]){show('Done, the new firmware is running.','ok');$('cur').textContent=mark(i.fw).join(' ');return;}if(n>5)throw Error('OLD');}
catch(e){if(e.message=='OLD')throw Error('The old firmware is still running.');}}throw Error('The module has not started within 2 minutes. Try to restart it, otherwise upload the firmware over USB.');}
catch(e){show(e.message,'err');}finally{busy=false;$('go').disabled=!fw;}}
getInfo().then(i=>{info=i;$('cur').textContent=mark(i.fw).join(' ')+', '+i.used+' bytes';}).catch(e=>show(e.message,'err'));
</script></body></html>
)=====";

void FirmwareUpdate::printInfo(Print& client) {
  head(client, F("200 OK"), F("application/json"));
  client.print(F("{\"fw\":\"")); client.print((const __FlashStringHelper*)firmwareMarker);
  client.print(F("\",\"used\":")); client.print(firmwareEnd());
  client.print(F(",\"max\":")); client.print(min(((UPD_COPIER >> 9) - 1) << 8, UPD_COPIER - 256 - firmwareEnd()));
  client.print(F(",\"size\":")); client.print(size);
  client.print(F(",\"received\":")); client.print(received);
  client.print(F(",\"loader\":")); client.print(loader);
  client.print(F(",\"lock\":")); client.print(lockBits());
  client.print(F(",\"web\":")); client.print(possible() ? 1 : 0);
  client.println('}');
}

bool FirmwareUpdate::handleRequest(BufferedClient& client, const String& request) {
  if (request.startsWith(F("GET /update "))) {
    head(client, F("200 OK"), F("text/html; charset=UTF-8"));
    client.print((const __FlashStringHelper*)updatePage);
    return true;
  }
  if (request.startsWith(F("GET /update/info "))) { printInfo(client); return true; }
  if (request.indexOf(F(" /update?")) == -1) return false;

  const __FlashStringHelper* error;
  uint32_t id = 0;
  bool finish = false;
  if (request.startsWith(F("POST /update?begin="))) {
    error = begin(updateNumber(request, F("begin="), 10), updateNumber(request, F("crc="), 16), request.indexOf(F("force=1")) != -1);
  } else if (request.startsWith(F("POST /update?part="))) {
    error = receive(client, updateNumber(request, F("part="), 10));
  } else if (request.startsWith(F("POST /update?finish="))) {
    error = check(&id);
    finish = !error;
  } else if (request.startsWith(F("POST /update?cancel="))) {
    size = 0;
    error = NULL;
  } else {
    error = F("Unknown command.");
  }
  if (error) { // the rest of the data has to be read, otherwise the browser gets a closed connection instead of the message
    unsigned long last = millis();
    for (uint16_t n = 0; n < UPD_CHUNK && client.connected() && millis() - last < 200;) if (client.available()) { client.read(); n++; last = millis(); }
  }
  head(client, error ? F("409 Conflict") : F("200 OK"), F("text/plain"));
  client.println(error ? error : F("OK"));
  if (finish) {
    client.stop();
    delay(100);
    install(id);
  }
  return true;
}
