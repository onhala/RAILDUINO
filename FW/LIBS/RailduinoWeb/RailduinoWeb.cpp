// Copyright (C) 2026-2027  Ondřej Hala
// SPDX-License-Identifier: GPL-3.0-or-later
#include "RailduinoWeb.h"
#include <EEPROM.h>
#include <SPI.h>
#include <utility/w5100.h>

// EEPROM layout: 0 password mark, 1-8 salt, 9-40 hash, 41 CRC of 1-40, 42 filter mark, 43-46 IP address, 47 CRC of 43-46
#define SEC_MARK 0x5A
#define SEC_PASS 0
#define SEC_WRITING 0xA5         // password mark while a new password is being written
#define SEC_FILTER 42
#define SEC_HASH_ROUNDS 20
#define SEC_MAX_WRONG 5
#define SEC_LOCK_TIME 30000UL

#define WEB_STALL_MAX 1500       // ms, longest wait for a client which does not take the data
#define WEB_REPLY_MAX 5000       // ms, longest reply

void limitTcpTimeouts() {
  // 100 + 200 + 400 + 800 ms, then the connection is closed
  if (W5100.getChip() == 55) {
    // Ethernet.setRetransmission...() writes to the W5100 addresses, W5500 has these registers elsewhere
    uint8_t rtr[2] = {1000 >> 8, 1000 & 0xFF}, rcr = 3;
    SPI.beginTransaction(SPI_ETHERNET_SETTINGS);
    W5100.write(0x0019, rtr, 2);
    W5100.write(0x001B, &rcr, 1);
    SPI.endTransaction();
  } else {
    Ethernet.setRetransmissionTimeout(100);
    Ethernet.setRetransmissionCount(3);
  }
}

bool udpDataWaiting(uint16_t port) {
  bool waiting = false;
  SPI.beginTransaction(SPI_ETHERNET_SETTINGS);
  uint8_t sockets = W5100.getChip() == 51 ? 4 : MAX_SOCK_NUM;
  for (uint8_t s = 0; s < sockets && !waiting; s++)
    waiting = W5100.readSnSR(s) == SnSR::UDP && W5100.readSnPORT(s) == port && W5100.readSnRX_RSR(s) > 0;
  SPI.endTransaction();
  return waiting;
}

void BufferedClient::flush() {
  if (!len) return;
  unsigned long start = millis();
  while (!dead) {
    if (!eth.connected() || millis() - start > WEB_STALL_MAX || millis() - born > WEB_REPLY_MAX) dead = true;
    else if (eth.availableForWrite() >= len) break;
  }
  if (!dead) {
    wdt_reset();
    if (eth.write(buf, len) == 0) dead = true;
  }
  len = 0;
}

// ---------------------------------------------------------------- SHA-256
static const uint32_t shaK[64] PROGMEM = {
  0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
  0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
  0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
  0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
  0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
  0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
  0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
  0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};

static uint32_t rotr(uint32_t x, uint8_t n) { return (x >> n) | (x << (32 - n)); }

static const uint32_t shaH[8] PROGMEM = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};

// The hash is computed in short steps, so that commands do not wait for a login. The first message is salt + text (up to
// 47 bytes), then SEC_HASH_ROUNDS times hash + salt. The result is in x.s.
static void shaLoad(Sha& x, const byte* salt, const byte* text, byte len) {
  memset(x.w, 0, sizeof(x.w));
  for (byte i = 0; i <= len + 8; i++) {
    byte b = i < 8 ? salt[i] : i < len + 8 ? text[i - 8] : 0x80;
    x.w[i / 4] |= (uint32_t)b << (24 - 8 * (i % 4));
  }
  x.w[15] = (len + 8) * 8;
  memcpy_P(x.s, shaH, sizeof(x.s));
}

static byte shaByte(const Sha& x, byte i) { return x.s[i / 4] >> (24 - 8 * (i % 4)); }

// One quarter of a block, about 3 ms
static void shaPart(Sha& x, byte part) {
  uint32_t* w = x.w; uint32_t* s = x.s;
  for (byte i = part * 16; i < part * 16 + 16; i++) {
    if (i >= 16) {
      uint32_t a = w[(i + 1) & 15], b = w[(i + 14) & 15];
      w[i & 15] += (rotr(a, 7) ^ rotr(a, 18) ^ (a >> 3)) + w[(i + 9) & 15] + (rotr(b, 17) ^ rotr(b, 19) ^ (b >> 10));
    }
    uint32_t t1 = s[7] + (rotr(s[4], 6) ^ rotr(s[4], 11) ^ rotr(s[4], 25)) + ((s[4] & s[5]) ^ (~s[4] & s[6])) + pgm_read_dword(&shaK[i]) + w[i & 15];
    uint32_t t2 = (rotr(s[0], 2) ^ rotr(s[0], 13) ^ rotr(s[0], 22)) + ((s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]));
    memmove(s + 1, s, 7 * sizeof(uint32_t));
    s[4] += t1;
    s[0] = t1 + t2;
  }
  if (part == 3) for (byte i = 0; i < 8; i++) s[i] += pgm_read_dword(&shaH[i]);
}

// ---------------------------------------------------------------- helpers
static byte crc8(const byte* d, byte n) {
  byte crc = 0x5C;
  while (n--) {
    crc ^= *d++;
    for (byte i = 0; i < 8; i++) crc = (crc & 0x80) ? (crc << 1) ^ 0x07 : crc << 1;
  }
  return crc;
}

uint32_t readNumber(const char* p, byte base, const char** end) {
  uint32_t v = 0;
  for (;; p++) {
    byte d = isDigit(*p) ? *p - '0' : isHexadecimalDigit(*p) ? (*p | 32) - 'a' + 10 : 255;
    if (d >= base) break;
    v = v > 0x0FFFFFFFUL ? 0xFFFFFFFFUL : v * base + d;
  }
  if (end) *end = p;
  return v;
}

static int b64Value(char c) {
  if (c >= 'A' && c <= 'Z') return c - 'A';
  if (c >= 'a' && c <= 'z') return c - 'a' + 26;
  if (c >= '0' && c <= '9') return c - '0' + 52;
  if (c == '+') return 62;
  if (c == '/') return 63;
  return -1;
}

// Decodes base64 to a string, returns false if it is not valid or does not fit
static bool b64Decode(const char* in, char* out, byte outSize) {
  uint16_t acc = 0;
  byte bits = 0, n = 0;
  for (; *in && *in != '='; in++) {
    int v = b64Value(*in);
    if (v < 0) return false;
    acc = (acc << 6) | v;
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      char c = acc >> bits;
      if (n + 1 >= outSize || c < 32 || c > 126) return false; // ASCII only
      out[n++] = c;
    }
  }
  out[n] = 0;
  return n > 0;
}

// Copies the value of a header, a too long one is thrown away (it cannot be a valid password)
static bool headerValue(const char* line, PGM_P name, char* out) {
  size_t n = strlen_P(name);
  if (strncasecmp_P(line, name, n) != 0) return false;
  line += n;
  while (*line == ' ') line++;
  if (strlen(line) >= WEB_B64_MAX) out[0] = 0; else strcpy(out, line);
  return true;
}

static void sendHeader(Print& client, const __FlashStringHelper* status) {
  client.print(F("HTTP/1.1 "));
  client.println(status);
  client.println(F("Content-Type: text/plain; charset=utf-8\r\nCache-Control: no-store\r\nConnection: close"));
}

// ---------------------------------------------------------------- settings
void WebSecurity::begin(int eepromAddr) {
  addr = eepromAddr;
  byte ip[5];
  for (byte i = 0; i < 8; i++) salt[i] = EEPROM.read(addr + 1 + i);
  for (byte i = 0; i < 32; i++) hash[i] = EEPROM.read(addr + 9 + i);
  byte rec[40];
  memcpy(rec, salt, 8);
  memcpy(rec + 8, hash, 32);
  // A power failure during the write of the mark leaves it erased (0xFF). The old or the new record is complete then, so it stays valid.
  byte mark = EEPROM.read(addr + SEC_PASS);
  passSet = (mark == SEC_MARK || (mark == 0xFF && !blank())) && EEPROM.read(addr + 41) == crc8(rec, 40);
  for (byte i = 0; i < 5; i++) ip[i] = EEPROM.read(addr + SEC_FILTER + 1 + i);
  if (EEPROM.read(addr + SEC_FILTER) == SEC_MARK && ip[4] == crc8(ip, 4)) master = IPAddress(ip[0], ip[1], ip[2], ip[3]);
  else master = IPAddress(0, 0, 0, 0);
  lastCommandIP = lastRejectedIP = IPAddress(0, 0, 0, 0);
  rejected = 0;
  wrongPasswords = 0;
  acceptedAuth[0] = 0;
}

// n = number of finished steps, returns false after the last one
bool WebSecurity::hashStep(Sha& x, byte& n) {
  shaPart(x, n & 3);
  if (++n == 4 * (SEC_HASH_ROUNDS + 1)) return false;
  if ((n & 3) == 0) {
    memcpy(x.w, x.s, 32);
    memset(x.w + 8, 0, 32);
    for (byte i = 0; i < 8; i++) x.w[8 + i / 4] |= (uint32_t)salt[i] << (24 - 8 * (i % 4));
    x.w[10] = 0x80000000UL;
    x.w[15] = 40 * 8;
    memcpy_P(x.s, shaH, sizeof(x.s));
  }
  return true;
}

// New memory, no password has ever been stored
bool WebSecurity::blank() {
  for (byte i = 0; i < 42; i++) if (EEPROM.read(addr + i) != 0xFF) return false;
  return true;
}

// The power failed while the password was being saved, or the record is damaged. 0 = it was deleted, all 0xFF = it has never been set.
bool WebSecurity::passwordLost() {
  byte mark = EEPROM.read(addr + SEC_PASS);
  return !passSet && mark != 0 && !blank();
}

void WebSecurity::savePassword(const char* password) {
  // New salt from the previous one and the time of the change
  Sha x;
  uint32_t seed[2] = {micros(), millis() ^ ((uint32_t)TCNT1 << 16)};
  shaLoad(x, salt, (byte*)seed, 8);
  for (byte i = 0; i < 4; i++) shaPart(x, i);
  for (byte i = 0; i < 8; i++) salt[i] = shaByte(x, i);
  shaLoad(x, salt, (const byte*)password, strlen(password));
  for (byte n = 0; hashStep(x, n);) ;
  for (byte i = 0; i < 32; i++) hash[i] = shaByte(x, i);
  byte rec[40];
  memcpy(rec, salt, 8);
  memcpy(rec + 8, hash, 32);
  EEPROM.update(addr + SEC_PASS, SEC_WRITING); // not valid until everything is written
  for (byte i = 0; i < 40; i++) EEPROM.update(addr + 1 + i, rec[i]);
  EEPROM.update(addr + 41, crc8(rec, 40));
  EEPROM.update(addr + SEC_PASS, SEC_MARK);
  passSet = true;
  acceptedAuth[0] = 0;
  wrongPasswords = 0;
}

void WebSecurity::clearPassword() {
  EEPROM.update(addr + SEC_PASS, 0);
  if (passSet) EEPROM.write(addr + 41, ~EEPROM.read(addr + 41)); // the deleted password must not come back if the next change is interrupted
  passSet = false;
  acceptedAuth[0] = 0;
  wrongPasswords = 0;
}

void WebSecurity::saveMaster(IPAddress ip) {
  byte b[4] = {ip[0], ip[1], ip[2], ip[3]};
  EEPROM.update(addr + SEC_FILTER, 0);
  for (byte i = 0; i < 4; i++) EEPROM.update(addr + SEC_FILTER + 1 + i, b[i]);
  EEPROM.update(addr + SEC_FILTER + 5, crc8(b, 4));
  EEPROM.update(addr + SEC_FILTER, SEC_MARK);
  master = ip;
  rejected = 0;
}

bool WebSecurity::commandAllowed(IPAddress ip) {
  if (master == IPAddress(0, 0, 0, 0) || ip == master) {
    lastCommandIP = ip;
    return true;
  }
  lastRejectedIP = ip;
  if (rejected < 65535) rejected++;
  return false;
}

// ---------------------------------------------------------------- password check
bool WebSecurity::locked() {
  if (wrongPasswords < SEC_MAX_WRONG) return false;
  if (millis() - lockedSince < SEC_LOCK_TIME) return true;
  wrongPasswords = 0;
  return false;
}

// Checks b64 = base64 of "admin:password" in steps, n starts from 0. Returns true if it has to be called again.
// After the last step b64 is equal to acceptedAuth or empty.
bool WebSecurity::verifyStep(char* b64, Sha& x, byte& n) {
  if (n == 0) {
    if (!b64[0]) return false; // no password was sent (first request of a browser, monitoring) - not an attempt to guess it
    // Without the address anybody could go on guessing during the lock, the right password would pass
    if (strcmp(b64, acceptedAuth) == 0 && (peer == acceptedIP || !locked())) { acceptedIP = peer; return false; }
    if (locked()) { if (b64 == authHeader) refused = 2; b64[0] = 0; return false; } // the lock may end before authorize()
    char plain[6 + WEB_PASS_MAX + 1];
    bool ok = b64Decode(b64, plain, sizeof(plain)) && strncmp_P(plain, PSTR("admin:"), 6) == 0;
    if (ok) shaLoad(x, salt, (byte*)plain + 6, strlen(plain + 6));
    memset(plain, 0, sizeof(plain));
    if (ok) { hashStep(x, n); return true; }
  } else {
    if (hashStep(x, n)) return true;
    byte diff = 0;
    for (byte i = 0; i < 32; i++) diff |= shaByte(x, i) ^ hash[i];
    if (diff == 0) {
      strcpy(acceptedAuth, b64);
      acceptedIP = peer;
      wrongPasswords = 0;
      return false;
    }
  }
  b64[0] = 0;
  if (++wrongPasswords >= SEC_MAX_WRONG) lockedSince = millis();
  return false;
}

bool WebSecurity::verify(char* b64) {
  Sha x;
  for (byte n = 0; verifyStep(b64, x, n);) ;
  return b64[0] != 0;
}

void WebSecurity::reply(Print& client, const __FlashStringHelper* status, const __FlashStringHelper* code, const __FlashStringHelper* text) {
  sendHeader(client, status);
  client.print(F("X-Code: ")); client.println(code); // the page translates the code, the text is for people without the page
  client.println();
  client.println(text);
}

// Replies and returns true if the current password in X-Old is wrong
bool WebSecurity::wrongOld(Print& client) {
  if (!passSet || verify(oldHeader)) return false;
  reply(client, F("403 Forbidden"), locked() ? F("pwLocked") : F("pwWrong"), locked() ? F("Too many wrong passwords, wait 30 seconds.") : F("The current password is wrong."));
  return true;
}

void WebSecurity::changePassword(Print& client) {
  char pass[WEB_PASS_MAX + 1];
  if (wrongOld(client)) return;
  if (!b64Decode(newHeader, pass, sizeof(pass)) || strlen(pass) < WEB_PASS_MIN) {
    reply(client, F("400 Bad Request"), F("pwRule"), F("The new password must have 8-30 characters, letters without diacritics."));
  } else {
    savePassword(pass);
    reply(client, F("200 OK"), F("pwOk"), F("Password saved. Log in as admin."));
  }
  memset(pass, 0, sizeof(pass));
}

// ---------------------------------------------------------------- HTTP
void WebSecurity::beginRequest(RequestLine& l, String& request) {
  l.len = 0;
  l.tooLong = false;
  l.first = true;
  authHeader[0] = oldHeader[0] = newHeader[0] = 0;
  ownPage = false;
  samePage = false;
  refused = 0;
  request = "";
}

bool WebSecurity::feed(char c, RequestLine& l, String& request) {
  if (c == '\r') return false;
  if (c != '\n') {
    if (l.first) { if (request.length() < l.limit) request += c; }
    else if (l.len < sizeof(l.text) - 1) l.text[l.len++] = c;
    else l.tooLong = true;
    return false;
  }
  if (l.first) { l.first = false; return false; }
  if (l.len == 0 && !l.tooLong) return true; // empty line = end of headers
  l.text[l.len] = 0;
  if (!l.tooLong) {
    char own[WEB_B64_MAX];
    if (headerValue(l.text, PSTR("Authorization: Basic "), authHeader)
        || headerValue(l.text, PSTR("X-Old: "), oldHeader)
        || headerValue(l.text, PSTR("X-New: "), newHeader)) {
      // stored
    } else if (headerValue(l.text, PSTR("X-Railduino: "), own)) {
      ownPage = own[0] == '1';
    } else if (pageTag && headerValue(l.text, PSTR("If-None-Match: "), own)) {
      samePage = strstr_P(own, pageTag) != NULL;
    }
  }
  l.len = 0;
  l.tooLong = false;
  return false;
}

bool WebSecurity::readRequest(BufferedClient& client, String& request) {
  RequestLine line;
  line.limit = 400;
  beginRequest(line, request);
  setPeer(client.remoteIP());
  unsigned long start = millis();
  while (client.connected() && millis() - start < 500) {
    if (client.available() && feed(client.read(), line, request)) return true;
  }
  return false;
}

bool WebSecurity::refusal(Print& client, byte n) {
  if (n == 0) { if (refused == 2) client.println(F("Too many wrong passwords, attempts from all devices are counted together. Wait 30 s, then the page loads by itself and you can log in.")); }
  else if (n == 3) client.println(F("\r\nUSB (115200 Bd): password reset"));
  else if (forgotten) client.println((const __FlashStringHelper*)(n == 1 ? forgotten : forgotten + strlen_P(forgotten) + 1));
  return n < 3;
}

bool WebSecurity::authorize(Print& client, const String& request) {
  bool password = request.indexOf(F("GET /password")) != -1;
  bool security = request.indexOf(F("GET /security?")) != -1;
  bool change = password || security || request.indexOf(F("GET /command?")) != -1
                || request.indexOf(F("GET /reboot")) != -1 || request.indexOf(F("?lock=")) != -1
                || request.indexOf(F("GET /pause?")) != -1 || request.indexOf(F("GET /health?")) != -1 || request.indexOf(F("GET /test?")) != -1
                || request.indexOf(F(" /update?")) != -1;

  if (passSet && !verify(authHeader)) {
    refused = refused == 2 || locked() ? 2 : 1;
    if (refused == 2) {
      // Shown by the browser itself when the page is not open yet, it tries again when the lock is over
      reply(client, F("429 Too Many Requests\r\nRefresh: 31"), F("pwLocked"), F("Špatné heslo 5x, pokusy ze všech zařízení se sčítají. Počkej 30 s, stránka se pak načte sama a půjde se přihlásit."));
    } else {
      sendHeader(client, F("401 Unauthorized"));
      // Requests of the page itself (only the LED page is ready for it) get no challenge: Safari would open its login window for each
      // of them, and when the page gives the request up, it forgets the password which has just been filled in
      // The same with icons, the browser asks for them by itself after the page was loaded, without the header and maybe without the password
      bool icon = request.indexOf(F(".ico")) != -1 || request.indexOf(F("/apple-touch")) != -1;
      if (!icon && !(split && ownPage)) client.print(F("WWW-Authenticate: Basic realm=\"Railduino\"\r\n"));
      client.println(F("\r\nPřihlas se jménem admin. / Log in as admin."));
    }
    if (!split) for (byte n = 0; refusal(client, n); n++) ;
    return false;
  }
  if (!change) return true;
  // The browser adds the saved password also to requests started by foreign pages, but such a page cannot add this header
  if (!ownPage) {
    reply(client, F("403 Forbidden"), F("noHeader"), F("Header X-Railduino: 1 is missing."));
    return false;
  }
  if (password) {
    if (request.indexOf(F("?reset=1")) == -1) { changePassword(client); return false; }
    if (wrongOld(client)) return false;
  }
  if (!passSet) {
    reply(client, F("403 Forbidden"), F("readOnly"), F("Read only - set the password first."));
    return false;
  }
  if (security) {
    int from = request.indexOf(F("masterIP="));
    if (from != -1) {
      from += 9;
      String value = request.substring(from, request.indexOf(' ', from));
      IPAddress ip(0, 0, 0, 0);
      if (value.length() > 0 && !ip.fromString(value)) {
        reply(client, F("400 Bad Request"), F("badIp"), F("Not a valid IP address."));
      } else {
        saveMaster(ip);
        reply(client, F("200 OK"), F("ipOk"), ip == IPAddress(0, 0, 0, 0) ? F("Commands are accepted from any address.") : F("Master IP saved."));
      }
    } else {
      reply(client, F("400 Bad Request"), F("badValue"), F("Unknown setting."));
    }
    return false;
  }
  return true;
}

void WebSecurity::printStatus(Print& out) {
  out.print(F("\"passwordSet\":")); out.print(passSet ? 1 : 0);
  out.print(F(",\"masterIP\":\"")); out.print(master);
  out.print(F("\",\"lastCommandIP\":\"")); out.print(lastCommandIP);
  out.print(F("\",\"lastRejectedIP\":\"")); out.print(lastRejectedIP);
  out.print(F("\",\"rejected\":")); out.print(rejected);
}

void WebSecurity::printScript(Print& out) {
  out.print(F("const H={headers:{'X-Railduino':'1'}};let secIP='';let secFirst=true;"
    "function ask(url,opt){return fetch(url,opt||H).then(r=>r.text().then(t=>{if(!r.ok)alert(t);return r.ok?t:null;}));}"
    "function secUpdate(d){let g=i=>document.getElementById(i);secIP=d.lastCommandIP;"
    "g('secWarn').style.display=d.passwordSet?'none':'';g('oldRow').style.display=d.passwordSet?'':'none';"
    "g('secLast').textContent=d.lastCommandIP=='0.0.0.0'?'none yet':d.lastCommandIP;"
    "g('secRej').textContent=d.rejected?d.rejected+' (last from '+d.lastRejectedIP+')':'0';"
    "if(secFirst){g('masterIP').value=d.masterIP=='0.0.0.0'?'':d.masterIP;secFirst=false;}}"
    "function savePass(){let g=i=>document.getElementById(i);let n=g('newPass').value;"
    "if(!/^[ -~]{8,30}$/.test(n)){alert('The new password must have 8-30 characters, letters without diacritics.');return;}"
    "if(n!=g('newPass2').value){alert('The new passwords do not match.');return;}"
    "let h={'X-Railduino':'1','X-New':btoa(n)};let o=g('oldPass').value;"
    "if(o){if(!/^[ -~]*$/.test(o)){alert('The current password is wrong.');return;}h['X-Old']=btoa('admin:'+o);}"
    "ask('/password',{headers:h}).then(t=>{if(t){alert(t);location.reload();}});}"
    "function saveIP(){let v=document.getElementById('masterIP').value.trim();"
    "if(v&&v!=secIP&&!confirm('No command has come from '+v+' yet (last one: '+secIP+'). With a wrong address the module ignores all commands. Save it?'))return;"
    "ask('/security?masterIP='+v).then(t=>{if(t)alert(t);secFirst=true;});}"
    "function reboot(){if(confirm('The module will reboot and switch its outputs off. Continue?'))ask('/reboot').then(t=>{if(t)setTimeout(()=>location.href='/',8000);});}"));
}

void WebSecurity::printSection(Print& out) {
  out.print(F("<div style='margin-bottom:10px;'><table class='outer'><tr><td width='50%'><h3>Password</h3>"
    "<p id='secWarn' style='color:#b00;display:none'>No password is set. The page is read only until you set one.</p>"
    "<table class='other-settings-table'>"
    "<tr id='oldRow'><td>Current password</td><td><input type='password' id='oldPass' maxlength='30' autocomplete='current-password'></td></tr>"
    "<tr><td>New password (8-30)</td><td><input type='password' id='newPass' maxlength='30' autocomplete='new-password'></td></tr>"
    "<tr><td>New password again</td><td><input type='password' id='newPass2' maxlength='30' autocomplete='new-password'></td></tr>"
    "<tr><td></td><td><input type='button' value='Save password' onclick='savePass()'></td></tr></table></td>"
    "<td width='50%'><h3>Miniserver</h3><table class='other-settings-table'>"
    "<tr><td>Miniserver IP</td><td><input type='text' id='masterIP' maxlength='15' style='width:110px' placeholder='any'> "
    "<input type='button' value='Use last' onclick=\"document.getElementById('masterIP').value=secIP=='0.0.0.0'?'':secIP\"> "
    "<input type='button' value='Save' onclick='saveIP()'></td></tr>"
    "<tr><td>Last command from</td><td id='secLast'></td></tr>"
    "<tr><td>Rejected commands</td><td id='secRej'></td></tr>"
    "<tr><td></td><td>Commands from other addresses are ignored. Empty = any address.</td></tr>"
    "</table></td></tr></table></div>"));
}

// ---------------------------------------------------------------- USB
void WebSecurity::handleUsb() {
  static char line[20];
  static byte len = 0;
  while (Serial.available() > 0) {
    char c = Serial.read();
    if (c != '\n' && c != '\r') {
      if (len < sizeof(line) - 1) line[len++] = c; else len = sizeof(line); // too long, ignored
      continue;
    }
    if (len > 0 && len < sizeof(line)) {
      line[len] = 0;
      if (strcmp_P(line, PSTR("password reset")) == 0) {
        clearPassword();
        Serial.println(F("Web password deleted, set a new one on the web page"));
      } else if (strcmp_P(line, PSTR("filter off")) == 0) {
        saveMaster(IPAddress(0, 0, 0, 0));
        Serial.println(F("Master IP filter is off"));
      }
    }
    len = 0;
  }
}
