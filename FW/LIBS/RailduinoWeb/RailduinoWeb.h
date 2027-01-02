// Copyright (C) 2026-2027  Ondřej Hala
// SPDX-License-Identifier: GPL-3.0-or-later
/*
  RailduinoWeb - common parts of the Railduino webserver (relay module FW 2.1 and LED module)

  - buffered output to the client
  - password (HTTP Basic, user "admin"), only its salted hash is stored in EEPROM
  - master IP filter: commands (UDP, Modbus TCP) are accepted from one address only
  - forgotten password is deleted over USB (115200 Bd): "password reset"

  HTTP is not encrypted: the password protects against accidental access and foreign web pages,
  not against somebody who can listen to the network traffic.
*/
#ifndef RAILDUINO_WEB_H
#define RAILDUINO_WEB_H

#include <Arduino.h>
#include <Ethernet.h>
#include <avr/wdt.h>

// print(F()) writes byte by byte and every write is one TCP segment, the main page (30 kB) then took over 7 s
// without a watchdog reset - inputs and commands were not processed in the meantime.
class BufferedClient : public Print {
  public:
    BufferedClient(EthernetClient& c) : eth(c), len(0), dead(false), born(millis()) {}
    using Print::write;
    size_t write(uint8_t b) { buf[len++] = b; if (len == sizeof(buf)) flush(); return 1; }
    void flush();
    bool connected() { return eth.connected(); }
    int available() { return eth.available(); }
    int read() { return eth.read(); }
    IPAddress remoteIP() { return eth.remoteIP(); }
    void stop() { flush(); eth.stop(); }
  private:
    EthernetClient& eth;
    uint8_t buf[128];
    uint8_t len;
    bool dead;            // the client does not take the data, the rest is thrown away
    unsigned long born;
};

// Call after every Ethernet.begin(): a client which disappeared (computer went to sleep, cable pulled out) must not block
// the module for the default 32 s, the watchdog would restart it and switch the outputs off after 8 s
void limitTcpTimeouts();
// true when a received UDP packet for the port waits in the Ethernet chip
bool udpDataWaiting(uint16_t port);

#define WEB_PASS_MIN 8
#define WEB_PASS_MAX 30
#define WEB_B64_MAX 52        // base64 of "admin:" + 30 characters + terminating zero
#define WEB_SEC_EEPROM_SIZE 52

struct Sha { uint32_t w[16], s[8]; }; // SHA-256 being computed

// One line of a HTTP request being received
struct RequestLine {
  unsigned int limit;   // longest first line, the rest is thrown away
  union { char text[96]; Sha sha; };
  byte len;
  bool tooLong, first;
};

// Number without a sign, stops at the first other character (end). Too big = 4294967295. Smaller than strtoul() and strtol()
uint32_t readNumber(const char* p, byte base, const char** end = NULL);

class WebSecurity {
  public:
    // Loads the settings, eepromAddr = start of WEB_SEC_EEPROM_SIZE free bytes
    void begin(int eepromAddr);
    bool passwordSet() { return passSet; }
    bool passwordLost();
    void setPeer(IPAddress ip) { peer = ip; } // where the request came from

    // Returns true if commands from this address are accepted
    bool commandAllowed(IPAddress ip);
    // Address the commands are accepted from, 0.0.0.0 = any
    IPAddress masterIP() { return master; }

    // Reads the HTTP request (max. 500 ms), request = first line only
    bool readRequest(BufferedClient& client, String& request);
    // The same without waiting: beginRequest() and then feed() for every character, returns true at the end of headers
    void beginRequest(RequestLine& l, String& request);
    bool feed(char c, RequestLine& l, String& request);
    // ETag of the page in flash; hasPage() = the browser already has this version
    void setPageTag(PGM_P tag) { pageTag = tag; }
    // What to do about a forgotten password, shown with a refused login: two texts separated by zero
    void setForgotten(PGM_P texts) { forgotten = texts; }
    bool hasPage() { return samePage; }
    void reply(Print& client, const __FlashStringHelper* status, const __FlashStringHelper* code, const __FlashStringHelper* text);
    // Checks the password of the request in steps of about 3 ms, returns true if it has to be called again (n starts from 0).
    // Without it authorize() does the same at once in 250 ms.
    bool loginStep(Sha& x, byte& n) { return passSet && verifyStep(authHeader, x, n); }
    // Checks the password and handles /password and /security. Returns true if the sketch should process the request.
    bool authorize(Print& client, const String& request);
    // The text about a wrong password is long, writing it at once takes over 10 ms. With split = true authorize() writes only
    // its beginning and sets refused, the caller then sends parts n = 0, 1, ... by refusal(), which returns false after the last one.
    bool split = false;
    byte refused;                   // 1 = wrong password, 2 = lock, which may end while the reply is being sent
    bool refusal(Print& client, byte n);

    // Parts of the web page and of /status
    void printStatus(Print& out);   // "passwordSet":1,...   (without a comma at the end)
    static void printScript(Print& out);
    static void printSection(Print& out);

    // Commands from USB - call from loop()
    void handleUsb();

    // Default settings: no password, commands from any address. For the request /password?reset=1, authorize() has checked
    // the current password in X-Old and returns true, the sketch deletes its own settings as well.
    void factoryReset() { clearPassword(); saveMaster(IPAddress(0, 0, 0, 0)); }

  private:
    bool blank();
    int addr;
    bool passSet;
    byte salt[8];
    byte hash[32];
    IPAddress master;
    IPAddress lastCommandIP;
    IPAddress lastRejectedIP;
    unsigned int rejected;
    byte wrongPasswords;
    unsigned long lockedSince;
    char acceptedAuth[WEB_B64_MAX]; // last verified login, so that the slow hash is not computed for every request
    IPAddress peer, acceptedIP;     // the login above works during the lock only from its own address
    char authHeader[WEB_B64_MAX];
    char oldHeader[WEB_B64_MAX];
    char newHeader[WEB_B64_MAX];
    bool ownPage;                   // request has header X-Railduino, foreign web pages cannot send it

    PGM_P pageTag = NULL;
    PGM_P forgotten = NULL;
    bool samePage;

    bool locked();
    bool verify(char* b64);
    bool verifyStep(char* b64, Sha& x, byte& n);
    bool hashStep(Sha& x, byte& n);
    void savePassword(const char* password);
    void clearPassword();
    void saveMaster(IPAddress ip);
    void changePassword(Print& client);
    bool wrongOld(Print& client);
};

#endif
