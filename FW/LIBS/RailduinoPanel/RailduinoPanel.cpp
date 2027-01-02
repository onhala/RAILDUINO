// Copyright (C) 2026-2027  Ondřej Hala
// SPDX-License-Identifier: GPL-3.0-or-later
#include "RailduinoPanel.h"
#include <utility/w5100.h>

enum { READING, LOGIN, ANSWER, REPLYING, CLOSING };
enum { K_NONE, K_IDLE, K_ENDING };     // kinds of connections with a time limit

void Panel::begin(EthernetServer* s, uint16_t p, WebSecurity* sec, Handler h) {
  server = s;
  port = p;
  security = sec;
  security->split = true;
  handler = h;
  served = dropped = 0;
  afterReply = NULL;
  reset();
}

void Panel::reset() {
  sock = MAX_SOCK_NUM;
  memset(kind, K_NONE, sizeof(kind));
}

void Panel::take(uint8_t s) {
  sock = s;
  state = READING;
  born = millis();
  step = NULL;
  stepNo = 0;
  pageLeft = pageLeft2 = 0;
  sending = false;
  used = 0;
  outLen = inPos = inLen = 0;
  line.limit = 180; // the longest one is /command?desc= with 40 encoded characters
  security->beginRequest(line, request);
  security->setPeer(EthernetClient(s).remoteIP());
}

// The connection does not work any more
void Panel::drop() {
  uint8_t s = sock;
  sock = MAX_SOCK_NUM;
  request = (const char*)NULL; // "" would keep the memory
  dropped++;
  Ethernet.socketClose(s);
  if (afterReply) afterSince = millis();
}

// Finds a new request and closes connections nobody needs. A cheaper and non-blocking version of EthernetServer::available().
void Panel::scan() {
  bool listening = false, taken = sock != MAX_SOCK_NUM;
  uint8_t sockets = W5100.getChip() == 51 ? 4 : MAX_SOCK_NUM;
  uint8_t next = MAX_SOCK_NUM;
  uint16_t now = millis();
  for (uint8_t i = 0; i < sockets; i++) {
    if (EthernetServer::server_port[i] != port) { kind[i] = K_NONE; continue; }
    if (i == sock) { kind[i] = K_NONE; continue; }
    byte k = K_NONE;
    uint8_t st = Ethernet.socketStatus(i);
    if (st == SnSR::CLOSED) { EthernetServer::server_port[i] = 0; continue; }
    taken = true;
    if (st == SnSR::LISTEN) listening = true;
    else if (st == SnSR::ESTABLISHED || st == SnSR::CLOSE_WAIT) {
      if (Ethernet.socketRecvAvailable(i) > 0) { if (next == MAX_SOCK_NUM) next = i; }
      else if (st == SnSR::CLOSE_WAIT) Ethernet.socketDisconnect(i);
      else k = K_IDLE;
    } else k = K_ENDING;
    if (k != kind[i]) { kind[i] = k; since[i] = now; }
    else if (k == K_IDLE && (uint16_t)(now - since[i]) > PANEL_IDLE_MAX) Ethernet.socketDisconnect(i);
    else if (k == K_ENDING && (uint16_t)(now - since[i]) > PANEL_CLOSE_MAX) Ethernet.socketClose(i);
  }
  if (!listening && !(single && taken)) server->begin();
  if (sock == MAX_SOCK_NUM && next != MAX_SOCK_NUM && !afterReply) take(next);
}

// ---------------------------------------------------------------- output
size_t Panel::write(uint8_t b) {
  outBuf[outLen++] = b;
  if (outLen == sizeof(outBuf)) flushOut();
  return 1;
}

void Panel::flushOut() {
  // More than the memory of the chip is never written, see PANEL_STEP_MAX
  if (outLen && used + outLen <= 2048) used += Ethernet.socketBufferData(sock, used, outBuf, outLen);
  outLen = 0;
}

void Panel::send() {
  flushOut();
  if (!used) return;
  SPI.beginTransaction(SPI_ETHERNET_SETTINGS);
  W5100.writeSnIR(sock, SnIR::SEND_OK | SnIR::TIMEOUT);
  W5100.execCmdSn(sock, Sock_SEND);
  SPI.endTransaction();
  sending = true;
}

bool Panel::refusal(Panel& out, unsigned int n) { return out.security->refusal(out, n); }

// ---------------------------------------------------------------- input
int Panel::available() {
  if (inPos < inLen) return inLen - inPos;
  int n = Ethernet.socketRecv(sock, inBuf, sizeof(inBuf));
  inPos = 0;
  inLen = n > 0 ? n : 0;
  return inLen;
}

int Panel::read() {
  if (!available()) return -1;
  return inBuf[inPos++];
}

bool Panel::gone() {
  if (available()) return false;
  return Ethernet.socketStatus(sock) != SnSR::ESTABLISHED;
}

// ----------------------------------------------------------------
void Panel::loop() {
  if (afterReply && sock == MAX_SOCK_NUM && millis() - afterSince > 100) {
    void (*f)() = afterReply;
    afterReply = NULL;
    f();
  }
  scan();
  if (sock == MAX_SOCK_NUM) return;

  uint8_t st = Ethernet.socketStatus(sock);
  if ((st != SnSR::ESTABLISHED && st != SnSR::CLOSE_WAIT) || millis() - born > PANEL_REPLY_MAX) { drop(); return; }

  if (sending) {
    SPI.beginTransaction(SPI_ETHERNET_SETTINGS);
    uint8_t ir = W5100.readSnIR(sock);
    SPI.endTransaction();
    if (ir & SnIR::TIMEOUT) { drop(); return; }
    if (!(ir & SnIR::SEND_OK)) return;
    sending = false;
    used = 0;
  }

  if (state == READING) {
    bool complete = false;
    for (byte n = 0; n < 96 && !complete && available(); n++) {
      // Growing by one character could copy the whole text every time and need its double size
      if (line.first) {
        unsigned int size = request.length();
        if (size == 0 || size == 32) request.reserve(size + 32);
        else if (size == 64) request.reserve(line.limit);
      }
      complete = security->feed(read(), line, request);
    }
    if (!complete) {
      if (!available() && (st == SnSR::CLOSE_WAIT || millis() - born > PANEL_IDLE_MAX)) drop();
      return;
    }
    state = LOGIN;
    loginNo = 0;
    return;
  }

  if (state == LOGIN) { // the headers are stored, the memory of the last line is free
    if (!security->loginStep(line.sha, loginNo)) state = ANSWER;
    return;
  }

  if (state == ANSWER) { // not in the same pass as the last step of the login
    state = REPLYING;
    if (!(guard && guard(*this, request))) {
      if (security->authorize(*this, request)) handler(*this, request);
      else if (security->refused) step = refusal;
    }
    request = (const char*)NULL;
    flushOut();
    return;
  }

  // The chip may still keep a part of the previous data
  if (!used && Ethernet.socketSendAvailable(sock) < 2048) return;

  if (state == REPLYING) {
    if (step) {
      if (used + PANEL_STEP_MAX > 2048) { send(); return; }
      if (!step(*this, stepNo)) step = NULL;
      if (stepNo < 65535) stepNo++;
      flushOut();
      return;
    }
    if (pageLeft) {
      byte part[64];
      for (uint16_t sum = 0; sum < PANEL_PAGE_STEP && pageLeft;) {
        byte n = pageLeft < sizeof(part) ? pageLeft : sizeof(part);
        memcpy_P(part, pageData, n);
        used += Ethernet.socketBufferData(sock, used, part, n);
        pageData += n; pageLeft -= n; sum += n;
        if (!pageLeft) { pageData = pageData2; pageLeft = pageLeft2; pageLeft2 = 0; }
      }
      if (used + PANEL_PAGE_STEP > 2048 || !pageLeft) send();
      return;
    }
    state = CLOSING;
    if (used || outLen) { send(); return; }
  }

  // CLOSING, everything was delivered
  uint8_t s = sock;
  sock = MAX_SOCK_NUM;
  served++;
  if (afterReply) afterSince = millis();
  Ethernet.socketDisconnect(s);
}
