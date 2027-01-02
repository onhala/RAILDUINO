// Copyright (C) 2026-2027  Ondřej Hala
// SPDX-License-Identifier: GPL-3.0-or-later
#include "RailduinoDebug.h"

extern char* __brkval;
extern char __heap_start;
struct FreeBlock { size_t size; struct FreeBlock* next; };
extern struct FreeBlock* __flp;   // list of free blocks of malloc()

// Survives a restart by the watchdog (not a power failure)
struct Trace {
  unsigned long magic;
  unsigned long uptime;
  unsigned int restarts;
  byte stage;
  byte wanted;
  byte presses;   // resets by the button in a row
  volatile word low; // the lowest supply of the processor in a failure, a raw measurement (higher = lower supply), 0 = none
  unsigned long looped; // millis() of the last pass of loop(), 0 = still in setup(), the watchdog is off there
};
static Trace trace __attribute__((section(".noinit")));
#define TRACE_MAGIC 0x52414C45UL

#define PRESS_WINDOW 10  // s, the next press of the button must come within this time after the start

// The bootloader clears the reason of the reset, so it is found out from RAM before the variables are erased.
// The watchdog comes 8 s after the last pass of loop(), the reset button (or DTR of USB) while the program is running.
// A jump to address 0 leaves the timer of millis() on. After an uncertain reset the button is not reported.
extern volatile unsigned long timer0_millis;
void resetReason(void) __attribute__((naked, used, section(".init3")));
void resetReason(void) {
  GPIOR0 = !TIMSK0 && (!trace.looped || timer0_millis - trace.looped < 6000);
}

#define STACK_FILL 0xC5
// Fills free RAM before setup(), overwritten bytes then show the highest memory use since start
void fillFreeRam(void) __attribute__((naked, used, section(".init3")));
void fillFreeRam(void) {
  asm volatile(
    "ldi r30, lo8(__heap_start)\n ldi r31, hi8(__heap_start)\n"
    "ldi r24, 0xC5\n"
    "1: st Z+, r24\n"
    "in r26, __SP_L__\n in r27, __SP_H__\n"
    "cp r30, r26\n cpc r31, r27\n brlo 1b\n");
}

static char* heapEnd() { return __brkval ? __brkval : &__heap_start; }

// Lowest number of free bytes between the heap and the stack since start
static unsigned int minFreeRam() {
  char* p = heapEnd();
  unsigned int best = 0, run = 0;
  // The heap may have been larger before, so the longest untouched area is taken
  for (; p < (char*)SP; p++) {
    if ((byte)*p == STACK_FILL) { if (++run > best) best = run; } else run = 0;
  }
  return best;
}

static const char stageNames[] PROGMEM = "setup\0web\0modbus\0dhcp\0ping\0rs485\0inputs\0commands\0onewire\0outputs\0idle\0restart\0";
static void printStage(Print& out, byte s) {
  const char* p = stageNames;
  while (s-- && pgm_read_byte(p)) p += strlen_P(p) + 1;
  out.print((const __FlashStringHelper*)p);
}

void ModuleDebug::begin(word* r, word* s, byte count) {
  regs = r;
  shadow = s;
  regCount = count;
  pauseMs = 0;
  testCommand[0] = 0;
  head = used = 0;
  firstSeq = nextSeq = 1;
  maxLoop = longStageMs = 0;
  memset(stageMax, 0, sizeof(stageMax));
  loops = loopsPerSecond = 0;
  loopStart = 0;
  lastKnown = trace.magic == TRACE_MAGIC;
  if (lastKnown) {
    lastStage = trace.stage;
    lastUptime = trace.uptime;
    lastWanted = trace.wanted;
    restarts = trace.restarts + 1;
    lastButton = !lastWanted && GPIOR0;
  } else {
    restarts = 0;
    lastButton = false;
  }
  trace.presses = lastButton ? trace.presses + 1 : 0;
  trace.magic = TRACE_MAGIC;
  trace.uptime = 0;
  trace.restarts = restarts;
  trace.stage = ST_SETUP;
  trace.wanted = 0;
  trace.looped = 0;
  if (!lastKnown) event(F("start after power on"));
  else if (lastWanted) event(F("start after requested restart"));
  else if (lastButton) event(F("start after reset button"));
  else event(F("start after unexpected restart"));
}

bool ModuleDebug::pressed(byte count) {
  if (trace.presses < count) return false;
  trace.presses = 0;
  return true;
}

void ModuleDebug::lowSupply(word raw) { if (!raw || raw > trace.low) trace.low = raw; }

// RAM survives a short failure of the supply and the start then looks like the reset button. Call right after begin()
word ModuleDebug::checkSupply() {
  word low = lastKnown && trace.low < 1024 ? trace.low : 0;
  if (low && lastButton) {
    lastKnown = lastButton = false; // reported as power on
    restarts = trace.restarts = 0;
    trace.presses = 0;
    event(F("it was a short power failure, not the button"));
  }
  trace.low = 0;
  return low;
}

word ModuleDebug::lowestSupply() { noInterrupts(); word low = trace.low; interrupts(); return low; }

void ModuleDebug::restart() {
  cli(); // the sketch jumps to address 0, a running interrupt must not touch variables which are being initialized
  trace.wanted = 1;
  trace.stage = ST_RESTART;
}

void ModuleDebug::stage(byte s) {
  unsigned long now = millis();
  unsigned long took = now - stageStart;
  if (loopStart && trace.stage <= ST_IDLE && took > stageMax[trace.stage]) stageMax[trace.stage] = took > 65535 ? 65535 : took;
  if (loopStart && took > longStageMs) {
    longStageMs = took > 65535 ? 65535 : took;
    longStage = trace.stage;
  }
  stageStart = now;
  trace.stage = s;
}

void ModuleDebug::loop() {
  stage(ST_IDLE);
  unsigned long now = millis();
  if (loopStart) {
    unsigned long took = now - loopStart;
    if (took > maxLoop) maxLoop = took > 65535 ? 65535 : took;
  }
  trace.looped = loopStart = now ? now : 1;
  loops++;
  if (now - secondStart >= 1000) {
    loopsPerSecond = loops * 1000 / (now - secondStart);
    secondStart = now;
    loops = 0;
    trace.uptime = now / 1000;
    if (trace.uptime >= PRESS_WINDOW) trace.presses = 0;
  }
  if (pauseMs && now - pauseStart >= pauseMs) endPause(F("pause is over, commands are executed again"));
}

// ---------------------------------------------------------------- pause
void ModuleDebug::swap() {
  for (byte i = 0; i < regCount; i++) {
    word w = regs[i];
    regs[i] = shadow[i];
    shadow[i] = w;
  }
}

void ModuleDebug::commandBegin() { if (pauseMs) swap(); }
void ModuleDebug::commandEnd() { if (pauseMs) swap(); }

void ModuleDebug::endPause(const __FlashStringHelper* text) {
  if (!pauseMs) return;
  memcpy(regs, shadow, regCount * sizeof(word));
  pauseMs = 0;
  event(text);
}

bool ModuleDebug::takeTestCommand(String* cmd) {
  if (!testCommand[0]) return false;
  *cmd = testCommand;
  testCommand[0] = 0;
  return true;
}

// ---------------------------------------------------------------- log
// One message: length of the whole record, type, time (4), IP (4), length of the message, text
#define REC_HEAD 11

byte ModuleDebug::peek(unsigned int offset) {
  offset += head;
  if (offset >= DEBUG_LOG_SIZE) offset -= DEBUG_LOG_SIZE;
  return ring[offset];
}

void ModuleDebug::push(const void* data, byte len) {
  const byte* d = (const byte*)data;
  while (len--) {
    unsigned int to = head + used;
    if (to >= DEBUG_LOG_SIZE) to -= DEBUG_LOG_SIZE;
    ring[to] = *d++;
    used++;
  }
}

void ModuleDebug::log(byte type, IPAddress ip, const char* text, unsigned int len) {
  byte cut = len > DEBUG_TEXT_MAX ? DEBUG_TEXT_MAX : len;
  byte size = REC_HEAD + cut;
  while (used + size > DEBUG_LOG_SIZE) { // throw away the oldest ones
    byte oldest = peek(0);
    head = (head + oldest) % DEBUG_LOG_SIZE;
    used -= oldest;
    firstSeq++;
  }
  unsigned long now = millis();
  byte rec[REC_HEAD] = {size, type, (byte)now, (byte)(now >> 8), (byte)(now >> 16), (byte)(now >> 24),
                        ip[0], ip[1], ip[2], ip[3], (byte)(len > 255 ? 255 : len)};
  push(rec, REC_HEAD);
  push(text, cut);
  nextSeq++;
}

void ModuleDebug::event(const __FlashStringHelper* text) {
  char buf[DEBUG_TEXT_MAX + 1];
  strncpy_P(buf, (PGM_P)text, DEBUG_TEXT_MAX);
  buf[DEBUG_TEXT_MAX] = 0;
  log(LOG_EVENT, IPAddress(0, 0, 0, 0), buf, strlen(buf));
}

static void jsonHead(Print& client) {
  client.println(F("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nCache-Control: no-store\r\nConnection: close\r\n"));
}

// {"now":ms,"first":N,"next":N,"rows":[[type,time,"ip",length,"text",number],...]}
unsigned long ModuleDebug::logHead(Print& client, unsigned long since) {
  jsonHead(client);
  client.print(F("{\"now\":")); client.print(millis());
  client.print(F(",\"first\":")); client.print(firstSeq);
  client.print(F(",\"next\":")); client.print(nextSeq);
  client.print(F(",\"rows\":["));
  return since < firstSeq ? firstSeq : since;
}

// Row number seq, or the oldest one if it was thrown away meanwhile. Returns the number of the next row.
unsigned long ModuleDebug::logRow(Print& client, unsigned long seq, bool comma) {
  if (seq < firstSeq) seq = firstSeq;
  unsigned int pos = 0;
  for (unsigned long n = firstSeq; n < seq; n++) pos += peek(pos);
  byte size = peek(pos);
  if (comma) client.print(',');
  unsigned long t = 0;
  for (byte i = 0; i < 4; i++) t |= (unsigned long)peek(pos + 2 + i) << (8 * i);
  client.print('['); client.print(peek(pos + 1));
  client.print(','); client.print(t);
  client.print(F(",\""));
  for (byte i = 0; i < 4; i++) { if (i) client.print('.'); client.print(peek(pos + 6 + i)); }
  client.print(F("\",")); client.print(peek(pos + 10));
  client.print(F(",\""));
  for (byte i = REC_HEAD; i < size; i++) {
    byte c = peek(pos + i);
    if (c < 32 || c > 126 || c == '"' || c == '\\') {
      client.print(F("\\u00"));
      if (c < 16) client.print('0');
      client.print(c, HEX);
    } else client.write(c);
  }
  client.print(F("\",")); client.print(seq); client.print(']');
  return seq + 1;
}

void ModuleDebug::printLog(BufferedClient& client, unsigned long since) {
  unsigned long seq = logHead(client, since);
  for (bool comma = false; seq < nextSeq; comma = true) seq = logRow(client, seq, comma);
  client.println(F("]}"));
}

// ---------------------------------------------------------------- health
void ModuleDebug::printStatus(Print& out) {
  out.print(F("\"pause\":"));
  out.print(pauseMs ? (pauseMs - (millis() - pauseStart)) / 1000 + 1 : 0);
}

// Without the final bracket, the sketch may add its own values
void ModuleDebug::healthHead(Print& client) {
  size_t freeInHeap = 0, largest = 0;
  byte blocks = 0;
  for (struct FreeBlock* f = __flp; f; f = f->next) {
    freeInHeap += f->size + 2;
    if (f->size > largest) largest = f->size;
    blocks++;
  }
  jsonHead(client);
  client.print(F("{\"up\":")); client.print(millis() / 1000);
  client.print(F(",\"heap\":")); client.print((unsigned int)(heapEnd() - &__heap_start));
  client.print(F(",\"heapFree\":")); client.print(freeInHeap);
  client.print(F(",\"heapBlocks\":")); client.print(blocks);
  client.print(F(",\"heapLargest\":")); client.print(largest);
  client.print(F(",\"free\":")); client.print((unsigned int)((char*)SP - heapEnd()));
  client.print(F(",\"minFree\":")); client.print(minFreeRam());
  client.print(F(",\"loops\":")); client.print(loopsPerSecond);
  client.print(F(",\"maxLoop\":")); client.print(maxLoop);
  client.print(F(",\"longStage\":\"")); printStage(client, longStage);
  client.print(F("\",\"longStageMs\":")); client.print(longStageMs);
  client.print(F(",\"restarts\":")); client.print(restarts);
  client.print(F(",\"last\":\""));
  if (!lastKnown) client.print(F("power on"));
  else if (lastWanted) client.print(F("requested restart"));
  else if (lastButton) client.print(F("reset button"));
  else {
    client.print(F("unexpected restart after ")); client.print(lastUptime);
    client.print(F(" s in part ")); printStage(client, lastStage);
  }
  client.print(F("\","));
  printStatus(client);
}

void ModuleDebug::healthStages(Print& client) {
  client.print(F(",\"stages\":{"));
  for (byte i = ST_WEB; i <= ST_IDLE; i++) {
    client.print(i == ST_WEB ? F("\"") : F(",\"")); printStage(client, i);
    client.print(F("\":")); client.print(stageMax[i]);
  }
  client.print('}');
}

void ModuleDebug::clearMax() {
  maxLoop = longStageMs = 0;
  memset(stageMax, 0, sizeof(stageMax));
  loopStart = 0; // this pass does not count
}

void ModuleDebug::printHealth(BufferedClient& client) {
  healthHead(client);
  healthStages(client);
  client.println('}');
}

static const char debugPage[] PROGMEM = R"=====(<!DOCTYPE HTML><html><head><meta charset="UTF-8"><meta name="viewport" content="width=device-width"><title>Railduino Debug</title><style>
body{font-family:Arial,sans-serif;font-size:14px;margin:10px}h2,h3{color:#444;margin:8px 0}.box{border:1px solid #ccc;border-radius:8px;background:#f8f9fa;padding:8px 12px;margin-bottom:10px}
#pause.on{background:#b00;color:#fff}input,select{font-size:14px;padding:3px}#wrap{height:60vh;overflow:auto;border:1px solid #ccc}
table{border-collapse:collapse;width:100%;font:13px monospace}th{position:sticky;top:0;background:#ddd;text-align:left}td,th{padding:2px 8px;white-space:pre}
.t0{background:#e4ffe4}.t1{background:#fff3c4}.t2{background:#ffd0d0}.t3{color:#888}.t4{background:#ffc890}.t5{background:#e4f0ff}.t6{background:#eee;font-style:italic}.t7{background:#ead8ff}
</style></head><body><h2>Railduino Debug <input type="button" value="Back" onclick="location.href='/'"></h2>
<div class="box" id="pause"><span id="ptext"></span> <select id="pmin"><option>5</option><option>15</option><option>60</option></select> min
<input type="button" value="Pause Miniserver" onclick="pause()"> <input type="button" value="Resume" onclick="act('/pause?min=0')"></div>
<div class="box">Test command <input id="tc" maxlength="40" placeholder="ro1 on" onkeydown="if(event.key=='Enter')test()"> <input type="button" value="Run" onclick="test()"> <span id="health"></span></div>
<div class="box">Show <select id="kind" onchange="draw()"><option value="">all</option><option value="r">received</option><option value="5">sent</option><option value="p">problems</option><option value="6">events</option></select>
Text <input id="flt" oninput="draw()" placeholder="di2 or 192.168.1.10"> <input type="button" id="stop" value="Stop" onclick="run=!run;this.value=run?'Stop':'Start'">
<input type="button" value="Clear" onclick="rows=[];draw()"> <input type="button" value="Save CSV" onclick="save()"> <span id="cnt"></span></div>
<div id="wrap"><table><thead><tr><th>No.</th><th>Time</th><th>Source</th><th>Destination</th><th>Length</th><th>Data</th><th>Meaning</th></tr></thead><tbody id="log"></tbody></table></div>
<script>
const $=i=>document.getElementById(i),H={headers:{'X-Railduino':'1'}},T=['executed','held (pause)','REJECTED - wrong address','for another module','UNKNOWN command','sent','event','test command'];
let rows=[],since=0,run=true,lost=0,up=0,busy=false;
function act(u){return fetch(u,H).then(r=>r.text().then(t=>{if(!r.ok)alert(t);poll();}));}
function pause(){if(confirm('Commands from the Miniserver will not be executed: alarms, pumps, valves and blinds will not react. Continue?'))act('/pause?min='+$('pmin').value);}
function test(){let v=$('tc').value.trim();if(v)act('/test?c='+encodeURIComponent(v));}
function mean(r){let t=r[4],m,p=t.replace(/^rail\d+ /,'');if(r[0]==6)return '';let s=T[r[0]]+': ';
if(m=p.match(/^di(\d+) (\d+)$/))s+='input '+m[1]+(m[2]=='1'?' ON':m[2]=='0'?' OFF':' count '+m[2]);
else if(m=p.match(/^ro(\d+) (on|off)$/))s+='relay '+m[1]+' '+m[2].toUpperCase();else if(m=p.match(/^([hl])o(\d+)(_pwm)? (\S+)$/))s+=(m[1]=='h'?'high':'low')+'-side switch '+m[2]+' '+m[4];
else if(m=p.match(/^ao(\d+) (\S+)$/))s+='analog output '+m[1]+' = '+(m[2]/25.5).toFixed(1)+' V';else if(m=p.match(/^ai(\d+) (\S+)$/))s+='analog input '+m[1]+' = '+(m[2]/102.4).toFixed(1)+' V';
else if(m=p.match(/^1w\d? (\S+) (\S+)( \S+ \S+)?$/))s+='sensor '+m[2]+' °C';else if(m=p.match(/^led(\d+) rgb (\d+)$/)){let v=+m[2];s+='LED '+m[1]+' R'+v%1000+' G'+Math.floor(v/1000)%1000+' B'+Math.floor(v/1e6);}
else if(m=p.match(/^led(\d+) (dim|blk) (\S+)$/))s+='LED '+m[1]+(m[2]=='dim'?' brightness ':' breathing ms ')+m[3];else if(p=='rst')s+='restart';else s=s.slice(0,-2);return s;}
function show(r){let k=$('kind').value,f=$('flt').value.toLowerCase();if(k=='r'&&!(r[0]<5||r[0]==7))return false;if(k=='p'&&![1,2,4].includes(r[0]))return false;if(k>='0'&&k<='9'&&r[0]!=k)return false;
return !f||(r[4]+' '+r[2]).toLowerCase().includes(f);}
function cols(r){let d=new Date(r[1]),z=(n,l)=>String(n).padStart(l,'0'),o=r[0]==5,e=r[0]==6;
return [r[5],z(d.getHours(),2)+':'+z(d.getMinutes(),2)+':'+z(d.getSeconds(),2)+'.'+z(d.getMilliseconds(),3),e?'':o?'module':r[0]==7?'web':r[2]=='0.0.0.0'?'RS485':r[2],e?'':o?'broadcast':'module',e?'':r[3],r[4]+(r[3]>r[4].length&&!e?'...':''),mean(r)];}
function line(r){let e=document.createElement('tr');e.className='t'+r[0];cols(r).forEach(c=>{let d=document.createElement('td');d.textContent=c;e.appendChild(d);});return e;}
function draw(){let b=$('log');b.textContent='';rows.filter(show).forEach(r=>b.appendChild(line(r)));$('wrap').scrollTop=1e9;count();}
function count(){$('cnt').textContent=rows.length+' messages'+(lost?', '+lost+' missed':'');}
function poll(){if(busy||!run)return Promise.resolve();busy=true;return fetch('/log?since='+since).then(r=>r.json()).then(d=>{
if(d.next<since){since=0;rows.push([6,Date.now(),'',0,'module was restarted',0]);}
let base=Date.now()-d.now,n=Math.max(since,d.first),w=$('wrap'),end=w.scrollTop+w.clientHeight>w.scrollHeight-30;if(since&&d.first>since)lost+=d.first-since;
d.rows.forEach(r=>{r[1]+=base;r[5]=n++;rows.push(r);if(show(r))$('log').appendChild(line(r));});since=d.next;
if(rows.length>5000){rows=rows.slice(-4000);draw();}if(d.rows.length&&end)w.scrollTop=1e9;count();}).catch(()=>{$('cnt').textContent='no connection';}).finally(()=>{busy=false;});}
function health(){fetch('/health').then(r=>r.json()).then(d=>{$('pause').className='box'+(d.pause?' on':'');
$('ptext').textContent=d.pause?'Miniserver is PAUSED, '+Math.floor(d.pause/60)+' min '+d.pause%60+' s left':'Commands from the Miniserver are executed';
$('health').textContent='| free RAM '+d.free+' B, lowest '+d.minFree+' B | heap '+d.heap+' B, holes '+d.heapFree+' B in '+d.heapBlocks+' | '+d.loops+' loops/s, longest '+d.maxLoop+' ms ('+d.longStage+' '+d.longStageMs+' ms) | restarts '+d.restarts+', last start: '+d.last;}).catch(()=>{});}
function save(){let q=c=>'"'+String(c).replace(/"/g,'""')+'"',a=document.createElement('a');
a.href=URL.createObjectURL(new Blob(['\ufeffNo.;Time;Source;Destination;Length;Data;Meaning\n'+rows.filter(show).map(r=>cols(r).map(q).join(';')).join('\n')],{type:'text/csv'}));a.download='railduino-log.csv';a.click();}
poll();health();setInterval(poll,1000);setInterval(health,5000);
</script></body></html>
)=====";

// ---------------------------------------------------------------- HTTP
static void textReply(Print& client, bool ok, const __FlashStringHelper* text) {
  client.println(ok ? F("HTTP/1.1 200 OK\r\nX-Code: ok") : F("HTTP/1.1 400 Bad Request\r\nX-Code: badValue"));
  client.println(F("Content-Type: text/plain\r\nCache-Control: no-store\r\nConnection: close\r\n"));
  client.println(text);
}

bool ModuleDebug::handleCommand(Print& client, const String& request) {
  if (request.startsWith(F("GET /pause?min="))) {
    const char* end;
    unsigned long minutes = readNumber(request.c_str() + 15, 10, &end);
    if (end == request.c_str() + 15 || *end != ' ' || minutes > DEBUG_PAUSE_MAX) {
      textReply(client, false, F("Wrong time, 0-60 minutes."));
    } else if (minutes == 0) {
      endPause(F("pause ended by user, commands are executed again"));
      textReply(client, true, F("OK"));
    } else {
      if (!pauseMs) {
        memcpy(shadow, regs, regCount * sizeof(word));
        event(F("Miniserver paused by user"));
      }
      pauseStart = millis();
      pauseMs = minutes * 60000UL;
      textReply(client, true, F("OK"));
    }
  } else if (request.startsWith(F("GET /test?c="))) {
    byte n = 0;
    const char* p = request.c_str() + 12;
    for (; *p && *p != ' ' && n < sizeof(testCommand) - 1; p++) {
      char c = *p;
      if (c == '%' && isxdigit(p[1]) && isxdigit(p[2])) {
        char h[3] = {p[1], p[2], 0};
        c = readNumber(h, 16);
        p += 2;
      } else if (c == '+') c = ' ';
      if (c >= 32 && c < 127) testCommand[n++] = c;
    }
    testCommand[n] = 0;
    textReply(client, n > 0, n > 0 ? F("OK") : F("Empty command."));
  } else {
    return false;
  }
  return true;
}

bool ModuleDebug::handleRequest(BufferedClient& client, const String& request) {
  if (request.startsWith(F("GET /log?since="))) {
    printLog(client, readNumber(request.c_str() + 15, 10));
  } else if (request.startsWith(F("GET /health "))) {
    printHealth(client);
  } else if (request.startsWith(F("GET /debug "))) {
    client.println(F("HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=UTF-8\r\nCache-Control: no-store\r\nConnection: close\r\n"));
    client.print((const __FlashStringHelper*)debugPage);
  } else {
    return handleCommand(client, request);
  }
  return true;
}
