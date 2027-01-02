// Copyright (C) 2026-2027  Ondřej Hala
// SPDX-License-Identifier: GPL-3.0-or-later
/*
  RailduinoPanel - webserver which never makes the module wait

  One request at a time is processed in small steps, one step in every pass of loop(). Commands, lights and sensors run
  between the steps. Waiting for the network is never done in a loop, only by returning and trying again in the next pass.
  - a reply is written directly to the memory of the network chip (2 kB), so it takes no RAM
  - connections without a request are closed after a while: browsers open them in advance and the W5100 has only 4 sockets
*/
#ifndef RAILDUINO_PANEL_H
#define RAILDUINO_PANEL_H

#include <Arduino.h>
#include <Ethernet.h>
#include <RailduinoWeb.h>

#define PANEL_IDLE_MAX 2500      // ms, connection without a request
#define PANEL_REPLY_MAX 15000    // ms, the whole reply, a longer one is cut
#define PANEL_CLOSE_MAX 1000     // ms, the other side does not confirm the end of the connection
#define PANEL_STEP_MAX 700       // bytes, longest output of one step
#define PANEL_PAGE_STEP 512      // bytes of the page from flash sent in one pass
#define PANEL_SOCKETS 8

class Panel : public Print {
  public:
    // Writes part n of the reply, returns false after the last one. It may also read the body of the request.
    typedef bool (*Step)(Panel& out, unsigned int n);
    // Called once for every authorized request, chooses the reply
    typedef void (*Handler)(Panel& out, const String& request);

    void begin(EthernetServer* server, uint16_t port, WebSecurity* security, Handler handler);
    void loop();                       // once per loop() of the sketch
    bool (*guard)(Panel& out, const String& request) = NULL; // called before the login is checked, returns true if it has replied
    void reset();                      // after a reset of the network chip
    bool single = false;               // only one socket for the web, the other one belongs to another server
    bool busy() { return sock != MAX_SOCK_NUM; }

    // Used by the handler
    void steps(Step s) { step = s; }
    // Data from flash, they may be in two parts
    void page(const uint8_t* data, uint16_t len, const uint8_t* data2 = NULL, uint16_t len2 = 0) { pageData = data; pageLeft = len; pageData2 = data2; pageLeft2 = len2; }
    void after(void (*f)()) { afterReply = f; }   // called when the reply was delivered

    // Body of the request, never waits
    int available();
    int read();
    bool gone();                       // no more data will come
    void extend() { born = millis(); } // a long transfer is still going on

    using Print::write;
    size_t write(uint8_t b);

    unsigned int served, dropped;      // finished and broken replies, for diagnostics

  private:
    EthernetServer* server;
    uint16_t port;
    WebSecurity* security;
    Handler handler;
    Step step;
    void (*afterReply)();
    unsigned long afterSince;
    const uint8_t *pageData, *pageData2;
    uint16_t pageLeft, pageLeft2;
    String request;
    RequestLine line;
    uint8_t sock;                      // MAX_SOCK_NUM = no request
    byte state, loginNo;
    unsigned int stepNo;
    unsigned long born;
    bool sending;                      // the chip has not confirmed the last part yet
    uint16_t used;                     // bytes written to the chip and not sent yet
    byte outBuf[32], outLen;
    byte inBuf[32], inPos, inLen;
    uint16_t since[PANEL_SOCKETS];     // time of the last change of the socket
    byte kind[PANEL_SOCKETS];

    static bool refusal(Panel& out, unsigned int n); // the rest of the reply to a wrong password
    void scan();
    void take(uint8_t s);
    void drop();
    void flushOut();
    void send();
};

#endif
