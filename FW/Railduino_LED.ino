/*
    Copyright (C) 2021  Ing. Pavel Sedlacek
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
     LAN check (gateway ping):       10000 ms    // Ethernet module re-initialized after 3 failed pings in a row
   watchdog: 8 s, the board restarts when the main loop gets stuck

   webserver (port 80): status, manual control, names, settings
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
#define fwVer "LED 1.1 22122026.4"

#include <SimpleModbusSlave.h>
#include <OneWire.h>
#include <DS2438.h>
#include <Ethernet.h>
#include <EthernetUdp.h>
#include <MgsModbus.h>
#include <FastLED.h>
#include <utility/w5100.h>
#include <EEPROM.h>
#include <RailduinoWeb.h>
#include <RailduinoDebug.h>
#include <RailduinoUpdate.h>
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
WebSecurity security;            // password of the webserver, master IP filter
UPDATE_FIRMWARE_MARKER("led", fwVer)
ModuleDebug debug;               // message log, pause of the master, health of the module
FirmwareUpdate update;           // update of the firmware over the web
word pausedOutputs[anaOutFirstByte + 12]; // outputs requested by the master during the pause

#define EEPROM_MODBUSON 1        // 1 = MODBUS TCP enabled
#define EEPROM_1WIRECYCLE 10     // unsigned long, same as in FW 2.1
#define EEPROM_DESCRIPTION 91
#define EEPROM_LED_NAMES 200     // 16 x 41 bytes
#define EEPROM_AO_NAMES 856      // 12 x 41 bytes
#define EEPROM_SECURITY 3000     // WEB_SEC_EEPROM_SIZE bytes, same as in FW 2.1
bool modbusTcpOn = false;

#define ledFrameTime 10          // refresh of LED outputs (ms)
#define testLedTime 5000         // white light started from the webserver to find the channel (ms)
byte testLed = 0;                // 1-16, 0 = off
unsigned long testLedStart = 0;

#define oneWireCycleMin 5000
#define oneWireCycleMax 60000
unsigned long oneWireCycle = 60000; // cycle of 1-Wire sensors (ms)
#define oneWireSubCycle 2000     // one step of the measurement (ms), same as in FW 2.1
#define heartBeatCycle 60000
#define statusLedTimeOn 50
#define statusLedTimeOff 990
#define blinkTimePer 500
#define commLedTimeOn 50
#define commLedTimeOff 50
#define debouncingTime 5
#define serial3TxControl 16
#define rs485MaxMsgLen 64        // max. length of text message received from RS485
#define rs485Silence 25          // message without line ending is processed after this silence (ms)

#define NUM_LEDS 1
#define numOfLEDControllers 16
byte ledRGBValue[numOfLEDControllers][3] = {{0, 0, 0},{0, 0, 0},{0, 0, 0},{0, 0, 0},{0, 0, 0},{0, 0, 0},{0, 0, 0},{0, 0, 0},{0, 0, 0},{0, 0, 0},{0, 0, 0},{0, 0, 0},{0, 0, 0},{0, 0, 0},{0, 0, 0},{0, 0, 0}};
float ledBlkCycValue[numOfLEDControllers] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
byte ledDimValue[numOfLEDControllers] = {255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255};
CRGB leds[NUM_LEDS];

#define numOfAnaOuts 12
int anaOutPins[numOfAnaOuts] = {44, 45, 46, 2, 3, 5, 6, 7, 8, 9, 11, 12};
#define numOfDipSwitchPins 7
int dipSwitchPins[numOfDipSwitchPins] = {57, 58, 59, 62, 56, 55, 54};
#define numOfLedPins 2
int ledPins[numOfLedPins] = {13, 17};
int boardAddress = 0;
int ethOn = 0;
int rtuOn = 0;
long baudRate = 115200;
bool ticTac = 0;

String boardAddressStr;
String boardAddressRailStr;
String railStr = "rail";
String ledStr = "led";
#define numOfLedCmds 3
String ledCmdsStr[numOfLedCmds] = {"rgb","dim","blk"};
String anaOutStr = "ao";
String rstStr = "rst";
String heartBeatStr = "hb";
String anaOutCommand[numOfAnaOuts];
String ledCommand[numOfLEDControllers];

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

Timer statusLedTimerOn;
Timer statusLedTimerOff;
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
#define pingTimeout 1000         // Gateway ping reply timeout (ms)
#define commandAliveTime 330000  // Command from the master received within this time (ms) = LAN works, do not reset the module
                                 // (Loxone repeats commands every 300 s; a reset throws away commands waiting in the module)
#define pingRetryDelay 60000     // Gateway ping cycle while the gateway is down but commands are coming (ms)
#define pingFailLimit 3          // Failed gateway pings in a row before Ethernet module re-init
bool dhcpSuccess = false;
bool commandReceived = false;    // command for this board was received over LAN since start
bool gatewayDown = false;        // gateway does not answer, but commands are coming
unsigned long lastCommandTime = 0;
IPAddress ethIP, ethSubnet, ethGateway, ethDns; // last known IP configuration (restored after re-init)

MgsModbus Mb;

OneWire ds[2] = {64, 63};
DS2438 ds2438[2] = {&ds[0], &ds[1]};
byte oneWireData[12];
byte oneWireAddr[8];

#define maxSensors 10
byte readstage = 0, resolution = 11;
byte sensors[maxSensors][8], DS2438count[2], DS18B20count[2];
bool moreSensors[2];             // more than maxSensors on the bus
byte sensors2438[2][maxSensors][8], sensors18B20[2][maxSensors][8];
float tempDS2438_1, tempDS2438_2;
float voltDS2438_1, voltDS2438_2;
float currDS2438_1, currDS2438_2;

// Last valid values for the webserver
struct SensorValue { float temp, vad, vsens; byte errors; bool valid; };
SensorValue values2438[2][maxSensors], values18B20[2][maxSensors];

// The Arduino IDE does not generate prototypes behind the long texts of the web page
void handleWebServer();
void processCommands();
bool isForThisModule(const char* msg);
bool executeCommand(const String& cmd, bool* restart);

void setup() {
    // Watchdog stays enabled after a watchdog reset - disable it until setup is done
    MCUSR = 0;
    wdt_disable();

    memset(Mb.MbData, 0, sizeof(Mb.MbData));
    update.setDebug(&debug);
    debug.begin(Mb.MbData, pausedOutputs, anaOutFirstByte + numOfAnaOuts);
    
    Serial.begin(115200);  
   
    dbg("Railduino firmware version: ");
    dbgln(ver);
    
    for (int i = 0; i < numOfLEDControllers; i++) {
        ledCommand[i] = ledStr + String(i + 1, DEC);
     }

    FastLED.addLeds<WS2811,29,RGB>(leds, NUM_LEDS);
    FastLED.addLeds<WS2811,27,RGB>(leds, NUM_LEDS);
    FastLED.addLeds<WS2811,25,RGB>(leds, NUM_LEDS);
    FastLED.addLeds<WS2811,23,RGB>(leds, NUM_LEDS);
    FastLED.addLeds<WS2811,21,RGB>(leds, NUM_LEDS);
    FastLED.addLeds<WS2811,20,RGB>(leds, NUM_LEDS);
    FastLED.addLeds<WS2811,19,RGB>(leds, NUM_LEDS);
    FastLED.addLeds<WS2811,18,RGB>(leds, NUM_LEDS);
    FastLED.addLeds<WS2811,47,RGB>(leds, NUM_LEDS);
    FastLED.addLeds<WS2811,48,RGB>(leds, NUM_LEDS);
    FastLED.addLeds<WS2811,49,RGB>(leds, NUM_LEDS);
    FastLED.addLeds<WS2811,69,RGB>(leds, NUM_LEDS);
    FastLED.addLeds<WS2811,68,RGB>(leds, NUM_LEDS);
    FastLED.addLeds<WS2811,67,RGB>(leds, NUM_LEDS);
    FastLED.addLeds<WS2811,66,RGB>(leds, NUM_LEDS);
    FastLED.addLeds<WS2811,65,RGB>(leds, NUM_LEDS);

    for (int i = 0; i < numOfLEDControllers; i++) {
        FastLED[i].setDither(DISABLE_DITHER); // it alternates brightness between frames and could be visible at 100 frames per second
        Mb.MbData[rgbOutFirstByte + i * 5 + 3] = ledDimValue[i];
    }

    for (int i = 0; i < numOfAnaOuts; i++) {
        pinMode(anaOutPins[i], OUTPUT);
        anaOutCommand[i] = anaOutStr + String(i + 1, DEC);
    }

    for (int i = 0; i < numOfLedPins; i++) {
        pinMode(ledPins[i], OUTPUT);
    }

    statusLedTimerOn.sleep(statusLedTimeOn);
    statusLedTimerOff.sleep(statusLedTimeOff);
    heartBeatTimer.sleep(heartBeatCycle);
 
    for (int i = 0; i < 4; i++) {
        pinMode(dipSwitchPins[i], INPUT);
        if (!digitalRead(dipSwitchPins[i])) { boardAddress |= (1 << i); }
    }

    pinMode(dipSwitchPins[4], INPUT);
    if (!digitalRead(dipSwitchPins[4]))  { ethOn = 1; dbgln("Ethernet ON");} else { ethOn = 0; dbgln("Ethernet OFF");}

    pinMode(dipSwitchPins[5], INPUT); 
    if (!digitalRead(dipSwitchPins[5]))  { rtuOn = 1; dbgln("485 RTU ON ");} else { rtuOn = 0; dbgln("485 RTU OFF");}
    
    dbg(baudRate);
    dbgln(" Bd");
            
    boardAddressStr = String(boardAddress);  
    boardAddressRailStr = railStr + String(boardAddress);

    security.begin(EEPROM_SECURITY);
    Mb.MbsFilter = [](IPAddress ip) -> boolean { return security.commandAllowed(ip) && !debug.paused(); };
    modbusTcpOn = EEPROM.read(EEPROM_MODBUSON) == 1;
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
    dbgln(boardAddressStr);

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

    debug.stage(ST_OUTPUTS);
    setLedsShow();

    setAnaOut();
       
    if (ethOn) {
      debug.stage(ST_WEB);
      handleWebServer();
      debug.stage(ST_MODBUS);
      if (modbusTcpOn) Mb.MbsRun();
      debug.stage(ST_DHCP);
      IPrenew();
      debug.stage(ST_PING);
      if (checkEthernetTimer.isOver()) {
        checkEthernet();
        checkEthernetTimer.sleep(gatewayDown ? pingRetryDelay : checkEthernetCycle);
      }
    }

    debug.stage(ST_RS485);
    if (rtuOn) {modbus_update(); heartBeat();}   

}

void (* resetFunc) (void) = 0; 

// Maintain Ethernet connection - DHCP lease renewal and retries (each attempt blocks up to dhcpTimeout).
// The default 60 s DHCP timeout used to freeze the whole board (LEDs, commands) while the DHCP server was down.
void IPrenew()
{
  static unsigned long nextMaintain = 0;
  if ((long)(millis() - nextMaintain) < 0) return;
  nextMaintain = millis() + 1000;
  wdt_reset();
  // W5100 has only 4 sockets, with MODBUS TCP all are in use and DHCP needs one
  bool freeSocket = modbusTcpOn && W5100.getChip() == 51;
  if (freeSocket) udpSend.stop();
  byte rtnVal = Ethernet.maintain();
  if (freeSocket) udpSend.begin(sendPort);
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

// Send ICMP echo request (ping) to the gateway via raw socket, returns true if echo reply arrives in time
// (same as FW 2.1)
bool pingGateway()
{
  static uint16_t pingSeq = 0;
  bool replied = false;

  // W5100 has only 4 sockets - if all are in use, close UDP receiver for the time of the ping
  bool udpRecvClosed = false;
  uint8_t s = findFreeSocket();
  static byte skipped = 0;
  if (s == MAX_SOCK_NUM && skipped < 5) { // sockets are often busy only for a moment - do not risk lost commands
    skipped++;
    return true;
  }
  skipped = 0;
  if (s == MAX_SOCK_NUM) {
    udpRecv.stop();
    udpRecvClosed = true;
    s = findFreeSocket();
  }
  if (s == MAX_SOCK_NUM) { // still no free socket - skip this check
    dbgln(F("Gateway ping skipped - no free socket"));
    if (udpRecvClosed) udpRecv.begin(listenPort);
    return true;
  }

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
  uint16_t txPtr = W5100.readSnTX_WR(s);
  w5xBufferCopy(s, txPtr, packet, sizeof(packet), true);
  W5100.writeSnTX_WR(s, txPtr + sizeof(packet));
  W5100.execCmdSn(s, Sock_SEND);

  unsigned long start = millis();
  while (!replied && millis() - start < pingTimeout) {
    if (W5100.readSnIR(s) & SnIR::TIMEOUT) break; // gateway did not answer ARP
    if (W5100.readSnRX_RSR(s) < 6) continue;
    // Received packet: 4 bytes source IP + 2 bytes length + ICMP message
    uint16_t rxPtr = W5100.readSnRX_RD(s);
    uint8_t reply[6 + sizeof(packet)];
    w5xBufferCopy(s, rxPtr, reply, sizeof(reply), false);
    uint16_t len = ((uint16_t)reply[4] << 8) | reply[5];
    replied = len >= 8 && reply[6] == 0 && reply[10] == 'R' && reply[11] == 'D' && reply[12] == packet[6] && reply[13] == packet[7];
    W5100.writeSnRX_RD(s, rxPtr + 6 + len);
    W5100.execCmdSn(s, Sock_RECV);
  }
  W5100.execCmdSn(s, Sock_CLOSE);
  W5100.writeSnIR(s, 0xFF);
  SPI.endTransaction();
  if (udpRecvClosed) udpRecv.begin(listenPort);
  return replied;
}

// Check the Ethernet module - ping the gateway, re-initialize the module after repeated failures
void checkEthernet()
{
  static byte pingFailCount = 0;
  static byte failLimit = pingFailLimit; // it grows, so a long outage of the router does not mean a reset every 30 s
  if (!dhcpSuccess) return; // no IP yet, DHCP retries are handled by IPrenew()
  if (Ethernet.localIP()[0] == 0) { // module lost its configuration (spontaneous reset)
    dbgln(F("Ethernet module lost configuration, re-initializing."));
    resetEthernetModule();
    pingFailCount = 0;
    return;
  }
  saveEthConfig();
  if (pingGateway()) {
    pingFailCount = 0;
    failLimit = pingFailLimit;
    gatewayDown = false;
    return;
  }
  pingFailCount++;
  debug.event(F("gateway does not answer ping"));
  dbgln("Gateway ping failed: " + String(pingFailCount));
  if (pingFailCount >= failLimit) {
    if ((commandReceived && millis() - lastCommandTime < commandAliveTime) || udpDataWaiting(listenPort)) { // only the router is down
      pingFailCount = failLimit - 1;
      gatewayDown = true;
      return;
    }
    dbgln(F("Gateway unreachable, re-initializing Ethernet module."));
    resetEthernetModule();
    pingFailCount = 0;
    if (failLimit < 30) failLimit *= 2;
  }
}

void printIPAddress()
{
  for (byte thisByte = 0; thisByte < 4; thisByte++) {
    dbg(Ethernet.localIP()[thisByte]);
    dbg(".");
  }
}

void heartBeat() {
    if (!heartBeatTimer.isOver()) { 
      return;
    }  
    
    heartBeatTimer.sleep(heartBeatCycle);
    if (ticTac) {
      sendMsg(heartBeatStr + " 1");
      ticTac = 0;
    } else {
      sendMsg(heartBeatStr + " 0");
      ticTac = 1;
    }   
}

void statusLed() {
    if (statusLedTimerOff.isOver()) { 
       statusLedTimerOn.sleep(statusLedTimeOn);
       statusLedTimerOff.sleep(statusLedTimeOff);
       digitalWrite(ledPins[0],HIGH);  
    }  
    if (statusLedTimerOn.isOver()) { digitalWrite(ledPins[0],LOW);} 
}

String oneWireAddressToString(byte addr[]) {
    String s = "";
    for (int i = 0; i < 8; i++) {
        s += String(addr[i], HEX);
    }
    return s;
}

void lookUpSensors(){
  for (int i = 0; i < 2; i++) {
    byte j=0, k=0, l=0, m=0;
    // j < maxSensors: sensors[] has maxSensors rows, "<=" wrote past its end with 11+ devices on the bus
    while ((j < maxSensors) && (ds[i].search(sensors[j]))){
      // "!crc8(...) != x" compared 0/1 with the CRC byte, so almost every address passed the check
      if (OneWire::crc8(sensors[j], 7) == sensors[j][7]){
          if (sensors[j][0] == 38){
            for (l=0;l<8;l++){ sensors2438[i][k][l]=sensors[j][l]; }  
            k++;  
          } else {
            for (l=0;l<8;l++){ sensors18B20[i][m][l]=sensors[j][l]; }
            m++;
            dssetresolution(ds[i],sensors[j],resolution);
          }
      }
      j++;
    }
    moreSensors[i] = j == maxSensors && ds[i].search(oneWireAddr);
    if (moreSensors[i]) debug.event(F("more than 10 1-Wire sensors, the rest is ignored"));
    DS2438count[i] = k;
    DS18B20count[i] = m;
    dbgln("1-wire bus " + String(i+1) + " DS2438 sensors found: " + String(DS2438count[i]) + ", DS18B20 sensors found: " + String(DS18B20count[i]));
  }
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

float dsreadtemp(OneWire ow, byte addr[8]) {
  int i;
  byte data[12];
  float celsius;
  ow.reset();
  ow.select(addr);
  ow.write(0xBE);         
  for ( i = 0; i < 9; i++) {
    data[i] = ow.read();
  }
  if (OneWire::crc8(data, 8) != data[8] || data[4] == 0) return NAN; // read error (noise, sensor disconnected)

  int16_t TReading = (data[1] << 8) | data[0];  
  celsius = 0.0625 * TReading;
  return celsius;
}


// Store a value for the webserver, the last valid one is kept after a failed read
void storeValue(SensorValue& s, bool ok, float temp, float vad, float vsens) {
  if (!ok) { if (s.errors < 255) s.errors++; return; }
  s.temp = temp;
  s.vad = vad;
  s.vsens = vsens;
  s.errors = 0;
  s.valid = true;
}

void processOnewire() {
  
   static byte oneWireState = 0;
   static byte oneWireCnt = 0;
     
   switch(oneWireState)
   {
   case 0:
     if (!oneWireTimer.isOver()) {
        return;
     }
     oneWireTimer.sleep(oneWireCycle);   
     oneWireSubTimer.sleep(oneWireSubCycle);   
     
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
           storeValue(values2438[0][oneWireCnt], !ds2438[0].isError(), ds2438[0].getTemperature(), ds2438[0].getVoltage(DS2438_CHA), ds2438[0].getVoltage(DS2438_CHB));
          if (!ds2438[0].isError()) {
             tempDS2438_1 = ds2438[0].getTemperature();
             voltDS2438_1 = ds2438[0].getVoltage(DS2438_CHA);
             currDS2438_1 = ds2438[0].getVoltage(DS2438_CHB);
             Mb.MbData[oneWireTempByte + (oneWireCnt*3)] = tempDS2438_1*100; 
             Mb.MbData[oneWireVadByte + (oneWireCnt*3)] = voltDS2438_1*100; 
             Mb.MbData[oneWireVsensByte + (oneWireCnt*3)] = currDS2438_1*100; 
             sendMsg("1w1 " + oneWireAddressToString(sensors2438[0][oneWireCnt]) + " " + String(tempDS2438_1, 2) + " " + String(voltDS2438_1, 2) + " " + String(currDS2438_1, 3));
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
          storeValue(values2438[1][oneWireCnt], !ds2438[1].isError(), ds2438[1].getTemperature(), ds2438[1].getVoltage(DS2438_CHA), ds2438[1].getVoltage(DS2438_CHB));
          if (!ds2438[1].isError()) {
             tempDS2438_2 = ds2438[1].getTemperature();
             voltDS2438_2 = ds2438[1].getVoltage(DS2438_CHA);
             currDS2438_2 = ds2438[1].getVoltage(DS2438_CHB);
             Mb.MbData[oneWireTempByte + maxSensors*3 + (oneWireCnt*3)] = tempDS2438_2*100; 
             Mb.MbData[oneWireVadByte + maxSensors*3 + (oneWireCnt*3)] = voltDS2438_2*100; 
             Mb.MbData[oneWireVsensByte + maxSensors*3 +(oneWireCnt*3)] = currDS2438_2*100; 
             sendMsg("1w2 " + oneWireAddressToString(sensors2438[1][oneWireCnt]) + " " + String(tempDS2438_2, 2) + " " + String(voltDS2438_2, 2) + " " + String(currDS2438_2, 3));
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
           float temp = dsreadtemp(ds[0],sensors18B20[0][oneWireCnt]);
           storeValue(values18B20[0][oneWireCnt], !isnan(temp), temp, 0, 0);
           if (!isnan(temp)) {
             Mb.MbData[oneWireDS18B20Byte + oneWireCnt] = temp*100;
             sendMsg("1w1 " + oneWireAddressToString(sensors18B20[0][oneWireCnt]) + " " + String(temp, 2));
           } else {
             dbgln("1-wire read error: " + oneWireAddressToString(sensors18B20[0][oneWireCnt]));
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
           float temp = dsreadtemp(ds[1],sensors18B20[1][oneWireCnt]);
           storeValue(values18B20[1][oneWireCnt], !isnan(temp), temp, 0, 0);
           if (!isnan(temp)) {
             Mb.MbData[oneWireDS18B20Byte + maxSensors + oneWireCnt] = temp*100;
             sendMsg("1w2 " + oneWireAddressToString(sensors18B20[1][oneWireCnt]) + " " + String(temp, 2));
           } else {
             dbgln("1-wire read error: " + oneWireAddressToString(sensors18B20[1][oneWireCnt]));
           }
         oneWireCnt++;
      } else {
        oneWireState = 0;
      }
    break;
  }
}

void sendMsg(String message) {
    message = railStr + boardAddressStr + " " + message;
    message.toCharArray(outputPacketBuffer, outputPacketBufferSize);
    debug.log(LOG_SENT, sendIpAddress, outputPacketBuffer, strlen(outputPacketBuffer));
   
    digitalWrite(ledPins[1],HIGH);
    
    if (ethOn) {
      udpSend.beginPacket(sendIpAddress, remPort);
      udpSend.write(outputPacketBuffer, message.length());
      udpSend.endPacket();
    }

    if (!rtuOn) {
    digitalWrite(serial3TxControl, HIGH);     
    Serial3.print(message + "\n");
    Serial3.flush(); // wait until the last byte is sent, then release the bus
    digitalWrite(serial3TxControl, LOW);
    }
     
    digitalWrite(ledPins[1],LOW);
    
    dbg("Sending packet: ");
    dbgln(message);
}


void setLedsShow() {
    // 100 frames per second are enough for smooth breathing. Without the limit the LEDs took almost all the time of the processor
    // and blocked interrupts, commands and the webserver were slower.
    static unsigned long lastFrame = 0;
    if (millis() - lastFrame < ledFrameTime) return;
    lastFrame = millis();
    for (int i = 0; i < numOfLEDControllers; i++) {
       fill_solid(leds, 1,  CRGB( Mb.MbData[rgbOutFirstByte + i*5], Mb.MbData[rgbOutFirstByte + i*5 + 1], Mb.MbData[rgbOutFirstByte + i*5 + 2]));
       uint16_t blk = Mb.MbData[rgbOutFirstByte + i * 5 + 4];
       uint8_t dim = Mb.MbData[rgbOutFirstByte + i * 5 + 3];
       if (testLed == i + 1) {
          if (millis() - testLedStart < testLedTime) {
            fill_solid(leds, 1, CRGB(255, 255, 255));
            FastLED[i].showLeds(255);
            continue;
          }
          testLed = 0;
       }
       if (blk > 0) {
          // Phase within one cycle only: millis() itself must not be converted to float,
          // on AVR float has a 24-bit mantissa and the breathing gets choppy after days of uptime.
          uint32_t period = 2UL * blk;
          uint8_t phase = (millis() % period) * 256UL / period;
          FastLED[i].showLeds(scale8(dim8_video(cubicwave8(phase)), dim));
       } else {
          FastLED[i].showLeds(dim);
       }
    }
}

void setAnaOut() {
    for (int i = 0; i < numOfAnaOuts; i++) {
       analogWrite(anaOutPins[i], Mb.MbData[anaOutFirstByte + i]);
    }
   
}

// ---------------------------------------------------------------- webserver
// Page of the LED module, the rows are created in the browser from /status
const char pageHead[] PROGMEM = R"=====(<!DOCTYPE HTML><html><head><meta charset="UTF-8"><meta name="viewport" content="width=device-width"><title>Railduino LED</title><style>
body{font-family:Arial,sans-serif;font-size:14px}.container{max-width:1000px;margin:0 auto;position:relative}h2,h3{color:#444}
table.outer{border:1px solid #ccc;width:100%;border-radius:8px;background-color:#f8f9fa;padding:0 10px 10px 15px}
td{vertical-align:top;padding:2px}table table td{vertical-align:middle;height:26px;white-space:nowrap}
input{font-size:14px;color:#555;padding:3px;border:1px solid #ccc;border-radius:4px}input[type=color]{padding:0;width:40px;height:24px}
input[type=number]{width:60px}.name{width:150px}.top{position:absolute;top:0;right:0}.err{color:red}.note{color:#777}
.other-settings-table td:first-child{width:170px}
</style><script>
)=====";

const char pageScript[] PROGMEM = R"=====(
let built=false;const $=i=>document.getElementById(i);
const cmd=q=>ask('/command?'+q).then(updateStatus);
const enc=encodeURIComponent;
function el(p,t,a){let e=document.createElement(t);Object.assign(e,a);p.appendChild(e);return e;}
function cell(r,t,a){let c=el(r,'td',{});return el(c,t,a);}
function set(i,v){let e=$(i);if(e&&document.activeElement!==e&&e.value!==String(v))e.value=v;}
const hex=l=>'#'+l.slice(0,3).map(x=>(x&255).toString(16).padStart(2,'0')).join('');
function build(d){
d.led.forEach((l,i)=>{let n=i+1,r=el($('leds'),'tr',{});
cell(r,'span',{textContent:'LED '+n,title:'UDP: rail'+d.addr+' led'+n+' rgb BBBGGGRRR | dim 0-255 | blk 0-9999'});
cell(r,'input',{type:'color',id:'c'+n,onchange:e=>cmd('led='+n+'&rgb='+e.target.value.slice(1))});
cell(r,'input',{type:'number',id:'d'+n,min:0,max:255,onchange:e=>cmd('led='+n+'&dim='+e.target.value)});
cell(r,'input',{type:'number',id:'b'+n,min:0,max:9999,onchange:e=>cmd('led='+n+'&blk='+e.target.value)});
cell(r,'input',{type:'button',value:'Test',onclick:()=>cmd('test='+n)});
cell(r,'input',{className:'name',maxLength:30,value:d.ledNames[i],onchange:e=>cmd('ledName='+n+'&name='+enc(e.target.value))});});
d.ao.forEach((v,i)=>{let n=i+1,r=el($('aos'),'tr',{});
cell(r,'span',{textContent:'AO '+n,title:'UDP: rail'+d.addr+' ao'+n+' 0-255'});
cell(r,'input',{type:'range',id:'a'+n,min:0,max:255,onchange:e=>cmd('ao='+n+'&val='+e.target.value)});
cell(r,'span',{id:'v'+n});
cell(r,'input',{className:'name',maxLength:30,value:d.aoNames[i],onchange:e=>cmd('aoName='+n+'&name='+enc(e.target.value))});});
$('desc').value=d.desc;$('modbus').checked=d.modbus==1;built=true;}
function updateStatus(){return fetch('/status').then(r=>r.json()).then(d=>{secUpdate(d);if(!built)build(d);
$('paused').textContent=d.pause?'Miniserver is paused on the Debug page, '+Math.ceil(d.pause/60)+' min left':'';
$('info').textContent='rail'+d.addr+' | IP '+d.ip+' | gateway '+d.gw+' | MAC '+d.mac+' | firmware '+d.ver+' | running '+Math.floor(d.up/86400)+' d '+Math.floor(d.up%86400/3600)+' h '+Math.floor(d.up%3600/60)+' min';
$('more').textContent=d.more.map((m,i)=>m?'More than 10 sensors on 1-Wire bus '+(i+1)+', the rest is ignored. ':'').join('');set('cycle',d.cycle);
d.led.forEach((l,i)=>{let n=i+1;set('c'+n,hex(l));set('d'+n,l[3]);set('b'+n,l[4]);});
d.ao.forEach((v,i)=>{let n=i+1;set('a'+n,v);$('v'+n).textContent=v+' ('+(v/25.5).toFixed(1)+'\u00a0V)';});
let s=$('sens');s.textContent='';d.sensors.forEach(x=>{let r=el(s,'tr',{className:x.err?'err':''});
let u=x.vad!==undefined;let h=Math.min(100,Math.max(0,-12.5+25*x.vad));
[x.bus,x.sn,x.ok?x.temp.toFixed(2)+' °C':'-',u&&x.ok?h.toFixed(0)+' % ('+x.vad.toFixed(2)+' V)':'',u&&x.ok?Math.max(0,x.vsens*4000).toFixed(0)+' lx ('+x.vsens.toFixed(3)+' V)':'',x.err?'read error '+x.err+'x':''].forEach(t=>el(r,'td',{textContent:t}));});
});}
document.addEventListener('DOMContentLoaded',()=>{updateStatus();setInterval(updateStatus,3000);});
</script></head><body><div class="container"><div class="top"><input type="button" value="Debug" onclick="location.href='/debug'"> <input type="button" value="Update" onclick="location.href='/update'"> <input type="button" value="Reboot" onclick="reboot()"></div>
<h2>Railduino LED</h2><p id="info"></p><p id="paused" class="err"></p><p id="more" class="err"></p>
)=====";

const char pageBody[] PROGMEM = R"=====(
<table class="outer"><tr><td><h3>LED outputs</h3><table><tr><td></td><td>Color</td><td>Dim</td><td>Breathing (ms)</td><td></td><td>Name</td></tr><tbody id="leds"></tbody></table>
<p class="note">Breathing = half of the cycle in ms, 0 = steady light. Values set here last until the next command from the Miniserver.</p></td>
<td><h3>Analog outputs</h3><table id="aos"></table></td></tr></table><br>
<table class="outer"><tr><td><h3>1-Wire sensors</h3><table cellspacing="6"><tr><td>Bus</td><td>ID</td><td>Temperature</td><td>Humidity</td><td>Light</td><td></td></tr><tbody id="sens"></tbody></table></td></tr></table><br>
<table class="outer"><tr><td><h3>Settings</h3><table class="other-settings-table"><tr><td>Description</td><td><input class="name" id="desc" maxlength="30" onchange="cmd('desc='+enc(this.value))"></td></tr>
<tr><td>1-Wire cycle</td><td><input type="number" id="cycle" min="5000" max="60000" step="1000" onchange="cmd('oneWireCycle='+this.value)"> ms (5000-60000)</td></tr>
<tr><td>Modbus TCP (port 502)</td><td><input type="checkbox" id="modbus" onchange="cmd('modbus='+(this.checked?1:0))"> applied after reboot</td></tr></table></td></tr></table><br>
</div></body></html>
)=====";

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

// Text of max. 40 bytes without characters with a meaning in HTML or JSON, a UTF-8 character is never cut in half
void saveText(int addr, const String& encoded) {
  char text[41];
  byte len = 0;
  for (unsigned int i = 0; i < encoded.length() && len < 40; i++) {
    char c = encoded[i];
    if (c == '+') c = ' ';
    if (c == '%') {
      if (i + 2 >= encoded.length()) break;
      char h[3] = {encoded[i + 1], encoded[i + 2], 0};
      c = strtol(h, NULL, 16);
      i += 2;
    }
    if ((byte)c < 32 || c == 127 || strchr("<>&\"'\\", c)) continue;
    text[len++] = c;
  }
  if (len == 40) { // the last character may not be complete
    byte start = len;
    while (start > 0 && ((byte)text[start - 1] & 0xC0) == 0x80) start--;
    if (start > 0 && (byte)text[start - 1] >= 0xC0) {
      byte lead = text[start - 1];
      byte need = lead >= 0xF0 ? 4 : (lead >= 0xE0 ? 3 : 2);
      if (len - (start - 1) < need) len = start - 1;
    }
  }
  for (byte i = 0; i < 41; i++) EEPROM.update(addr + i, i < len ? text[i] : 0);
}

void printText(Print& out, int addr) {
  out.print('"');
  for (byte i = 0; i < 40; i++) {
    byte c = EEPROM.read(addr + i);
    if (c == 0 || c == 0xFF) break;
    out.write(c);
  }
  out.print('"');
}

void printSensor(Print& out, bool& first, byte bus, byte* address, const SensorValue& v, bool isDS2438) {
  if (!first) out.print(',');
  first = false;
  out.print(F("{\"bus\":")); out.print(bus + 1);
  out.print(F(",\"sn\":\"")); out.print(oneWireAddressToString(address));
  out.print(F("\",\"ok\":")); out.print(v.valid ? 1 : 0);
  out.print(F(",\"err\":")); out.print(v.errors);
  out.print(F(",\"temp\":")); out.print(v.temp, 2);
  if (isDS2438) {
    out.print(F(",\"vad\":")); out.print(v.vad, 2);
    out.print(F(",\"vsens\":")); out.print(v.vsens, 3);
  }
  out.print('}');
}

void sendStatus(BufferedClient& client) {
  client.println(F("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nCache-Control: no-store\r\nConnection: close\r\n"));
  client.print(F("{\"addr\":")); client.print(boardAddress);
  client.print(F(",\"ip\":\"")); client.print(Ethernet.localIP());
  client.print(F("\",\"gw\":\"")); client.print(Ethernet.gatewayIP());
  client.print(F("\",\"mac\":\""));
  for (byte i = 0; i < 6; i++) {
    if (mac[i] < 16) client.print('0');
    client.print(mac[i], HEX);
    if (i < 5) client.print(':');
  }
  client.print(F("\",\"ver\":\"")); client.print(F(fwVer));
  client.print(F("\",\"up\":")); client.print(millis() / 1000);
  client.print(F(",\"modbus\":")); client.print(EEPROM.read(EEPROM_MODBUSON) == 1 ? 1 : 0);
  client.print(F(",\"cycle\":")); client.print(oneWireCycle);
  client.print(F(",\"more\":[")); client.print(moreSensors[0] ? 1 : 0); client.print(','); client.print(moreSensors[1] ? 1 : 0);
  client.print(F("],\"desc\":")); printText(client, EEPROM_DESCRIPTION);
  client.print(F(",\"led\":["));
  for (byte i = 0; i < numOfLEDControllers; i++) {
    client.print(i ? F(",[") : F("["));
    for (byte j = 0; j < 5; j++) {
      if (j) client.print(',');
      client.print(Mb.MbData[rgbOutFirstByte + i * 5 + j]);
    }
    client.print(']');
  }
  client.print(F("],\"ao\":["));
  for (byte i = 0; i < numOfAnaOuts; i++) {
    if (i) client.print(',');
    client.print(Mb.MbData[anaOutFirstByte + i]);
  }
  client.print(F("],\"ledNames\":["));
  for (byte i = 0; i < numOfLEDControllers; i++) {
    if (i) client.print(',');
    printText(client, EEPROM_LED_NAMES + i * 41);
  }
  client.print(F("],\"aoNames\":["));
  for (byte i = 0; i < numOfAnaOuts; i++) {
    if (i) client.print(',');
    printText(client, EEPROM_AO_NAMES + i * 41);
  }
  client.print(F("],\"sensors\":["));
  bool first = true;
  for (byte b = 0; b < 2; b++) {
    for (byte i = 0; i < DS2438count[b]; i++) printSensor(client, first, b, sensors2438[b][i], values2438[b][i], true);
    for (byte i = 0; i < DS18B20count[b]; i++) printSensor(client, first, b, sensors18B20[b][i], values18B20[b][i], false);
  }
  client.print(F("],"));
  security.printStatus(client);
  client.print(',');
  debug.printStatus(client);
  client.println('}');
}

void handleWebCommand(BufferedClient& client, const String& request) {
  bool ok = false;
  String text;
  long n, v;
  if ((n = urlNumber(request, F("led"), 1, numOfLEDControllers)) > 0) {
    word* led = &Mb.MbData[rgbOutFirstByte + (n - 1) * 5];
    if (urlParam(request, F("rgb"), text) && text.length() == 6) {
      char* end;
      unsigned long rgb = strtoul(text.c_str(), &end, 16);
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
    if ((v = urlNumber(request, F("val"), 0, 255)) >= 0) { Mb.MbData[anaOutFirstByte + n - 1] = v; ok = true; }
  } else if ((n = urlNumber(request, F("test"), 1, numOfLEDControllers)) > 0) {
    testLed = n;
    testLedStart = millis();
    ok = true;
  } else if ((n = urlNumber(request, F("ledName"), 1, numOfLEDControllers)) > 0) {
    if ((ok = urlParam(request, F("name"), text))) saveText(EEPROM_LED_NAMES + (n - 1) * 41, text);
  } else if ((n = urlNumber(request, F("aoName"), 1, numOfAnaOuts)) > 0) {
    if ((ok = urlParam(request, F("name"), text))) saveText(EEPROM_AO_NAMES + (n - 1) * 41, text);
  } else if ((v = urlNumber(request, F("modbus"), 0, 1)) >= 0) {
    EEPROM.update(EEPROM_MODBUSON, v);
    ok = true;
  } else if ((v = urlNumber(request, F("oneWireCycle"), oneWireCycleMin, oneWireCycleMax)) > 0) {
    oneWireCycle = v;
    EEPROM.put(EEPROM_1WIRECYCLE, oneWireCycle);
    oneWireTimer.sleep(oneWireCycle);
    ok = true;
  } else if (urlParam(request, F("desc"), text)) {
    saveText(EEPROM_DESCRIPTION, text);
    ok = true;
  }
  client.println(ok ? F("HTTP/1.1 200 OK") : F("HTTP/1.1 400 Bad Request"));
  client.println(F("Content-Type: text/plain\r\nConnection: close\r\n"));
  client.println(ok ? F("OK") : F("Wrong parameter or value."));
}

void handleWebServer() {
  EthernetClient ethClient = server.available();
  if (!ethClient) return;
  BufferedClient client(ethClient);
  String request;
  if (security.readRequest(client, request) && security.authorize(client, request)) {
    if (debug.handleRequest(client, request) || update.handleRequest(client, request)) {
      // done
    } else if (request.startsWith(F("GET /status "))) {
      sendStatus(client);
    } else if (request.startsWith(F("GET /command?"))) {
      handleWebCommand(client, request);
    } else if (request.startsWith(F("GET /reboot"))) {
      client.println(F("HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nConnection: close\r\n\r\nRebooting"));
      client.stop();
      delay(100);
      debug.restart();
      resetFunc();
    } else if (request.startsWith(F("GET / "))) {
      client.println(F("HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=UTF-8\r\nCache-Control: no-store\r\nConnection: close\r\n"));
      client.print((const __FlashStringHelper*)pageHead);
      security.printScript(client);
      client.print((const __FlashStringHelper*)pageScript);
      security.printSection(client);
      client.print((const __FlashStringHelper*)pageBody);
    } else {
      client.println(F("HTTP/1.1 404 Not Found\r\nContent-Type: text/plain\r\nConnection: close\r\n\r\n404 Not Found"));
    }
  }
  client.stop();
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

    if (!rtuOn && receiveRS485(cmd)) return true;
    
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
    String cmd;
    if (!receivePacket(&cmd)) return;
    digitalWrite(ledPins[1],HIGH);
    bool paused = debug.paused() && !commandFromWeb;
    bool restart = false;
    if (paused) debug.commandBegin();
    bool known = executeCommand(cmd, &restart);
    if (paused) debug.commandEnd();
    debug.log(commandFromWeb && known ? LOG_TEST : !known ? LOG_UNKNOWN : paused ? LOG_PAUSED : LOG_DONE, commandIP, cmd.c_str(), cmd.length());
    digitalWrite(ledPins[1],LOW);
    if (restart && !paused) {
        dbgln("Reset command received");
        debug.restart();
        resetFunc();
    }
}

// Executes a command without the module name, returns false if it is not known
bool executeCommand(const String& cmd, bool* restart) {
    bool known = false;
        if (cmd.startsWith(ledStr)) {
            String ledControllerStr = cmd.substring(0,ledStr.length() + 2);
            ledControllerStr.trim();
            for (int i = 0; i < numOfLEDControllers; i++) {
               if (ledControllerStr == ledCommand[i]) {
                String ledCmdStr = cmd.substring(ledStr.length() + 2, ledStr.length() + 6);
                ledCmdStr.trim();
                if (ledCmdStr == ledCmdsStr[0]) {   // rgb command
                  String ledRGBValue = cmd.substring(ledStr.length() + 6, ledStr.length() + 16);
                  ledRGBValue.trim();
                  byte blue = ledRGBValue.toInt() / 1000000;
                  byte green = (ledRGBValue.toInt() % 1000000) / 1000;
                  byte red = (ledRGBValue.toInt() % 1000000) % 1000;  
                  Mb.MbData[rgbOutFirstByte + i * 5] = red;
                  Mb.MbData[rgbOutFirstByte + i * 5 + 1] = green;
                  Mb.MbData[rgbOutFirstByte + i * 5 + 2] = blue;
                  known = true;
                  dbgln("Writing to LED output " + String(i + 1) + " RGB value " + String(red) + " " + String(green) + " " + String(blue));
                 } else if (ledCmdStr == ledCmdsStr[1]) {  // dim command
                  // value = rest of the command (same parsing as blk)
                  String ledDimVal = cmd.substring(ledStr.length() + 6);
                  ledDimVal.trim();
                  Mb.MbData[rgbOutFirstByte + i * 5 + 3] = constrain(ledDimVal.toInt(), 0, 255);
                  known = true;
                  dbgln("Writing to LED output " + String(i + 1) + " DIM value " + String(Mb.MbData[rgbOutFirstByte + i * 5 + 3]));
                } else if (ledCmdStr == ledCmdsStr[2]) {  // blink command
                  // value = rest of the command: the fixed end index cut the 4th digit on led10 - led16 ("led12 blk 1000" set 100 ms)
                  String ledBlkVal = cmd.substring(ledStr.length() + 6);
                  ledBlkVal.trim();
                  Mb.MbData[rgbOutFirstByte + i * 5 + 4] = constrain(ledBlkVal.toInt(), 0, 9999);
                  known = true;
                  dbgln("Writing to LED output " + String(i + 1) + " BLINK cycle value " + String(Mb.MbData[rgbOutFirstByte + i * 5 + 4]) + " ms");
                } 
               } 
            }
        } else if (cmd.startsWith(anaOutStr)) {
            String anaOutValue = cmd.substring(anaOutStr.length() + 2);
            anaOutValue.trim();
            for (int i = 0; i < numOfAnaOuts; i++) {
                String anaOutCmd = cmd.substring(0,anaOutStr.length() + 2);
                anaOutCmd.trim();
                if (anaOutCmd == anaOutCommand[i]) {
                    Mb.MbData[anaOutFirstByte + i] = constrain(anaOutValue.toInt(), 0, 255);
                    known = true;
                    dbgln("Writing to analog output " + String(i+1) + " value " + String(anaOutValue.toInt()));
                } 
            }
        } else if (cmd == rstStr) {
            // documented in the header but was not implemented (same as FW 2.1)
            *restart = true;
            known = true;
        }
    return known;
}
