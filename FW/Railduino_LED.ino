/*
    Copyright (C) 2021  Ing. Pavel Sedlacek
    Copyright (C) 2026-2027  Ondřej Hala
    Modified version, changes since December 2026: https://github.com/onhala/RAILDUINO
    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.
    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.
    You should have received a copy of the GNU General Public License
    along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/


/*
   UDP syntax:
   signals:
     DS18B20 1wire sensor packet:    rail1 1w2 2864fc3008082 25.44
     DS2438 1wire sensor packet:     rail1 1w1 2612c3102004f 25.44 1.23 0.12
   commands:
     rgb led command :               rail1 led2 rgb 255000127    // lowest byte is red color 0-255
     dim led command:                rail1 led5 dim 255           // dimming function 0-255
     blk led command:                rail1 led1 blk 500           // breathing, half period in ms 0-9999 (full cycle = 2 x value), 0 = steady
     analog output:                  rail1 ao2 255                // 0-255 = 0-10V
     reset command:                  rail1 rst                    
   default scan cycles:
     1wire cycle:                    60000 ms    // 5000-60000 ms, it is set in the webserver; one step of the measurement
                                                 // takes 2 s, so the real cycle is longer with more sensors
     heart beat cycle(only RS485):   60000 ms
     LAN check (gateway ping):       10000 ms    // it never waits; Ethernet module re-initialized after 3 failed pings in a row,
                                                 // but not when somebody communicates with the module
   watchdog: 8 s, the board restarts when the main loop gets stuck

   webserver (port 80): status, manual control, settings, page in FW/web, built by FW/web/build.py
     - it has the lowest priority, every pass of the main loop does only a small step for it
     - read only until a password is set, user name is admin
     - with Miniserver IP set, UDP and Modbus TCP commands from other addresses are ignored
     - forgotten password: send "password reset" over USB (115200 Bd), "filter off" turns the IP filter off
     - MODBUS TCP is off by default, it is enabled in the webserver

   MODBUS TCP commands: FC1 - FC16
   MODBUS RTU commands: FC3, FC6, FC16
   
   MODBUS register map (1 register = 2 bytes = 16 bits)
          register number            description
          0                          rgb output 1 - red color
          1                          rgb output 1 - green color
          2                          rgb output 1 - blue color
          3                          rgb output 1 - brightness value (dim)
          4                          rgb output 1 - blink half period in ms (blk)
          ...
          85                         rgb output 16 - red color
          86                         rgb output 16 - green color
          87                         rgb output 16 - blue color
          88                         rgb output 16 - brightness value (dim)
          89                         rgb output 16 - blink half period in ms (blk)
          
          90                         analog output 1 - pwm value  0-255
          ...
          101                        analog output 12 - pwm value  0-255
          
          110                        1wire ch.1 - U1WTVSL 1 Temp (value multiplied by 100)
          111                        1wire ch.1 - U1WTVSL 1 Hum (value multiplied by 100)
          112                        1wire ch.1 - U1WTVSL 1 Light (value multiplied by 100)
          110                        1wire ch.1 - U1WTVSL 2 Temp (value multiplied by 100)
          111                        1wire ch.1 - U1WTVSL 2 Hum (value multiplied by 100)
          112                        1wire ch.1 - U1WTVSL 2 Light (value multiplied by 100)
          ...
          140                        1wire ch.2 - U1WTVSL 1 Temp (value multiplied by 100)
          141                        1wire ch.2 - U1WTVSL 1 Hum (value multiplied by 100)
          142                        1wire ch.2 - U1WTVSL 1 Light (value multiplied by 100)
          140                        1wire ch.2 - U1WTVSL 2 Temp (value multiplied by 100)
          141                        1wire ch.2 - U1WTVSL 2 Hum (value multiplied by 100)
          142                        1wire ch.2 - U1WTVSL 2 Light (value multiplied by 100)
          ...
          
          170                         DS18B20 values (up to 10 sensors) 
   
   Combination of 1wire sensors must be up to 10pcs maximum
   
   using RS485 the UDP syntax must have \n symbol at the end of the command line
     
*/

//#define dbg(x) Serial.print(x);
#define dbg(x) ;
//#define dbgln(x) Serial.println(x);
#define dbgln(x) ;

#define ver 1.1
#define fwVer "LED 1.1 22122026.8.5.1"

#include <SimpleModbusSlave.h>
#include <OneWire.h>
#include <DS2438.h>
#include <Ethernet.h>
#include <EthernetUdp.h>
#include <MgsModbus.h>
#include <FastLED.h>             // only for the breathing curve
#include <RailduinoLed.h>
#include <utility/w5100.h>
#include <EEPROM.h>
#include <RailduinoWeb.h>
#include <RailduinoDebug.h>
#include <RailduinoUpdate.h>
#include <RailduinoPanel.h>
#include <panel_page.h>
#include <avr/wdt.h>

byte mac[] = {0xDE, 0xAD, 0xBE, 0xEF, 0xFE, 0};
unsigned int listenPort = 44444;
unsigned int sendPort = 55554;
unsigned int remPort = 55555;
IPAddress listenIpAddress;
IPAddress sendIpAddress(255, 255, 255, 255);

#define rgbOutFirstByte 0
#define anaOutFirstByte 90
#define oneWireTempByte 110
#define oneWireVadByte 111
#define oneWireVsensByte 112
#define oneWireDS18B20Byte 170
#define UDP_TX_PACKET_MAX_SIZE 48
#define inputPacketBufferSize UDP_TX_PACKET_MAX_SIZE
char inputPacketBuffer[UDP_TX_PACKET_MAX_SIZE];
#define outputPacketBufferSize 100
char outputPacketBuffer[outputPacketBufferSize];

EthernetUDP udpRecv;
EthernetUDP udpSend;
EthernetServer server(80);
Panel panel;                     // webserver working in small steps
WebSecurity security;            // password of the webserver, master IP filter
UPDATE_FIRMWARE_MARKER("led", fwVer)
ModuleDebug debug;               // message log, pause of the master, health of the module
FirmwareUpdate update;           // update of the firmware over the web
word pausedOutputs[anaOutFirstByte + 12]; // outputs requested by the master during the pause

#define EEPROM_MODBUSON 1        // 1 = MODBUS TCP enabled
#define EEPROM_1WIRECYCLE 10     // unsigned long, same as in FW 2.1
#define EEPROM_DESCRIPTION 91
#define EEPROM_LED_NAMES 200     // 16 x 41 bytes, names stored by FW up to 22122026.4, they can be only shown and deleted
#define EEPROM_AO_NAMES 856      // 12 x 41 bytes
#define EEPROM_SECURITY 3000     // WEB_SEC_EEPROM_SIZE bytes, same as in FW 2.1
#define EEPROM_VCC_REF 3060      // calibration of the 5 V measurement: word and its complement, it belongs to the processor, so default settings keep it
bool modbusTcpOn = false;

#define ledFrameTime 10          // refresh of LED outputs (ms)
#define testLedTime 5000         // white light started from the webserver to find the channel (ms)
byte testLed = 0;                // 1-16, 0 = off
unsigned long testLedStart = 0;
#define findTime 30000           // both lights of the module alternate to find it in the cabinet (ms)
#define findBlink 125
bool finding = false;
unsigned long findStart = 0;

#define oneWireCycleMin 5000
#define oneWireCycleMax 60000
unsigned long oneWireCycle = 60000; // cycle of 1-Wire sensors (ms)
#define oneWireSearchCycle 60000 // looking for new sensors (ms)
#define oneWireSearchStep 100    // pause between two found sensors (ms)
#define oneWireSubCycle 2000     // one step of the measurement (ms), same as in FW 2.1
#define heartBeatCycle 60000
#define lightCycle 1500          // ms, one group of flashes of the status light
#define lightLong 2200           // ms, the same for 4 and 5 flashes
#define lightFlash 60            // ms, length of a flash
#define lightStep 260            // ms, from a flash to the next one in the group
#define trafficFlash 40          // ms, the second light after every message
#define blinkTimePer 500
#define commLedTimeOn 50
#define commLedTimeOff 50
#define debouncingTime 5
#define serial3TxControl 16
#define rs485MaxMsgLen 64        // max. length of text message received from RS485
#define rs485Silence 25          // message without line ending is processed after this silence (ms)

#define numOfLEDControllers 16
const byte ledOutPins[numOfLEDControllers] = {29, 27, 25, 23, 21, 20, 19, 18, 47, 48, 49, 69, 68, 67, 66, 65};

#define numOfAnaOuts 12
const byte anaOutPins[numOfAnaOuts] = {44, 45, 46, 2, 3, 5, 6, 7, 8, 9, 11, 12};
#define numOfDipSwitchPins 7
const byte dipSwitchPins[numOfDipSwitchPins] = {57, 58, 59, 62, 56, 55, 54};
byte dipAtStart;                // bits 0 to 3 = switches 4 to 1 (address 1, 2, 4, 8), bits 4 to 6 = switches 5 to 7, only 7 switches are connected to the processor
#define numOfLedPins 2
const byte ledPins[numOfLedPins] = {13, 17};
int boardAddress = 0;
int ethOn = 0;
int rtuOn = 0;
long baudRate = 115200;
bool ticTac = 0;

String boardAddressRailStr;

class Timer {
  private:
    unsigned long timestampLastHitMs;
    unsigned long sleepTimeMs;
  public:
    boolean isOver();
    void sleep(unsigned long sleepTimeMs);
};

boolean Timer::isOver() {
    if (millis() - timestampLastHitMs < sleepTimeMs) {
        return false;
    }
    timestampLastHitMs = millis();
    return true;
}

void Timer::sleep(unsigned long sleepTimeMs) {
    this->sleepTimeMs = sleepTimeMs;
    timestampLastHitMs = millis();
}

Timer oneWireTimer;
Timer oneWireSubTimer;
Timer analogTimer;
Timer heartBeatTimer;
Timer checkEthernetTimer;

// Ethernet robustness (ported from Railduino FW 2.1)
#define dhcpTimeout 3000         // DHCP request timeout (ms) - must stay well below watchdog time (8 s)
#define dhcpResponseTimeout 1500 // DHCP response timeout (ms)
#define dhcpRetryDelay 60000     // Delay between DHCP retries after failure (ms)
#define checkEthernetCycle 10000 // LAN check (gateway ping) cycle (ms)
#define pingTimeout 2000         // Gateway ping reply timeout (ms), nothing waits for it
#define busyCommands 50          // more commands per second = the web answers 503, commands go first
#define commandAliveTime 330000  // Command from the master received within this time (ms) = LAN works, do not reset the module
                                 // (Loxone repeats commands every 300 s; a reset throws away commands waiting in the module)
#define pingRetryDelay 60000     // Gateway ping cycle while the gateway is down but commands are coming (ms)
#define pingFailLimit 3          // Failed gateway pings in a row before Ethernet module re-init
bool dhcpSuccess = false;
bool commandReceived = false;    // command for this board was received over LAN since start
bool gatewayDown = false;        // gateway does not answer, but commands are coming
unsigned long lastCommandTime = 0;
unsigned long lastWebTime = 0;   // last request, 0 = none
unsigned long commandCount = 0;  // commands for this module received over LAN since start
unsigned long heardTime = 0;     // last command of the master by any way: UDP, text on RS485, a write over Modbus
bool heard = false;
word commandsNow = 0, commandsPerSecond = 0;
IPAddress ethIP, ethSubnet, ethGateway, ethDns; // last known IP configuration (restored after re-init)

bool pingRunning = false;        // the ping uses the socket of udpSend

MgsModbus Mb;

OneWire ds[2] = {64, 63};
DS2438 ds2438[2] = {&ds[0], &ds[1]};
byte oneWireData[12];
byte oneWireAddr[8];

#define maxSensors 10
byte readstage = 0, resolution = 11;
byte DS2438count[2], DS18B20count[2];
bool moreFound = false;
bool moreSensors[2];             // more than maxSensors on the bus
byte sensors2438[2][maxSensors][8], sensors18B20[2][maxSensors][8];

// Last valid values for the webserver
struct SensorValue { float temp; byte errors; bool valid; word at, reads, bad, silent; byte hot; }; // at = time of the last valid reading in s, lower 16 bits
struct HumidityValue : SensorValue { float vad, vsens; }; // DS2438 measures two voltages as well
HumidityValue values2438[2][maxSensors];
SensorValue values18B20[2][maxSensors];
// reads = all attempts, bad = damaged data (noise, long cable), silent = no answer, hot = exactly 85 C, the value after power-on of DS18B20

// Diagnostics of the 1-Wire buses. Chips which are not thermometers are only shown, their data must not be sent as a temperature
#define maxOthers 4
byte others[2][maxOthers][8], othersCount[2];
bool busAnswers[2];              // somebody answered to the last reset of the bus
word busLevel[2] = {1023, 1023}; // voltage of the idle wire, 0-1023 = 0-5 V
#define busLowLevel 200          // about 1 V, lower = short circuit or something holds the wire
bool oneWireScan = false;        // request from the web: search now, counters from zero
enum { READ_OK, READ_BAD, READ_SILENT };

// The Arduino IDE does not generate prototypes behind the long texts of the web page
void handleWebRequest(Panel& out, const String& request);
void pingEnd(bool answered);
void processCommands();
bool isForThisModule(const char* msg);
void dssetresolution(OneWire ow, byte addr[8], byte resolution);
bool executeCommand(const String& cmd, bool* restart);
void defaultSettings();
void printAddress(Print& out, byte addr[]);
void sensorMsg(byte bus, byte addr[], float temp);
bool addChip(byte bus, byte* addr);
void checkBus(byte bus);
void measureBuses();
void watchVcc();
void storeValue(SensorValue& s, byte result, float temp);
void sendMsg();

void setup() {
    // Watchdog stays enabled after a watchdog reset - disable it until setup is done
    MCUSR = 0;
    wdt_disable();

    memset(Mb.MbData, 0, sizeof(Mb.MbData));
    update.setDebug(&debug);
    debug.begin(Mb.MbData, pausedOutputs, anaOutFirstByte + numOfAnaOuts);
    loadVccRef();
    supplyDropped(debug.checkSupply());
    watchVcc();
    
    Serial.begin(115200);  
   
    dbg("Railduino firmware version: ");
    dbgln(ver);
    
    for (int i = 0; i < numOfLEDControllers; i++) {
        pinMode(ledOutPins[i], OUTPUT);
        Mb.MbData[rgbOutFirstByte + i * 5 + 3] = 255;
    }

    for (int i = 0; i < numOfAnaOuts; i++) {
        pinMode(anaOutPins[i], OUTPUT);
    }

    for (int i = 0; i < numOfLedPins; i++) {
        pinMode(ledPins[i], OUTPUT);
    }

    digitalWrite(ledPins[0], HIGH); // starting and waiting for the IP address, see statusLed()
    heartBeatTimer.sleep(heartBeatCycle);
 
    for (int i = 0; i < 4; i++) {
        pinMode(dipSwitchPins[i], INPUT);
        if (!digitalRead(dipSwitchPins[i])) { boardAddress |= (1 << i); }
    }

    pinMode(dipSwitchPins[4], INPUT);
    if (!digitalRead(dipSwitchPins[4]))  { ethOn = 1; dbgln("Ethernet ON");} else { ethOn = 0; dbgln("Ethernet OFF");}

    pinMode(dipSwitchPins[5], INPUT); 
    if (!digitalRead(dipSwitchPins[5]))  { rtuOn = 1; dbgln("485 RTU ON ");} else { rtuOn = 0; dbgln("485 RTU OFF");}
    
    dipAtStart = readDip();
    dbg(baudRate);
    dbgln(" Bd");
            
    boardAddressRailStr = F("rail");
    boardAddressRailStr += boardAddress;

    security.begin(EEPROM_SECURITY);
    Mb.MbsFilter = [](IPAddress ip) -> boolean { return security.commandAllowed(ip); };
    Mb.MbsSingle = true;
    Mb.MbsWriteFilter = []() -> boolean { heardMaster(); return !debug.paused(); }; // registers can be read during the pause
    modbus_write_filter = []() -> bool { heardMaster(); return !debug.paused(); };  // the same for Modbus RTU
    // 5 presses of the reset button in a row = default settings. Both lights blink fast for 3 s first, another reset cancels it
    if (debug.pressed(5)) {
      for (byte i = 0; i < 30; i++) {
        digitalWrite(ledPins[0], i % 2);
        digitalWrite(ledPins[1], i % 2 == 0);
        delay(100);
      }
      defaultSettings();
      debug.event(F("default settings by the button"));
    }
    modbusTcpOn = EEPROM.read(EEPROM_MODBUSON) == 1;
    panel.single = modbusTcpOn; // W5100 has 4 sockets: 2 for commands and messages, 1 for Modbus, 1 for the web
    unsigned long savedCycle;
    EEPROM.get(EEPROM_1WIRECYCLE, savedCycle);
    if (savedCycle >= oneWireCycleMin && savedCycle <= oneWireCycleMax) oneWireCycle = savedCycle; // erased EEPROM = default

    if (ethOn) {
      mac[5] = (0xED + boardAddress);
      listenIpAddress = IPAddress(192, 168, 150, 150 + boardAddress);
      // Short DHCP timeouts instead of the default 60 s: with the watchdog on, the main loop must not block
      // for long, and DHCP renewal in IPrenew() uses the same timeouts.
      for (int i = 0; i < 3 && !dhcpSuccess; i++) {
        dhcpSuccess = Ethernet.begin(mac, dhcpTimeout, dhcpResponseTimeout);
      }
      if (dhcpSuccess) {
        saveEthConfig();
      } else {
        dbgln("Failed to configure Ethernet using DHCP, using Static Mode, DHCP retried in background");
        Ethernet.begin(mac, listenIpAddress);
      }
      limitTcpTimeouts();
      checkEthernetTimer.sleep(checkEthernetCycle);
         
      udpRecv.begin(listenPort);
      udpSend.begin(sendPort);
      server.begin();
      security.setPageTag(panelTag);
      security.setForgotten(PSTR("\r\nZapomenuté heslo: stiskni na desce 5x reset, vždy až se kontrolka znovu rozsvítí, nejpozději do 10 s. Smaže heslo i ostatní nastavení.\0"
        "Forgotten password: press reset on the module 5 times, each time when its light comes on again, within 10 s. It deletes the password and the other settings."));
      panel.begin(&server, 80, &security, handleWebRequest);
      panel.guard = refuseLowVoltage;

      dbg("IP: ");
      printIPAddress();
      dbgln();
    }




    Serial3.begin(baudRate);
    pinMode(serial3TxControl, OUTPUT);
    digitalWrite(serial3TxControl, 0);

    if (rtuOn) {
      modbus_configure(&Serial3, baudRate, SERIAL_8N1, boardAddress, serial3TxControl, MbDataLen, Mb.MbData); 
    }
    
    dbg("Address: ");
    dbgln(boardAddress);

    lookUpSensors();

    wdt_enable(WDTO_8S);
}

void loop() {

    wdt_reset();
    debug.loop();

    security.handleUsb();

    debug.stage(ST_COMMANDS);
    processCommands();

    debug.stage(ST_ONEWIRE);
    processOnewire();

    statusLed();
    measureVcc();
    checkFlash();
    statusMsg();

    debug.stage(ST_OUTPUTS);
    setLedsShow();

    setAnaOut();
       
    if (ethOn) {
      debug.stage(ST_WEB);
      if (eeprom_is_ready()) panel.loop(); // it reads EEPROM, that would wait for the byte which is being written
      saveNextByte();
      debug.stage(ST_MODBUS);
      if (modbusTcpOn) Mb.MbsRun();
      debug.stage(ST_DHCP);
      IPrenew();
      debug.stage(ST_PING);
      pingLoop();
      if (checkEthernetTimer.isOver()) {
        checkEthernet();
        checkEthernetTimer.sleep(gatewayDown ? pingRetryDelay : checkEthernetCycle);
      }
    }

    debug.stage(ST_RS485);
    if (rtuOn) {modbus_update(); heartBeat();}   

}

// Without 24 V (USB only) the inputs of the switches have no supply and all of them look like ON, also those of the address.
// A switch which is really ON holds its input at zero even against the pull-up of the processor, a dead input rises a little.
#define dipDeadLevel 40          // 0-1023, higher = the input is not held by a switch
word dipLevel[numOfDipSwitchPins];
byte supply = 3;                 // 1 = 24 V is on, 0 = it is missing, 2 = unknown (all switches are ON), 3 = not measured yet
void measureDip() {
  byte state = 2;
  for (byte i = 0; i < numOfDipSwitchPins; i++) {
    byte pin = dipSwitchPins[i];
    dipLevel[i] = 1023;
    if (digitalRead(pin)) { if (state == 2) state = 1; continue; }
    pinMode(pin, INPUT_PULLUP);
    delayMicroseconds(100);
    dipLevel[i] = analogRead(pin);
    pinMode(pin, INPUT);
    if (dipLevel[i] > dipDeadLevel) state = 0;
  }
  if (state == 0 && supply != 0) debug.event(F("24 V supply is probably missing"));
  supply = state;
}

// 5 V of the processor in mV, measured against its internal 1.1 V reference (accuracy about 10 % without the calibration, a drop is seen better).
// The input 24 V and the current cannot be measured on this board.
unsigned int vcc = 0;
unsigned int vccMin = 0;
// The processor needs 4.5 V at 16 MHz, but it is stopped only below 2.7 V. Between them it may write nonsense, so nothing is stored
// to EEPROM or flash. A real module was stopped by its supply already between 4.6 and 4.4 V, so a lower limit would never be reached.
#define vccLimit 4500            // mV
byte vccBad = 0;                 // measurements left until the voltage is considered good again, 3 s
word vccRef = 1100;              // mV, the internal reference, 1.0 - 1.2 V according to the datasheet, calibrated by a multimeter on the web
word vccMean = 0;                // average of about 16 measurements, 16 times larger
#define vccRaw(mv) (vccRef * 1024UL / (mv)) // the reference measured against the supply: a lower supply = a higher number
volatile bool vccWatch = false;  // false = the converter is used by analogRead()
volatile byte vccSettle = 10;    // the reference needs time to settle
volatile word vccNow = 0;        // the last measurement
volatile word vccDrop = vccRaw(vccLimit); // a higher number = the supply is failing, set to about 6 % below the usual voltage
volatile word vccWorst = 0;      // the lowest supply since the last measureVcc(), two measurements in a row

// The supply falls to the reset within milliseconds, so it is measured every millisecond, also in setup() and while
// the sensors are read. Takes the result of the conversion started a millisecond ago, about 5 us. Writing to flash switches it off.
ISR(TIMER0_COMPB_vect) {
  static word last = 0;
  if (!vccWatch || bit_is_set(ADCSRA, ADSC)) return;
  word value = ADC;
  if (vccSettle) { vccSettle--; last = 0; }
  else {
    word both = value < last ? value : last;
    last = vccNow = value;
    if (both > vccWorst) {
      vccWorst = both;
      if (both > vccDrop) debug.lowSupply(both);
    }
  }
  ADCSRA |= _BV(ADSC);
}

void watchVcc() {
  ADCSRB &= ~_BV(MUX5);
  ADMUX = _BV(REFS0) | 0x1E;
  vccSettle = 10;
  vccWatch = true;
  OCR0B = 128; // between two ticks of millis()
  TIMSK0 |= _BV(OCIE0B);
}

void loadVccRef() {
  word ref, check;
  EEPROM.get(EEPROM_VCC_REF, ref);
  EEPROM.get(EEPROM_VCC_REF + 2, check);
  if (check == (word)~ref && ref >= 950 && ref <= 1250) vccRef = ref;
}

// mv = 5 V according to a multimeter, 0 = without the calibration
bool calibrateVcc(word mv) {
  word ref = 1100;
  if (mv) ref = ((unsigned long)mv * vccMean / 16 + 512) / 1024;
  if (ref < 950 || ref > 1250) return false; // nothing was measured yet or a wrong value
  EEPROM.put(EEPROM_VCC_REF, ref);
  EEPROM.put(EEPROM_VCC_REF + 2, (word)~ref);
  vccRef = ref;
  vccMin = 0;
  return true;
}

// The time and the lowest voltage of a failure stay in the log and in diagnostics, also after a restart (not after a longer power off)
void supplyDropped(word raw) {
  if (!raw) return;
  unsigned int mv = vccRaw(raw);
  if (vccMin == 0 || mv < vccMin) vccMin = mv;
  char text[40];
  strcpy_P(text, PSTR("5 V supply dropped to 0.00 V"));
  text[22] += mv / 1000;
  text[24] += mv / 100 % 10;
  text[25] += mv / 10 % 10;
  debug.log(LOG_EVENT, IPAddress(0, 0, 0, 0), text, strlen(text));
}

void measureVcc() {
  static unsigned long next = 0;
  static word usual = 0;    // the usual supply, follows a higher voltage slowly, so one wrong measurement means nothing
  static byte dropping = 0; // measurements left until the failure is over, 3 s
  static word quiet = 0;    // measurements left until another failure is written to the log, 1 minute
  static byte rounds = 55;
  if ((long)(millis() - next) < 0) return;
  next = millis() + 50;
  noInterrupts();
  word now = vccNow, worst = vccWorst;
  vccWorst = 0;
  interrupts();
  if (!now) return;
  vccMean = vccMean ? vccMean - vccMean / 16 + now : now * 16;
  vcc = vccRaw(now);
  unsigned int low = worst ? vccRaw(worst) : vcc;
  if (vccMin == 0 || low < vccMin) vccMin = low;
  if (low < vccLimit) {
    if (!vccBad) debug.event(F("5 V supply is too low, nothing is stored"));
    vccBad = 60;
  } else if (vccBad) vccBad--;
  if (!usual) usual = now;
  else if (now < usual) usual--;
  word limit = min(usual + usual / 16, (word)vccRaw(vccLimit));
  if (worst > vccDrop) dropping = 60;
  else if (dropping && --dropping == 0) {
    if (!quiet) { supplyDropped(debug.lowestSupply()); quiet = 1200; }
    debug.lowSupply(0);
  }
  if (quiet) quiet--;
  noInterrupts();
  vccDrop = limit;
  interrupts();
  if (++rounds >= 60) { // every 3 s
    rounds = 0;
    vccWatch = false;
    while (bit_is_set(ADCSRA, ADSC)) ; // 0.1 ms at most
    measureDip();
    measureBuses();
    watchVcc();
  }
}

// Pins 64 and 63 of the 1-Wire buses are also analog inputs. Called only when the converter is idle, takes 0.2 ms
void measureBuses() {
  for (byte i = 0; i < 2; i++) {
    byte pin = 64 - i;
    if (*portModeRegister(digitalPinToPort(pin)) & digitalPinToBitMask(pin)) continue; // powers sensors during a conversion
    busLevel[i] = analogRead(pin);
  }
}

// ---------------------------------------------------------------- is the firmware in flash undamaged?
// tests/sim/run.py writes the CRC32 of the whole firmware into the last 4 bytes (they count as 0xFF). A firmware built by
// Arduino IDE has none, then nothing is checked. A small part is read in every pass, the whole check runs after the start and then once a day.
const char flashCheck[] PROGMEM __attribute__((used)) = "RAILDUINO-CRC:\xFF\xFF\xFF\xFF";
#define flashCheckAt 14
#define flashCheckStep 32        // bytes, about 0.2 ms
#define flashCheckCycle 86400000UL // ms, 24 hours
extern const char __data_load_end; // end of the firmware in flash
byte flashState = 0;             // 0 = the first check is running, 1 = good, 2 = damaged, 3 = CRC is not known
uint32_t flashWant = 0;

uint32_t crcNibbles(uint32_t c, byte b) {
  static const uint32_t table[16] PROGMEM = {0x00000000,0x1DB71064,0x3B6E20C8,0x26D930AC,0x76DC4190,0x6B6B51F4,0x4DB26158,0x5005713C,
    0xEDB88320,0xF00F9344,0xD6D6A3E8,0xCB61B38C,0x9B64C2B0,0x86D3D2D4,0xA00AE278,0xBDBDF21C};
  c ^= b;
  c = (c >> 4) ^ pgm_read_dword(&table[c & 15]);
  return (c >> 4) ^ pgm_read_dword(&table[c & 15]);
}

void checkFlash() {
  static uint32_t at = 0, crc = 0xFFFFFFFFUL;
  static unsigned long finished;
  static bool again = false;     // one bad result is checked once more
  if (flashState == 3 || (at == 0 && flashState && !again && millis() - finished < flashCheckCycle)) return;
  uint32_t place = pgm_get_far_address(flashCheck) + flashCheckAt, end = pgm_get_far_address(__data_load_end);
  if (at == 0) {
    flashWant = pgm_read_dword_far(place);
    if (flashWant == 0xFFFFFFFFUL) { flashState = 3; return; }
    crc = 0xFFFFFFFFUL;
  }
  for (byte i = 0; i < flashCheckStep && at < end; i++, at++) crc = crcNibbles(crc, at - place < 4 ? 0xFF : pgm_read_byte_far(at));
  if (at < end) return;
  at = 0;
  finished = millis();
  if (~crc == flashWant) { flashState = 1; again = false; }
  else if (!again) again = true;
  else {
    if (flashState != 2) debug.event(F("firmware in memory is damaged"));
    flashState = 2;
    again = false;
  }
}

// All switches as they are now, 1 = ON
byte readDip() {
  byte dip = 0;
  for (byte i = 0; i < numOfDipSwitchPins; i++) if (!digitalRead(dipSwitchPins[i])) dip |= 1 << i;
  return dip;
}

void (* resetFunc) (void) = 0; 

// Maintain Ethernet connection - DHCP lease renewal and retries (each attempt blocks up to dhcpTimeout).
// The default 60 s DHCP timeout used to freeze the whole board (LEDs, commands) while the DHCP server was down.
void IPrenew()
{
  static unsigned long nextMaintain = 0;
  if ((long)(millis() - nextMaintain) < 0) return;
  // The renewal needs a socket. W5100 has only 4, so the web finishes its request first and the socket for sending is lent.
  static byte postponed = 0;
  if ((pingRunning || panel.busy()) && postponed < 20) {
    postponed++;
    nextMaintain = millis() + 200;
    return;
  }
  postponed = 0;
  nextMaintain = millis() + 1000;
  wdt_reset();
  pingCancel();
  bool lendSocket = W5100.getChip() == 51 && findFreeSocket() == MAX_SOCK_NUM;
  if (lendSocket) udpSend.stop();
  byte rtnVal = Ethernet.maintain();
  if (lendSocket) udpSend.begin(sendPort);
  switch(rtnVal) {
       case 1: dbgln(F("DHCP renew fail"));
               nextMaintain = millis() + dhcpRetryDelay;
               debug.event(F("DHCP renew failed"));
               break;
       case 2: dbgln(F("DHCP renew ok"));
               dhcpSuccess = true;
               saveEthConfig();
               break;
       case 3: dbgln(F("DHCP rebind fail"));
               nextMaintain = millis() + dhcpRetryDelay;
               debug.event(F("DHCP rebind failed"));
               break;
       case 4: dbgln(F("DHCP rebind ok"));
               dhcpSuccess = true;
               saveEthConfig();
               break;
  }
}

// Store current IP configuration for restoring after Ethernet module re-init
void saveEthConfig()
{
  ethIP = Ethernet.localIP();
  ethSubnet = Ethernet.subnetMask();
  ethGateway = Ethernet.gatewayIP();
  ethDns = Ethernet.dnsServerIP();
}

// Re-initialize Ethernet module and restore last known IP configuration (LED and output states are kept).
// FW 2.1 pulses the module reset pin (D4) - the LED board wiring of that pin is not confirmed,
// so a software reset of the W5100 is used instead (MR register, socket buffers stay at the default 2 kB).
void resetEthernetModule()
{
  pingRunning = false;
  udpRecv.stop();
  udpSend.stop();
  if (W5100.getChip() == 51) {
    SPI.beginTransaction(SPI_ETHERNET_SETTINGS);
    W5100.writeMR(0x80);
    for (byte i = 0; i < 20 && W5100.readMR() != 0; i++) delay(1);
    SPI.endTransaction();
  }
  Ethernet.begin(mac, ethIP, ethDns, ethGateway, ethSubnet);
  limitTcpTimeouts();
  udpRecv.begin(listenPort);
  udpSend.begin(sendPort);
  server.begin();
  panel.reset();
  debug.event(F("Ethernet module re-initialized"));
  dbgln(F("Ethernet module re-initialized"));
}

// Copy data to (tx) or from (rx) socket buffer of W5x00 chip, handles circular buffer wrap
void w5xBufferCopy(uint8_t s, uint16_t ptr, uint8_t *buf, uint16_t len, bool tx)
{
  uint16_t offset = ptr & W5100.SMASK;
  uint16_t base = tx ? W5100.SBASE(s) : W5100.RBASE(s);
  uint16_t first = (W5100.hasOffsetAddressMapping() || offset + len <= W5100.SSIZE) ? len : W5100.SSIZE - offset;
  if (tx) W5100.write(base + offset, buf, first); else W5100.read(base + offset, buf, first);
  if (first < len) {
    if (tx) W5100.write(base, buf + first, len - first); else W5100.read(base, buf + first, len - first);
  }
}

// Find a free (closed) socket of W5x00 chip, returns MAX_SOCK_NUM if all are in use
uint8_t findFreeSocket()
{
  uint8_t maxSock = (W5100.getChip() == 51) ? 4 : MAX_SOCK_NUM;
  uint8_t s;
  SPI.beginTransaction(SPI_ETHERNET_SETTINGS);
  for (s = 0; s < maxSock; s++) {
    if (W5100.readSnSR(s) == SnSR::CLOSED) break;
  }
  SPI.endTransaction();
  return s < maxSock ? s : MAX_SOCK_NUM;
}

// ---------------------------------------------------------------- ping of the gateway
// The ping never waits: it is sent in one pass of the main loop and the answer is picked up in one of the next ones.
// It borrows the socket used for sending of UDP. A message sent in the meantime cancels the ping.
// UDP receiver is never closed, so no command is lost.
byte pingSocket;
uint16_t pingSeq = 0;
unsigned long pingSent;
word pingTook = 0;               // ms, the last answer
// Counters for diagnostics (page Debug)
word pingOk = 0, pingNoArp = 0, pingNoReply = 0, pingWrong = 0, pingPointers = 0, pingCancelled = 0, pingNoSocket = 0;

// Socket used by udpSend, MAX_SOCK_NUM = it has none
uint8_t findSendSocket()
{
  uint8_t maxSock = (W5100.getChip() == 51) ? 4 : MAX_SOCK_NUM;
  uint8_t s;
  SPI.beginTransaction(SPI_ETHERNET_SETTINGS);
  for (s = 0; s < maxSock; s++) {
    if (W5100.readSnSR(s) == SnSR::UDP && W5100.readSnPORT(s) == sendPort) break;
  }
  SPI.endTransaction();
  return s < maxSock ? s : MAX_SOCK_NUM;
}

void pingStart()
{
  if (pingRunning) return;
  uint8_t s = findSendSocket();
  if (s == MAX_SOCK_NUM) { // the sender has lost its socket, try to get it back
    pingNoSocket++;
    udpSend.stop();
    udpSend.begin(sendPort);
    return;
  }
  udpSend.stop();

  SPI.beginTransaction(SPI_ETHERNET_SETTINGS);
  W5100.writeSnMR(s, SnMR::IPRAW);
  W5100.writeSnPROTO(s, IPPROTO::ICMP);
  W5100.writeSnIR(s, 0xFF);
  W5100.execCmdSn(s, Sock_OPEN);

  // ICMP echo request: type 8, code 0, checksum, identifier "RD", sequence, payload
  pingSeq++;
  uint8_t packet[12] = {8, 0, 0, 0, 'R', 'D', (uint8_t)(pingSeq >> 8), (uint8_t)pingSeq, 'p', 'i', 'n', 'g'};
  uint32_t sum = 0;
  for (byte i = 0; i < sizeof(packet); i += 2) sum += ((uint16_t)packet[i] << 8) | packet[i + 1];
  while (sum >> 16) sum = (sum & 0xFFFF) + (sum >> 16);
  sum = ~sum;
  packet[2] = sum >> 8;
  packet[3] = sum & 0xFF;

  uint8_t gw[4] = {ethGateway[0], ethGateway[1], ethGateway[2], ethGateway[3]};
  W5100.writeSnDIPR(s, gw);
  // Data of the previous connection may be left in the socket, they would be sent instead of the ping
  uint16_t txPtr = W5100.readSnTX_WR(s);
  uint16_t txSent = W5100.readSnTX_RD(s);
  if (txPtr != txSent || W5100.readSnTX_FSR(s) != W5100.SSIZE) {
    pingPointers++;
    txPtr = txSent;
  }
  w5xBufferCopy(s, txPtr, packet, sizeof(packet), true);
  W5100.writeSnTX_WR(s, txPtr + sizeof(packet));
  W5100.execCmdSn(s, Sock_SEND);
  SPI.endTransaction();
  pingSocket = s;
  pingSent = millis();
  pingRunning = true;
}

// Returns the socket to the sender
void pingClose()
{
  pingRunning = false;
  SPI.beginTransaction(SPI_ETHERNET_SETTINGS);
  W5100.execCmdSn(pingSocket, Sock_CLOSE);
  W5100.writeSnIR(pingSocket, 0xFF);
  SPI.endTransaction();
  udpSend.begin(sendPort);
}

void pingCancel()
{
  if (!pingRunning) return;
  pingCancelled++;
  pingClose();
}

void pingLoop()
{
  if (!pingRunning) return;
  bool replied = false, arp = false;
  SPI.beginTransaction(SPI_ETHERNET_SETTINGS);
  if (W5100.readSnRX_RSR(pingSocket) >= 6) {
    // Received packet: 4 bytes source IP + 2 bytes length + ICMP message
    uint16_t rxPtr = W5100.readSnRX_RD(pingSocket);
    uint8_t reply[14];
    w5xBufferCopy(pingSocket, rxPtr, reply, sizeof(reply), false);
    uint16_t len = ((uint16_t)reply[4] << 8) | reply[5];
    replied = len >= 8 && reply[6] == 0 && reply[10] == 'R' && reply[11] == 'D' && reply[12] == (uint8_t)(pingSeq >> 8) && reply[13] == (uint8_t)pingSeq;
    if (!replied) pingWrong++;
    W5100.writeSnRX_RD(pingSocket, rxPtr + 6 + len);
    W5100.execCmdSn(pingSocket, Sock_RECV);
  } else {
    arp = W5100.readSnIR(pingSocket) & SnIR::TIMEOUT; // the gateway did not answer ARP
  }
  SPI.endTransaction();
  unsigned long took = millis() - pingSent;
  if (replied) {
    pingOk++;
    pingTook = took;
    pingClose();
    pingEnd(true);
  } else if (arp || took > pingTimeout) {
    if (arp) pingNoArp++; else pingNoReply++;
    pingClose();
    pingEnd(false);
  }
}

byte pingFailCount = 0;
byte failLimit = pingFailLimit;  // it grows, so a long outage of the router does not mean a reset every 30 s

// Check the Ethernet module, the result of the ping comes to pingEnd()
void checkEthernet()
{
  if (!dhcpSuccess) return; // no IP yet, DHCP retries are handled by IPrenew()
  if (Ethernet.localIP()[0] == 0) { // module lost its configuration (spontaneous reset)
    dbgln(F("Ethernet module lost configuration, re-initializing."));
    resetEthernetModule();
    pingFailCount = 0;
    return;
  }
  saveEthConfig();
  pingStart();
}

void pingEnd(bool answered)
{
  if (answered) {
    pingFailCount = 0;
    failLimit = pingFailLimit;
    gatewayDown = false;
    return;
  }
  pingFailCount++;
  debug.event(F("gateway does not answer ping"));
  if (pingFailCount < failLimit) return;
  // Somebody communicates with the module = the module is all right, only the router is down
  if ((commandReceived && millis() - lastCommandTime < commandAliveTime) || (lastWebTime && millis() - lastWebTime < 60000)
      || udpDataWaiting(listenPort)) {
    pingFailCount = failLimit - 1;
    gatewayDown = true;
    return;
  }
  dbgln(F("Gateway unreachable, re-initializing Ethernet module."));
  resetEthernetModule();
  pingFailCount = 0;
  if (failLimit < 30) failLimit *= 2;
}

void printIPAddress()
{
  for (byte thisByte = 0; thisByte < 4; thisByte++) {
    dbg(Ethernet.localIP()[thisByte]);
    dbg(".");
  }
}

// The message is written directly to outputPacketBuffer. Joining of Strings needed over 400 B of RAM for one message,
// together with a long request of the web only 44 B were left.
struct Message : public Print {
  byte len;
  using Print::write;
  size_t write(uint8_t c) {
    if (len < outputPacketBufferSize - 1) { outputPacketBuffer[len++] = c; outputPacketBuffer[len] = 0; }
    return 1;
  }
} message;

void beginMsg(const __FlashStringHelper* text) {
  message.len = 0;
  message.print(F("rail"));
  message.print(boardAddress);
  message.print(' ');
  message.print(text);
}

void sensorMsg(byte bus, byte addr[], float temp) {
  beginMsg(F("1w"));
  message.print(bus + 1);
  message.print(' ');
  printAddress(message, addr);
  message.print(' ');
  message.print(temp, 2);
}

// Modbus registers and the message with values of the DS2438 which has just been read
void send2438(byte bus, byte n) {
  float temp = ds2438[bus].getTemperature(), vad = ds2438[bus].getVoltage(DS2438_CHA), vsens = ds2438[bus].getVoltage(DS2438_CHB);
  byte i = (bus * maxSensors + n) * 3;
  Mb.MbData[oneWireTempByte + i] = temp * 100;
  Mb.MbData[oneWireVadByte + i] = vad * 100;
  Mb.MbData[oneWireVsensByte + i] = vsens * 100;
  sensorMsg(bus, sensors2438[bus][n], temp);
  message.print(' '); message.print(vad, 2);
  message.print(' '); message.print(vsens, 3);
  sendMsg();
}

void heartBeat() {
    if (!heartBeatTimer.isOver()) { 
      return;
    }  
    
    heartBeatTimer.sleep(heartBeatCycle);
    if (ticTac) {
      beginMsg(F("hb 1"));
      sendMsg();
      ticTac = 0;
    } else {
      beginMsg(F("hb 0"));
      sendMsg();
      ticTac = 1;
    }   
}

// Flashes of the first light, also shown on the web page:
// 1 = all right, 2 = no address from the router, 3 = the router does not answer, 0 = commands paused (slow blinking),
// 4 = no command from the Miniserver since the start, 5 = a fault to be seen on the web page (sensor, 1-Wire bus, 24 V).
// 6 = a new firmware is being sent or installed: only the second light blinks, the first one is off. No other state looks like this.
// It is lit while the module starts, see setup(). Similar to the relay module and to the Loxone Miniserver.
enum { F_SENSOR = 1, F_BUS = 2, F_SUPPLY = 4, F_LOW = 8, F_FIRMWARE = 16, F_RESTART = 32, F_PAUSED = 64 }; // also in the status message
byte badSensors;                 // counted by moduleFault()
byte moduleFault() {
  byte f = (supply == 0 ? F_SUPPLY : 0) | (vccBad ? F_LOW : 0) | (flashState == 2 ? F_FIRMWARE : 0);
  badSensors = 0;
  for (byte b = 0; b < 2; b++) {
    if (busLevel[b] < busLowLevel) f |= F_BUS;
    for (byte i = 0; i < DS2438count[b]; i++) if (values2438[b][i].errors > 1) badSensors++; // one bad reading is not a fault yet
    for (byte i = 0; i < DS18B20count[b]; i++) if (values18B20[b][i].errors > 1) badSensors++;
  }
  return badSensors ? f | F_SENSOR : f;
}

// railN st <faults> <faulty sensors> <5 V in mV> <seconds since start> <restarts>, for the master: a fault inside the module is otherwise
// seen only on the web page and by the light. A restart is known by the count of restarts, the seconds begin again after 49.7 days. Once a minute, after the start and after a change, but not more often than the gap.
#define statusCycle 60000        // ms
#define statusGap 5000
#define restartShown 600000UL    // ms, an unexpected restart is reported this long after the start
void statusMsg() {
  static unsigned long sent = 0;
  static byte lastFaults = 255, lastBad = 0;
  unsigned long now = millis();
  if (lastFaults != 255 && now - sent < statusGap) return;
  byte f = moduleFault();
  if (debug.paused()) f |= F_PAUSED;
  static bool over = false;      // millis() starts again from 0 after 49.7 days, that is not a restart
  if (now >= restartShown) over = true;
  if (!over && debug.unexpected()) f |= F_RESTART;
  if (f == lastFaults && badSensors == lastBad && now - sent < statusCycle) return;
  sent = now;
  lastFaults = f;
  lastBad = badSensors;
  beginMsg(F("st "));
  message.print(f); message.print(' ');
  message.print(badSensors); message.print(' ');
  message.print(vcc); message.print(' ');
  message.print(now / 1000); message.print(' ');
  message.print(debug.restartCount());
  sendMsg();
}

void heardMaster() {
  heard = true;
  heardTime = millis();
}

unsigned long updateSeen = 0;    // last request of a running update, 0 = none
#define updateSilence 20000      // ms, then the page has been closed, an unfinished update does not hold the lights
bool updateLight() { return updateSeen && update.running() && millis() - updateSeen < updateSilence; }

byte lightState() {
  if (updateLight()) return 6;
  if (debug.paused()) return 0;
  if (ethOn && !dhcpSuccess) return 2;
  if (ethOn && pingFailCount > 0) return 3;
  if (moduleFault()) return 5;
  return ethOn && !heard ? 4 : 1;
}

unsigned long trafficStart = 0;
bool trafficOn = false;
void trafficLight() {
  if (finding || updateLight()) return;
  digitalWrite(ledPins[1], HIGH);
  trafficStart = millis();
  trafficOn = true;
}

void statusLed() {
    if (updateLight()) {
      finding = false;
      // the same as the copier does while it rewrites the firmware, see copier13.c
      digitalWrite(ledPins[0], LOW);
      digitalWrite(ledPins[1], millis() % 500 < 250);
      trafficOn = true; // the end of the signal turns the second light off
      trafficStart = millis() - trafficFlash;
      return;
    }
    if (finding) { // both lights alternate, so the module can be found in the cabinet
      unsigned long t = millis() - findStart;
      if (t >= findTime) finding = false;
      bool first = finding && (t / findBlink) % 2 == 0;
      digitalWrite(ledPins[0], first);
      digitalWrite(ledPins[1], finding && !first);
      return;
    }
    if (trafficOn && millis() - trafficStart >= trafficFlash) {
      trafficOn = false;
      digitalWrite(ledPins[1], LOW);
    }
    byte flashes = lightState();
    unsigned long t = millis();
    if (flashes == 0) digitalWrite(ledPins[0], t % 2000 < 1000);
    else {
      if (flashes == 1) t %= 1000; else t %= flashes > 3 ? lightLong : lightCycle;
      digitalWrite(ledPins[0], t / lightStep < flashes && t % lightStep < lightFlash);
    }
}

void printAddress(Print& out, byte addr[]) {
    // Lower case without leading zeros, the Miniserver recognises the sensors by this text. print(x, HEX) writes capitals.
    char h[3];
    for (byte i = 0; i < 8; i++) out.print(utoa(addr[i], h, 16));
}

// Chips with a temperature in the same registers: DS18B20, DS1822, DS1825, DS28EA00. DS18S20 has half degrees only
bool isThermometer(byte family) { return family == 0x28 || family == 0x22 || family == 0x3B || family == 0x42 || family == 0x10; }

// Adds a found chip to the end of its list, returns true for a new sensor
bool addChip(byte bus, byte* addr) {
  byte (*list)[8] = others[bus];
  byte* count = &othersCount[bus];
  if (addr[0] == 0x26) { list = sensors2438[bus]; count = &DS2438count[bus]; }
  else if (isThermometer(addr[0])) { list = sensors18B20[bus]; count = &DS18B20count[bus]; }
  for (byte n = 0; n < *count; n++) if (memcmp(list[n], addr, 8) == 0) return false;
  if (list == others[bus]) {
    if (*count >= maxOthers) return false;
    debug.event(bus ? F("unknown 1-Wire chip on bus 2") : F("unknown 1-Wire chip on bus 1"));
  } else if (DS2438count[bus] + DS18B20count[bus] >= maxSensors) {
    moreFound = true;
    return false;
  }
  memcpy(list[*count], addr, 8);
  if (list == sensors18B20[bus] && addr[0] != 0x10) dssetresolution(ds[bus], addr, resolution);
  (*count)++;
  return list != others[bus];
}

void lookUpSensors(){
  for (byte i = 0; i < 2; i++) {
    checkBus(i);
    moreFound = false;
    ds[i].reset_search();
    // the limit is only for a bus with errors, which could give new addresses for ever
    for (byte j = 0; j < 2 * maxSensors && !moreFound && ds[i].search(oneWireAddr); j++) {
      if (OneWire::crc8(oneWireAddr, 7) == oneWireAddr[7]) addChip(i, oneWireAddr);
    }
    moreSensors[i] = moreFound;
    if (moreSensors[i]) debug.event(F("more than 10 1-Wire sensors, the rest is ignored"));
    dbgln("1-wire bus " + String(i+1) + " DS2438 sensors found: " + String(DS2438count[i]) + ", DS18B20 sensors found: " + String(DS18B20count[i]));
  }
}

// Does anybody answer on the bus?
void checkBus(byte bus) { busAnswers[bus] = ds[bus].reset(); }

// Search for new sensors while running. Before, a sensor missing at the start (for example after a power failure)
// stayed unknown until the next restart, even though it was working again.
// One call finds one sensor (about 15 ms), so commands do not wait. New sensors go only to the end of the list: the order
// decides about Modbus registers and must not change. Lost sensors stay in the list, they are asked in every cycle.
// Returns true when both buses are done.
bool searchNewSensors() {
  static byte bus = 0;
  static bool first = true;
  static unsigned long last = 0;
  if (millis() - last < oneWireSearchStep) return false;
  last = millis();
  if (first) { checkBus(bus); ds[bus].reset_search(); first = false; moreFound = false; }
  if (ds[bus].search(oneWireAddr)) {
    if (OneWire::crc8(oneWireAddr, 7) != oneWireAddr[7]) return false;
    if (addChip(bus, oneWireAddr)) debug.event(bus ? F("new 1-Wire sensor on bus 2") : F("new 1-Wire sensor on bus 1"));
    return false;
  }
  if (moreFound && !moreSensors[bus]) debug.event(F("more than 10 1-Wire sensors, the rest is ignored"));
  moreSensors[bus] = moreFound;
  first = true;
  bus = !bus;
  return bus == 0;
}

void dssetresolution(OneWire ow, byte addr[8], byte resolution) {
  byte resbyte = 0x1F;
  if (resolution == 12){ resbyte = 0x7F; }
  else if (resolution == 11) { resbyte = 0x5F; }
  else if (resolution == 10) { resbyte = 0x3F; }

  ow.reset();
  ow.select(addr);
  ow.write(0x4E);         
  ow.write(0);            
  ow.write(0);            
  ow.write(resbyte);      
  ow.write(0x48);         
}

void dsconvertcommand(OneWire ow, byte addr[8]){
  ow.reset();
  ow.select(addr);
  ow.write(0x44,1);       
}

float dsreadtemp(OneWire ow, byte addr[8], byte* result) {
  byte data[9];
  byte all = 0xFF;
  *result = READ_SILENT;
  if (!ow.reset()) return NAN; // nobody is on the bus
  ow.select(addr);
  ow.write(0xBE);
  for (byte i = 0; i < 9; i++) {
    data[i] = ow.read();
    all &= data[i];
  }
  if (all == 0xFF) return NAN; // this sensor does not answer
  *result = READ_BAD;
  if (OneWire::crc8(data, 8) != data[8] || data[4] == 0) return NAN; // read error (noise, sensor disconnected)
  *result = READ_OK;
  int16_t TReading = (data[1] << 8) | data[0];
  return addr[0] == 0x10 ? 0.5 * TReading : 0.0625 * TReading;
}

// Store a value for the webserver, the last valid one is kept after a failed read
void storeValue(SensorValue& s, byte result, float temp) {
  if (s.reads == 65535) { s.reads /= 2; s.bad /= 2; s.silent /= 2; } // the ratio stays
  s.reads++;
  if (result == READ_BAD) s.bad++;
  if (result == READ_SILENT) s.silent++;
  if (result) { if (s.errors < 255) s.errors++; return; }
  if (temp == 85 && s.hot < 255) s.hot++;
  s.temp = temp;
  s.errors = 0;
  s.valid = true;
  s.at = millis() / 1000;
}

void store2438(byte bus, byte n) {
  DS2438& d = ds2438[bus];
  HumidityValue& v = values2438[bus][n];
  bool bad = d.isError();
  storeValue(v, bad ? d.isSilent() ? READ_SILENT : READ_BAD : READ_OK, d.getTemperature());
  if (bad) return;
  v.vad = d.getVoltage(DS2438_CHA);
  v.vsens = d.getVoltage(DS2438_CHB);
}

void processOnewire() {
  
   static byte oneWireState = 0;
   static byte oneWireCnt = 0;
   static bool searched = false; // the first search follows the first measurement, the supply may come up later than the module
     
   if (oneWireScan) { // request from the web: search first, then measure at once
     oneWireScan = false;
     searched = false;
     oneWireState = 7;
     oneWireTimer.sleep(0);
     for (byte b = 0; b < 2; b++) for (byte n = 0; n < maxSensors; n++) {
       SensorValue* v[2] = {&values2438[b][n], &values18B20[b][n]};
       for (byte k = 0; k < 2; k++) v[k]->reads = v[k]->bad = v[k]->silent = v[k]->hot = 0;
     }
   }

   switch(oneWireState)
   {
   case 0:
     if (!oneWireTimer.isOver()) {
        return;
     }
     oneWireTimer.sleep(oneWireCycle);   
     oneWireSubTimer.sleep(oneWireSubCycle);   
     checkBus(0);
     checkBus(1);
     
     oneWireCnt = 0;
     oneWireState++;
     break;
   case 1:
     if (!oneWireSubTimer.isOver()) {
       return;
     }
       if ((oneWireCnt < DS2438count[0])){          
          ds2438[0].begin();
          ds2438[0].update(sensors2438[0][oneWireCnt]);
           store2438(0, oneWireCnt);
          if (!ds2438[0].isError()) {
             send2438(0, oneWireCnt);
          }
        oneWireCnt++;
        } else {
        oneWireCnt = 0;
        oneWireState++;
        }
     break;
   case 2:
     if (!oneWireSubTimer.isOver()) {
       return;
     }
       if ((oneWireCnt < DS2438count[1])){          
          ds2438[1].begin();
          ds2438[1].update(sensors2438[1][oneWireCnt]);
          store2438(1, oneWireCnt);
          if (!ds2438[1].isError()) {
             send2438(1, oneWireCnt);
          }
        oneWireCnt++;
        } else {
        oneWireCnt = 0;
        oneWireState++;
        }
     break;
   case 3:
     if (!oneWireSubTimer.isOver()) {
        return;
     }
      if ((oneWireCnt < DS18B20count[0])){  
        dsconvertcommand(ds[0],sensors18B20[0][oneWireCnt]);            
        oneWireCnt++;
      } else {
       oneWireCnt = 0;
       oneWireState++;
      }
     break;
   case 4:
     if (!oneWireSubTimer.isOver()) {
        return;
     }
      if ((oneWireCnt < DS18B20count[0])){
           // read once - the value sent over UDP and the one in Modbus must be the same reading
           byte result;
           float temp = dsreadtemp(ds[0],sensors18B20[0][oneWireCnt], &result);
           storeValue(values18B20[0][oneWireCnt], result, temp);
           if (!isnan(temp)) {
             Mb.MbData[oneWireDS18B20Byte + oneWireCnt] = temp*100;
             sensorMsg(0, sensors18B20[0][oneWireCnt], temp);
             sendMsg();
           }
           oneWireCnt++;
      } else {
        // continue with DS18B20 on bus 2 (states 5 and 6), they were never read before
        oneWireCnt = 0;
        oneWireState++;
      }
     break;
   case 5:
     if (!oneWireSubTimer.isOver()) {
        return;
     }
      if ((oneWireCnt < DS18B20count[1])){  
        dsconvertcommand(ds[1],sensors18B20[1][oneWireCnt]);            
        oneWireCnt++;
      } else {
       oneWireCnt = 0;
       oneWireState++;
      }
     break;
   case 6:
     if (!oneWireSubTimer.isOver()) {
        return;
     }
      if ((oneWireCnt < DS18B20count[1])){
           byte result;
           float temp = dsreadtemp(ds[1],sensors18B20[1][oneWireCnt], &result);
           storeValue(values18B20[1][oneWireCnt], result, temp);
           if (!isnan(temp)) {
             Mb.MbData[oneWireDS18B20Byte + maxSensors + oneWireCnt] = temp*100;
             sensorMsg(1, sensors18B20[1][oneWireCnt], temp);
             sendMsg();
           }
         oneWireCnt++;
      } else {
        oneWireState++;
      }
    break;
   case 7: {
     static unsigned long lastSearch = 0;
     if (!searched || millis() - lastSearch >= oneWireSearchCycle) {
       if (!searchNewSensors()) return;
       searched = true;
       lastSearch = millis();
     }
     oneWireState = 0;
     break;
   }
  }
}

void sendMsg() {
    debug.log(LOG_SENT, sendIpAddress, outputPacketBuffer, message.len);
   
    trafficLight();
    
    if (ethOn) {
      pingCancel(); // it uses the socket
      udpSend.beginPacket(sendIpAddress, remPort);
      udpSend.write(outputPacketBuffer, message.len);
      udpSend.endPacket();
    }

    if (!rtuOn) {
    digitalWrite(serial3TxControl, HIGH);     
    Serial3.write(outputPacketBuffer, message.len);
    Serial3.write('\n');
    Serial3.flush(); // wait until the last byte is sent, then release the bus
    digitalWrite(serial3TxControl, LOW);
    }
}

void setLedsShow() {
    // 100 frames per second are enough for smooth breathing. Without the limit the LEDs took almost all the time of the processor
    // and blocked interrupts, commands and the webserver were slower.
    static unsigned long lastFrame = 0;
    if (millis() - lastFrame < ledFrameTime) return;
    lastFrame = millis();
    const uint32_t now = lastFrame; // one time for all LEDs, so those with the same blk breathe together
    for (int i = 0; i < numOfLEDControllers; i++) {
       const word* led = &Mb.MbData[rgbOutFirstByte + i * 5]; // red, green, blue, dim, blk
       if (testLed == i + 1) {
          if (millis() - testLedStart < testLedTime) {
            sendLed(ledOutPins[i], 255, 255, 255);
            continue;
          }
          testLed = 0;
       }
       uint8_t dim = led[3];
       if (led[4] > 0) {
          // Phase within one cycle only: millis() itself must not be converted to float,
          // on AVR float has a 24-bit mantissa and the breathing gets choppy after days of uptime.
          uint32_t period = 2UL * led[4];
          uint8_t phase = (now % period) * 256UL / period;
          dim = scale8(dim8_video(cubicwave8(phase)), dim);
       }
       sendLed(ledOutPins[i], scale8(led[0], dim), scale8(led[1], dim), scale8(led[2], dim));
    }
}

// Test from the web page: one analog output goes smoothly from one value to the other and back for a limited time.
// The required value in Mb.MbData does not change, the output returns to it. Any command for the output ends the test.
byte sweepAo = 0;                // 1-12, 0 = off
byte sweepFrom, sweepTo, sweepBase;
word sweepTime;                  // s, one way
unsigned long sweepStart, sweepLength;

word anaOutValue(byte i) {
  word value = Mb.MbData[anaOutFirstByte + i];
  if (sweepAo != i + 1) return value;
  unsigned long t = millis() - sweepStart;
  if (t >= sweepLength || value != sweepBase) { sweepAo = 0; return value; }
  long way = sweepTime * 1000L;
  long pos = t % (2 * way);
  if (pos > way) pos = 2 * way - pos;
  return sweepFrom + ((int)sweepTo - sweepFrom) * pos / way;
}

void setAnaOut() {
    // Only changed outputs, writing all of them in every pass took more time than a command. One more is refreshed every time.
    static word last[numOfAnaOuts];
    static byte refresh = 0;
    if (++refresh >= numOfAnaOuts) refresh = 0;
    for (byte i = 0; i < numOfAnaOuts; i++) {
       word value = min(anaOutValue(i), (word)255); // Modbus can write more
       if (value == last[i] && i != refresh) continue;
       last[i] = value;
       analogWrite(anaOutPins[i], value);
    }
   
}

// ---------------------------------------------------------------- webserver
// Value of a URL parameter, returns false if it is not in the request
bool urlParam(const String& request, const __FlashStringHelper* name, String& value) {
  String key = String(name) + "=";
  int from = request.indexOf("?" + key);
  if (from == -1) from = request.indexOf("&" + key);
  if (from == -1) return false;
  from += key.length() + 1;
  int to = from;
  while (to < (int)request.length() && request[to] != '&' && request[to] != ' ') to++;
  value = request.substring(from, to);
  return true;
}

// Number within limits, returns -1 if it is missing or wrong
long urlNumber(const String& request, const __FlashStringHelper* name, long minVal, long maxVal) {
  String value;
  if (!urlParam(request, name, value) || value.length() == 0 || value.length() > 5) return -1;
  for (byte i = 0; i < value.length(); i++) if (!isDigit(value[i])) return -1;
  long n = value.toInt();
  return (n >= minVal && n <= maxVal) ? n : -1;
}

// Text of max. 40 bytes without characters with a meaning in HTML or JSON, a UTF-8 character is never cut in half.
// One byte takes 3.3 ms to write, so saveNextByte() stores one in every pass of the main loop.
char savedText[41];
byte savePos = 41;               // 41 = nothing to store
int saveAddr;
word eraseNames = 0;             // names left to delete + 1
byte cyclePos = sizeof(oneWireCycle); // next byte of the interval of sensors to store, the size = nothing to store

void saveCycleByte() {
  EEPROM.update(EEPROM_1WIRECYCLE + cyclePos, ((byte*)&oneWireCycle)[cyclePos]);
  cyclePos++;
}
// Before a restart: a half of the new interval and a half of the old one would be a third value
void finishCycle() { while (cyclePos < sizeof(oneWireCycle)) saveCycleByte(); }

void saveText(int addr, const String& encoded) {
  while (savePos < 41) saveNextByte(); // the previous one is still being stored, it happens only by a very quick typing
  byte len = 0;
  for (unsigned int i = 0; i < encoded.length() && len < 40; i++) {
    char c = encoded[i];
    if (c == '+') c = ' ';
    if (c == '%') {
      if (i + 2 >= encoded.length()) break;
      char h[3] = {encoded[i + 1], encoded[i + 2], 0};
      c = readNumber(h, 16);
      i += 2;
    }
    if ((byte)c < 32 || c == 127 || strchr("<>&\"'\\", c)) continue;
    savedText[len++] = c;
  }
  if (len == 40) { // the last character may not be complete
    byte start = len;
    while (start > 0 && ((byte)savedText[start - 1] & 0xC0) == 0x80) start--;
    if (start > 0 && (byte)savedText[start - 1] >= 0xC0) {
      byte lead = savedText[start - 1];
      byte need = lead >= 0xF0 ? 4 : (lead >= 0xE0 ? 3 : 2);
      if (len - (start - 1) < need) len = start - 1;
    }
  }
  memset(savedText + len, 0, sizeof(savedText) - len);
  saveAddr = addr;
  savePos = 0;
}

int nameAddr(byte n) { return n < numOfLEDControllers ? EEPROM_LED_NAMES + n * 41 : EEPROM_AO_NAMES + (n - numOfLEDControllers) * 41; }
bool nameStored(byte n) { byte c = EEPROM.read(nameAddr(n)); return c != 0 && c != 0xFF; }

void saveNextByte() {
  if (!eeprom_is_ready() || vccBad) return; // saveText() is not called with a low voltage
  if (cyclePos < sizeof(oneWireCycle)) saveCycleByte();
  else if (savePos < 41) {
    EEPROM.update(saveAddr + savePos, savedText[savePos]);
    savePos++;
  } else if (eraseNames) {
    eraseNames--;
    if (nameStored(eraseNames)) EEPROM.update(nameAddr(eraseNames), 0);
  }
}

void printText(Print& out, int addr) {
  bool waiting = savePos < 41 && addr == saveAddr; // not completely stored yet
  out.print('"');
  for (byte i = 0; i < 40; i++) {
    byte c = waiting ? savedText[i] : EEPROM.read(addr + i);
    if (c == 0 || c == 0xFF) break;
    if (c >= 32 && c != '"' && c != '\\') out.write(c);
  }
  out.print('"');
}

void printSensor(Print& out, byte bus, byte* address, const SensorValue& v, const HumidityValue* h) {
  out.print(F("{\"bus\":")); out.print(bus + 1);
  out.print(F(",\"sn\":\"")); printAddress(out, address);
  out.print(F("\",\"ok\":")); out.print(v.valid ? 1 : 0);
  out.print(F(",\"err\":")); out.print(v.errors);
  if (v.valid && v.errors < 255) { out.print(F(",\"age\":")); out.print((word)((word)(millis() / 1000) - v.at)); }
  out.print(F(",\"n\":")); out.print(v.reads);
  if (v.bad) { out.print(F(",\"bad\":")); out.print(v.bad); }
  if (v.silent) { out.print(F(",\"none\":")); out.print(v.silent); }
  if (v.hot) { out.print(F(",\"hot\":")); out.print(v.hot); }
  out.print(F(",\"temp\":")); out.print(v.temp, 2);
  if (h) {
    out.print(F(",\"vad\":")); out.print(h->vad, 2);
    out.print(F(",\"vsens\":")); out.print(h->vsens, 3);
  }
  out.print('}');
}

void jsonHead(Print& out) {
  out.print(F("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n"));
}

// Sensor number n of all, returns false if there is not such
bool printSensorNo(Print& out, byte n) {
  bool comma = n > 0;
  for (byte b = 0; b < 2; b++) {
    if (n < DS2438count[b]) { if (comma) out.print(','); printSensor(out, b, sensors2438[b][n], values2438[b][n], &values2438[b][n]); return true; }
    n -= DS2438count[b];
    if (n < DS18B20count[b]) { if (comma) out.print(','); printSensor(out, b, sensors18B20[b][n], values18B20[b][n], NULL); return true; }
    n -= DS18B20count[b];
  }
  return false;
}

// /live = values which change, asked regularly. /status = the same with the settings.
bool liveSteps(Panel& out, unsigned int n) {
  if (n < 4) {
    if (n == 0) out.print(F("\"led\":["));
    for (byte i = n * 4; i < n * 4 + 4; i++) {
      out.print(i ? F(",[") : F("["));
      for (byte j = 0; j < 5; j++) {
        if (j) out.print(',');
        out.print(Mb.MbData[rgbOutFirstByte + i * 5 + j]);
      }
      out.print(']');
    }
    return true;
  }
  if (n == 4) {
    out.print(F("],\"ao\":["));
    for (byte i = 0; i < numOfAnaOuts; i++) {
      if (i) out.print(',');
      out.print(anaOutValue(i));
    }
    out.print(F("],\"sweep\":[")); out.print(sweepAo);
    if (sweepAo) {
      out.print(','); out.print(sweepFrom); out.print(','); out.print(sweepTo);
      out.print(','); out.print((sweepLength - (millis() - sweepStart)) / 1000);
    }
    out.print(F("],\"sensors\":["));
    return true;
  }
  if (printSensorNo(out, n - 5)) return true;
  // buses: [0 = in order, 1 = the wire is held low, 2 = nobody answers; voltage of the idle wire in mV; addresses of unknown chips]
  out.print(F("],\"bus\":["));
  for (byte b = 0; b < 2; b++) {
    if (b) out.print(',');
    out.print('['); out.print(busLevel[b] < busLowLevel ? 1 : busAnswers[b] ? 0 : 2);
    out.print(','); out.print(busLevel[b] * 5000UL / 1023);
    for (byte i = 0; i < othersCount[b]; i++) { out.print(F(",\"")); printAddress(out, others[b][i]); out.print('"'); }
    out.print(']');
  }
  out.print(F("],\"up\":")); out.print(millis() / 1000);
  out.print(F(",\"cmdAge\":")); // seconds since the last command, -1 = none since the start
  if (heard) out.print((millis() - heardTime) / 1000); else out.print(-1);
  out.print(F(",\"supply\":")); out.print(supply);
  out.print(F(",\"dipNow\":")); out.print(readDip());
  if (vccBad) out.print(F(",\"lowV\":1"));
  if (security.passwordLost()) out.print(F(",\"passLost\":1"));
  if (flashState == 2) out.print(F(",\"fwBad\":1"));
  out.print(F(",\"light\":")); out.print(lightState());
  out.print(F(",\"find\":")); out.print(finding ? (findTime - (millis() - findStart)) / 1000 + 1 : 0);
  out.print(F(",\"testLed\":")); out.print(testLed);
  out.print(',');
  security.printStatus(out);
  out.print(',');
  debug.printStatus(out);
  out.print('}');
  return false;
}

bool sendLive(Panel& out, unsigned int n) {
  if (n == 0) { jsonHead(out); out.print('{'); }
  return liveSteps(out, n);
}

bool sendStatus(Panel& out, unsigned int n) {
  if (n > 1) return liveSteps(out, n - 2);
  if (n == 0) {
    jsonHead(out);
    out.print(F("{\"addr\":")); out.print(boardAddress);
    out.print(F(",\"ip\":\"")); out.print(Ethernet.localIP());
    out.print(F("\",\"gw\":\"")); out.print(Ethernet.gatewayIP());
    out.print(F("\",\"mac\":\""));
    for (byte i = 0; i < 6; i++) {
      if (mac[i] < 16) out.print('0');
      out.print(mac[i], HEX);
      if (i < 5) out.print(':');
    }
    out.print(F("\",\"ver\":\"")); out.print(F(fwVer));
    out.print(F("\",\"modbus\":")); out.print(EEPROM.read(EEPROM_MODBUSON) == 1 ? 1 : 0);
    out.print(F(",\"dip\":")); out.print(dipAtStart);
    out.print(F(",\"modbusOn\":")); out.print(modbusTcpOn ? 1 : 0);
    return true;
  }
  byte names = 0;
  if (!eraseNames) for (byte i = 0; i < numOfLEDControllers + numOfAnaOuts; i++) if (nameStored(i)) names++;
  out.print(F(",\"cycle\":")); out.print(oneWireCycle);
  out.print(F(",\"more\":[")); out.print(moreSensors[0] ? 1 : 0); out.print(','); out.print(moreSensors[1] ? 1 : 0);
  out.print(F("],\"webUpdate\":")); out.print(FirmwareUpdate::possible() ? 1 : 0);
  out.print(F(",\"lock\":")); out.print(FirmwareUpdate::lockBits());
  out.print(F(",\"oldNames\":")); out.print(names);
  out.print(F(",\"desc\":")); printText(out, EEPROM_DESCRIPTION);
  out.print(',');
  return true;
}

// Names of outputs stored by older firmwares
bool sendNames(Panel& out, unsigned int n) {
  if (n == 0) { jsonHead(out); out.print('['); }
  if (n) out.print(',');
  printText(out, nameAddr(n));
  if (n + 1 < numOfLEDControllers + numOfAnaOuts) return true;
  out.print(']');
  return false;
}

unsigned long logSeq;
bool sendLog(Panel& out, unsigned int n) {
  if (n == 0) logSeq = debug.logHead(out, logSeq);
  else if (debug.logMore(logSeq)) logSeq = debug.logRow(out, logSeq, n > 1);
  if (debug.logMore(logSeq)) return true;
  out.print(F("]}"));
  return false;
}

bool sendHealth(Panel& out, unsigned int n) {
  if (n == 0) { debug.healthHead(out); return true; }
  if (n == 1) { debug.healthStages(out); return true; }
  out.print(F(",\"commands\":")); out.print(commandCount);
  out.print(F(",\"commandsPerSecond\":")); out.print(commandsPerSecond);
  out.print(F(",\"vcc\":")); out.print(vcc);
  out.print(F(",\"vccMin\":")); out.print(vccMin);
  out.print(F(",\"vccRef\":")); out.print(vccRef);
  out.print(F(",\"flash\":[")); out.print(flashState); out.print(F(",\"")); out.print(flashWant, HEX);
  out.print(F("\"],\"dipLevel\":["));
  for (byte i = 0; i < numOfDipSwitchPins; i++) { if (i) out.print(','); out.print(dipLevel[i]); }
  out.print(']');
  out.print(F(",\"web\":{\"ok\":")); out.print(panel.served);
  out.print(F(",\"broken\":")); out.print(panel.dropped);
  out.print(F("},\"ping\":{\"ok\":")); out.print(pingOk);
  out.print(F(",\"ms\":")); out.print(pingTook);
  out.print(F(",\"noArp\":")); out.print(pingNoArp);
  out.print(F(",\"noReply\":")); out.print(pingNoReply);
  out.print(F(",\"wrong\":")); out.print(pingWrong);
  out.print(F(",\"pointers\":")); out.print(pingPointers);
  out.print(F(",\"cancelled\":")); out.print(pingCancelled);
  out.print(F(",\"noSocket\":")); out.print(pingNoSocket);
  out.print(F("}}"));
  return false;
}

// The page translates the code to the language of the user
void textReply(Print& out, const __FlashStringHelper* status, const __FlashStringHelper* code, const __FlashStringHelper* text) {
  out.print(F("HTTP/1.1 ")); out.print(status);
  out.print(F("\r\nX-Code: ")); out.print(code);
  out.print(F("\r\nContent-Type: text/plain\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n"));
  out.println(text);
}

void handleWebCommand(Print& out, const String& request) {
  bool ok = false;
  String text;
  long n, v;
  if ((n = urlNumber(request, F("led"), 1, numOfLEDControllers)) > 0) {
    word* led = &Mb.MbData[rgbOutFirstByte + (n - 1) * 5];
    if (urlParam(request, F("rgb"), text) && text.length() == 6) {
      const char* end;
      unsigned long rgb = readNumber(text.c_str(), 16, &end);
      if (*end == 0) {
        led[0] = rgb >> 16;
        led[1] = (rgb >> 8) & 0xFF;
        led[2] = rgb & 0xFF;
        ok = true;
      }
    }
    if ((v = urlNumber(request, F("dim"), 0, 255)) >= 0) { led[3] = v; ok = true; }
    if ((v = urlNumber(request, F("blk"), 0, 9999)) >= 0) { led[4] = v; ok = true; }
  } else if ((n = urlNumber(request, F("ao"), 1, numOfAnaOuts)) > 0) {
    if ((v = urlNumber(request, F("val"), 0, 255)) >= 0) { Mb.MbData[anaOutFirstByte + n - 1] = v; if (sweepAo == n) sweepAo = 0; ok = true; }
  } else if ((n = urlNumber(request, F("sweep"), 0, numOfAnaOuts)) >= 0) {
    long from = urlNumber(request, F("from"), 0, 255), to = urlNumber(request, F("to"), 0, 255);
    long time = urlNumber(request, F("time"), 1, 600), len = urlNumber(request, F("min"), 1, 10);
    ok = n == 0 || (from >= 0 && to >= 0 && time > 0 && len > 0);
    if (ok) {
      sweepFrom = from; sweepTo = to; sweepTime = time; sweepLength = len * 60000UL;
      if (n) sweepBase = Mb.MbData[anaOutFirstByte + n - 1];
      sweepStart = millis();
      sweepAo = n;
    }
  } else if ((n = urlNumber(request, F("test"), 1, numOfLEDControllers)) > 0) {
    testLed = n;
    testLedStart = millis();
    ok = true;
  } else if ((v = urlNumber(request, F("find"), 0, 1)) >= 0) {
    finding = v;
    findStart = millis();
    if (!v) { digitalWrite(ledPins[0], LOW); digitalWrite(ledPins[1], LOW); }
    ok = true;
  } else if ((v = urlNumber(request, F("deleteNames"), 1, 1)) > 0) {
    eraseNames = numOfLEDControllers + numOfAnaOuts;
    ok = true;
  } else if ((v = urlNumber(request, F("modbus"), 0, 1)) >= 0) {
    EEPROM.update(EEPROM_MODBUSON, v);
    ok = true;
  } else if ((v = urlNumber(request, F("oneWireCycle"), oneWireCycleMin, oneWireCycleMax)) > 0) {
    oneWireCycle = v;
    cyclePos = 0; // stored by saveNextByte(), four bytes at once would hold the commands for up to 10 ms
    oneWireTimer.sleep(oneWireCycle);
    ok = true;
  } else if ((v = urlNumber(request, F("vcc"), 0, 5500)) == 0 || v >= 4500) {
    ok = calibrateVcc(v);
  } else if (urlNumber(request, F("scan"), 1, 1) > 0) {
    oneWireScan = true;
    ok = true;
  } else if (urlParam(request, F("desc"), text)) {
    saveText(EEPROM_DESCRIPTION, text);
    ok = true;
  }
  if (ok) textReply(out, F("200 OK"), F("ok"), F("OK"));
  else textReply(out, F("400 Bad Request"), F("badValue"), F("Wrong parameter or value."));
}

// ---------------------------------------------------------------- update of the firmware in steps
const __FlashStringHelper* updateError;
unsigned long updateLastData;
uint32_t updateId;

void restartModule() {
  finishCycle();
  debug.restart();
  resetFunc();
}
// Everything stored by the user, the address is on the DIP switches and stays
void defaultSettings() {
  cyclePos = sizeof(oneWireCycle);
  security.factoryReset();
  EEPROM.update(EEPROM_MODBUSON, 0);
  EEPROM.put(EEPROM_1WIRECYCLE, 60000UL);
  EEPROM.update(EEPROM_DESCRIPTION, 0);
  for (byte i = 0; i < numOfLEDControllers + numOfAnaOuts; i++) if (nameStored(i)) EEPROM.update(nameAddr(i), 0);
}
void factoryReset() {
  defaultSettings();
  restartModule();
}
void installUpdate() { update.install(updateId); }

// Requests which store something are refused when the supply is failing. Not the calibration of the 5 V: a wrong one makes the supply
// look low for ever and it has to be possible to correct it. A torn write of it is recognised by loadVccRef()
bool refuseLowVoltage(Panel& out, const String& request) {
  if (!vccBad || !(request.startsWith(F("GET /password")) || request.startsWith(F("GET /security?")) || request.indexOf(F("desc=")) > 0
      || request.indexOf(F("deleteNames=")) > 0 || request.indexOf(F("modbus=")) > 0 || request.indexOf(F("oneWireCycle=")) > 0)) return false;
  textReply(out, F("503 Service Unavailable"), F("lowV"), F("The 5 V supply is too low, nothing can be stored."));
  return true;
}
const __FlashStringHelper* lowVoltage() { return vccBad ? F("The supply voltage is too low.") : NULL; }

bool updateReply(Print& out) {
  if (updateError) textReply(out, F("409 Conflict"), F("update"), updateError);
  else textReply(out, F("200 OK"), F("ok"), F("OK"));
  return false;
}

// Body of the request: one part of the firmware. After an error the rest is read and thrown away,
// otherwise the browser gets a closed connection instead of the message.
bool updatePartStep(Panel& out, unsigned int n) {
  if (n == 0) { updateLastData = millis(); out.extend(); }
  for (byte i = 0; i < 128 && out.available(); i++) {
    byte b = out.read();
    updateLastData = millis();
    if (!updateError && !update.partDone()) updateError = update.partByte(b);
  }
  if (!updateError && update.partDone()) return updateReply(out);
  if (!out.gone() && millis() - updateLastData < (updateError ? 200 : 1500)) return true;
  if (!updateError) updateError = F("Data have not arrived.");
  return updateReply(out);
}

bool updateCheckStep(Panel& out, unsigned int n) {
  if (n == 0) updateError = update.checkBegin();
  out.extend();
  if (!updateError && !update.checkDone()) { update.checkPage(); return true; }
  if (!updateError) updateError = lowVoltage();
  if (!updateError) updateError = update.checkEnd(&updateId);
  if (!updateError) out.after(installUpdate); else updateSeen = 0;
  return updateReply(out);
}

void handleUpdateRequest(Panel& out, const String& request) {
  updateError = NULL;
  if (request.startsWith(F("POST "))) updateSeen = millis() | 1;
  if (request.startsWith(F("GET /update/info "))) {
    update.printInfo(out);
  } else if (request.startsWith(F("POST /update?begin="))) {
    updateError = lowVoltage();
    if (!updateError) updateError = update.begin(updateNumber(request, F("begin="), 10), updateNumber(request, F("crc="), 16), request.indexOf(F("force=1")) != -1);
    updateReply(out);
  } else if (request.startsWith(F("POST /update?part="))) {
    updateError = lowVoltage();
    if (!updateError) updateError = update.partBegin(updateNumber(request, F("part="), 10));
    out.steps(updatePartStep);
  } else if (request.startsWith(F("POST /update?finish="))) {
    out.steps(updateCheckStep);
  } else if (request.startsWith(F("POST /update?cancel="))) {
    update.cancel();
    updateReply(out);
  } else {
    updateError = F("Unknown command.");
    updateReply(out);
  }
}

// ----------------------------------------------------------------
void handleWebRequest(Panel& out, const String& request) {
  lastWebTime = millis() | 1;
  if (request.startsWith(F("GET /live "))) {
    if (commandsPerSecond > busyCommands) out.print(F("HTTP/1.1 503 Service Unavailable\r\nX-Code: busy\r\nRetry-After: 2\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n"));
    else out.steps(sendLive);
  } else if (request.startsWith(F("GET /status "))) {
    out.steps(sendStatus);
  } else if (request.startsWith(F("GET /log?since="))) {
    logSeq = readNumber(request.c_str() + 15, 10);
    out.steps(sendLog);
  } else if (request.startsWith(F("GET /health "))) {
    out.steps(sendHealth);
  } else if (request.startsWith(F("GET /health?clear=1 "))) {
    debug.clearMax();
    out.steps(sendHealth);
  } else if (request.startsWith(F("GET /names "))) {
    out.steps(sendNames);
  } else if (request.startsWith(F("GET /command?"))) {
    handleWebCommand(out, request);
  } else if (request.indexOf(F(" /update")) > 0 && !request.startsWith(F("GET /update "))) {
    handleUpdateRequest(out, request);
  } else if (request.startsWith(F("GET /password?reset=1 "))) { // the password is checked in authorize()
    textReply(out, F("200 OK"), F("ok"), F("Rebooting"));
    out.after(factoryReset);
  } else if (request.startsWith(F("GET /reboot"))) {
    textReply(out, F("200 OK"), F("ok"), F("Rebooting"));
    out.after(restartModule);
  } else if (debug.handleCommand(out, request)) {
    // /pause, /test
  } else if (request.startsWith(F("GET / ")) || request.startsWith(F("GET /debug ")) || request.startsWith(F("GET /update "))) {
    out.print(security.hasPage() ? F("HTTP/1.1 304 Not Modified") : F("HTTP/1.1 200 OK"));
    out.print(F("\r\nCache-Control: no-cache\r\nVary: Authorization\r\nETag: \""));
    out.print((const __FlashStringHelper*)panelTag);
    out.print(F("\"\r\nConnection: close\r\n"));
    if (!security.hasPage()) {
      out.print(F("Content-Type: text/html; charset=UTF-8\r\nContent-Encoding: gzip\r\nContent-Length: "));
      out.println(sizeof(panelPage) + sizeof(panelPage2));
      out.page(panelPage, sizeof(panelPage), panelPage2, sizeof(panelPage2));
    }
    out.println();
  } else {
    textReply(out, F("404 Not Found"), F("notFound"), F("404 Not Found"));
  }
}

IPAddress commandIP;             // source of the last received command, 0.0.0.0 = RS485
bool commandFromWeb = false;     // test command from the debug page

// Text messages from RS485 line by line without waiting for the rest of the message, overlong lines are discarded
// (same rules as FW 2.1). Returns true with a command for this module, without the module name.
bool receiveRS485(String *cmd) {
    static char line[rs485MaxMsgLen + 1];
    static byte len = 0;
    static bool overflow = false;
    static unsigned long lastCharTime = 0;
    bool complete = false;
    while (!complete && Serial3.available() > 0) {
        char c = Serial3.read();
        lastCharTime = millis();
        if (c == '\n' || c == '\r') complete = true;
        else if (len < rs485MaxMsgLen) line[len++] = c;
        else overflow = true;
    }
    if (!complete && (len > 0 || overflow) && millis() - lastCharTime > rs485Silence) complete = true;
    if (!complete) return false;
    bool valid = len > 0 && !overflow;
    line[len] = 0;
    len = 0;
    overflow = false;
    const char* msg = line;
    while (*msg == ' ') msg++;
    if (!valid || !isForThisModule(msg)) return false;
    *cmd = String(msg + boardAddressRailStr.length());
    cmd->trim();
    return true;
}

boolean receivePacket(String *cmd) {
    commandIP = IPAddress(0, 0, 0, 0);
    commandFromWeb = debug.takeTestCommand(cmd);
    if (commandFromWeb) return true;

    if (!rtuOn && receiveRS485(cmd)) { heardMaster(); return true; }
    
    if (ethOn) {
      int packetSize = udpRecv.parsePacket();
      if (packetSize) {
        memset(inputPacketBuffer, 0, sizeof(inputPacketBuffer));
        udpRecv.read(inputPacketBuffer, inputPacketBufferSize - 1);
        commandIP = udpRecv.remoteIP();
        byte len = strlen(inputPacketBuffer);
        if (!security.commandAllowed(commandIP)) { // not from the master
          debug.log(LOG_REJECTED, commandIP, inputPacketBuffer, packetSize);
        } else if (!isForThisModule(inputPacketBuffer)) {
          debug.log(LOG_OTHER, commandIP, inputPacketBuffer, len);
        } else {
          commandReceived = true;
          lastCommandTime = millis();
          commandCount++;
          heardMaster();
          commandsNow++;
          *cmd = String(inputPacketBuffer + boardAddressRailStr.length());
          cmd->trim();
          return true;
        }
      }
    }
   
    return false;
}

// "rail1 ..." must not match module 10
bool isForThisModule(const char* msg) {
    byte len = boardAddressRailStr.length();
    return strncmp(msg, boardAddressRailStr.c_str(), len) == 0 && (msg[len] == ' ' || msg[len] == 0);
}

void processCommands() {
    static unsigned long secondStart = 0;
    if (millis() - secondStart >= 1000) {
        secondStart = millis();
        commandsPerSecond = commandsNow;
        commandsNow = 0;
    }
    String cmd;
    if (!receivePacket(&cmd)) return;
    trafficLight();
    bool paused = debug.paused() && !commandFromWeb;
    bool restart = false;
    if (paused) debug.commandBegin();
    bool known = executeCommand(cmd, &restart);
    if (paused) debug.commandEnd();
    debug.log(commandFromWeb && known ? LOG_TEST : !known ? LOG_UNKNOWN : paused ? LOG_PAUSED : LOG_DONE, commandIP, cmd.c_str(), cmd.length());
    if (restart && !paused) {
        dbgln("Reset command received");
        finishCycle();
        debug.restart();
        resetFunc();
    }
}

// Number of the output after its name: "led1 rgb ..." has it at 3, "ao12 5" at 2. Returns 0 if it is not 1 - max.
byte outputNumber(const char* s, byte max) {
    if (s[0] < '1' || s[0] > '9') return 0;
    byte n = s[0] - '0';
    if (isdigit(s[1])) n = n * 10 + s[1] - '0';
    else if (s[1] && !isspace(s[1])) return 0;
    return n <= max ? n : 0;
}

// Executes a command without the module name, returns false if it is not known. Positions in the text are fixed:
// two characters for the number of the output, then four for the name of the LED command, the rest is the value.
bool executeCommand(const String& cmd, bool* restart) {
    const char* c = cmd.c_str();
    byte len = cmd.length();
    if (strncmp_P(c, PSTR("led"), 3) == 0) {
        byte n = outputNumber(c + 3, numOfLEDControllers);
        if (!n || len < 6) return false;
        word* led = &Mb.MbData[rgbOutFirstByte + (n - 1) * 5]; // red, green, blue, dim, blk
        char name[5];
        strncpy(name, c + 5, 4);
        name[4] = 0;
        const char* k = name;
        while (isspace(*k)) k++;
        if (strlen(k) > 3 && !isspace(k[3])) return false;
        const char* value = len > 9 ? c + 9 : "";
        if (strncmp_P(k, PSTR("rgb"), 3) == 0) {
            char digits[11];
            strncpy(digits, value, 10);
            digits[10] = 0;
            long rgb = atol(digits);
            led[0] = (byte)(rgb % 1000);
            led[1] = (byte)(rgb % 1000000 / 1000);
            led[2] = (byte)(rgb / 1000000);
        } else if (strncmp_P(k, PSTR("dim"), 3) == 0) led[3] = constrain(atol(value), 0, 255);
        else if (strncmp_P(k, PSTR("blk"), 3) == 0) led[4] = constrain(atol(value), 0, 9999);
        else return false;
        return true;
    }
    if (strncmp_P(c, PSTR("ao"), 2) == 0) {
        byte n = outputNumber(c + 2, numOfAnaOuts);
        if (!n) return false;
        Mb.MbData[anaOutFirstByte + n - 1] = constrain(len > 4 ? atol(c + 4) : 0, 0, 255);
        if (sweepAo == n) sweepAo = 0;
        return true;
    }
    // documented in the header but was not implemented (same as FW 2.1)
    *restart = strcmp_P(c, PSTR("rst")) == 0;
    return *restart;
}
