// Copyright (C) 2026-2027  Ondřej Hala
// SPDX-License-Identifier: GPL-3.0-or-later
/*
  RailduinoDebug - diagnostics of Railduino modules over the web, without USB

  - log of received and sent messages (page /debug, data in /log?since=N)
  - pause: commands from the master are not executed for a limited time, the last requested state is applied at the end
  - health of the module: free memory, longest loop pass, reason of the last restart
*/
#ifndef RAILDUINO_DEBUG_H
#define RAILDUINO_DEBUG_H

#include "RailduinoWeb.h"

#ifndef DEBUG_LOG_SIZE
#define DEBUG_LOG_SIZE 896       // bytes of RAM, 30-45 messages
#endif
#define DEBUG_TEXT_MAX 48        // longer messages are cut in the log
#define DEBUG_PAUSE_MAX 60       // minutes

// What happened with the message
enum LogType {
  LOG_DONE = 0,       // received, executed
  LOG_PAUSED = 1,     // received during the pause, applied later
  LOG_REJECTED = 2,   // received from another address than the master
  LOG_OTHER = 3,      // received, for another module
  LOG_UNKNOWN = 4,    // received, for this module, but not understood
  LOG_SENT = 5,       // sent
  LOG_EVENT = 6,      // event of the module
  LOG_TEST = 7        // command from the debug page
};

// Part of the program that is running, saved for the case of a restart by the watchdog
enum Stage { ST_SETUP = 0, ST_WEB, ST_MODBUS, ST_DHCP, ST_PING, ST_RS485, ST_INPUTS, ST_COMMANDS, ST_ONEWIRE, ST_OUTPUTS, ST_IDLE, ST_RESTART };

class ModuleDebug {
  public:
    // regs = output registers saved during the pause, shadow = buffer of the same size
    void begin(word* regs, word* shadow, byte count);
    void lowSupply(word raw);     // the supply is failing, the next reset is not the button. 0 = it is good again. Can be called from an interrupt
    word checkSupply();           // returns the lowest supply before the restart, 0 = it was good
    word lowestSupply();
    bool pressed(byte count);     // the reset button was pressed this many times in a row, then counts from 0
    void loop();                  // once per loop()
    void stage(byte s);           // marks the running part of the program
    void restart();               // call before an intentional restart

    void log(byte type, IPAddress ip, const char* text, unsigned int len);
    void event(const __FlashStringHelper* text);

    bool paused() { return pauseMs != 0; }
    bool unexpected() { return lastKnown && !lastWanted && !lastButton; } // the last restart was by the watchdog or after a crash
    unsigned int restartCount() { return restarts; }
    // Encloses execution of a received command: during the pause the command changes the shadow registers only
    void commandBegin();
    void commandEnd();

    // Command typed on the debug page, returns true once
    bool takeTestCommand(String* cmd);

    // Returns true if the request was for the debug part. Call after WebSecurity::authorize().
    bool handleRequest(BufferedClient& client, const String& request);
    // The same without the page and without waiting, for a webserver which sends the reply in steps
    bool handleCommand(Print& client, const String& request);       // /pause and /test
    unsigned long logHead(Print& client, unsigned long since);      // returns the number of the first row
    unsigned long logRow(Print& client, unsigned long seq, bool comma);
    bool logMore(unsigned long seq) { return seq < nextSeq; }
    void healthHead(Print& client);
    void healthStages(Print& client);                               // longest run of every part in ms
    void clearMax();
    void printStatus(Print& out); // "pause":0,"pauseMax":... (without a comma at the end)

  private:
    word* regs;
    word* shadow;
    byte regCount;
    unsigned long pauseStart, pauseMs;
    char testCommand[DEBUG_TEXT_MAX];
    byte ring[DEBUG_LOG_SIZE];
    unsigned int head, used;      // oldest byte, number of used bytes
    unsigned long firstSeq, nextSeq;
    unsigned long loopStart;
    unsigned int maxLoop;         // ms, longest pass since start
    byte maxLoopStage, longStage;
    unsigned int stageMax[ST_IDLE + 1];
    unsigned long stageStart;
    unsigned int longStageMs;
    unsigned long loops, loopsPerSecond, secondStart;
    byte lastStage;               // from the previous run
    bool lastKnown, lastWanted, lastButton;
    unsigned long lastUptime;
    unsigned int restarts;

    void swap();
    void endPause(const __FlashStringHelper* text);
    byte peek(unsigned int offset);
    void push(const void* data, byte len);
    void printLog(BufferedClient& client, unsigned long since);
    void printHealth(BufferedClient& client);
};

#endif
