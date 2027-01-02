// Copyright (C) 2026-2027  Ondřej Hala
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <ctype.h>
#include <algorithm>
#include <deque>
#include <string>
#include <vector>
#include <map>
char* dtostrf(double v,signed char w,unsigned char p,char*b);
char* itoa(int,char*,int);char* utoa(unsigned,char*,int);char* ltoa(long,char*,int);char* ultoa(unsigned long,char*,int);
#include "WString.h"
typedef uint8_t byte; typedef uint16_t word; typedef bool boolean;
#define HIGH 1
#define LOW 0
#define INPUT 0
#define INPUT_PULLUP 2
#define OUTPUT 1
#define DEC 10
#define HEX 16
#define PI 3.1415926535897932384626433832795
#define FALLING 2
#define SERIAL_8N1 6
#define bitRead(v,b) (((v)>>(b))&1)
#define bitSet(v,b) ((v)|=(1UL<<(b)))
#define bitClear(v,b) ((v)&=~(1UL<<(b)))
#define bitWrite(v,b,x) ((x)?bitSet(v,b):bitClear(v,b))
#define constrain(a,l,h) ((a)<(l)?(l):((a)>(h)?(h):(a)))
#define noInterrupts()
#define interrupts()
#define digitalPinToInterrupt(p) (p)
inline volatile uint8_t g_mode[128]; // 0 = input
#define digitalPinToPort(p) (p)
#define digitalPinToBitMask(p) 1
#define portModeRegister(p) (&g_mode[p])
extern uint8_t MCUSR; extern uint32_t g_ms; extern int g_din[100]; extern int g_ain[100]; extern int g_out[100];
extern int g_tick;inline uint32_t millis(){if(++g_tick>40){g_tick=0;g_ms++;}return g_ms;}
inline void delay(uint32_t d){g_ms+=d;}
inline void pinMode(int,int){}
inline void digitalWrite(int p,int v){g_out[p]=v?255:0;}
inline void analogWrite(int p,int v){g_out[p]=(v==0)?0:(v==255?255:(v&0xff)|((v>>8)?0x10000:0));} // 0x10000 = value outside 8 bit
inline int digitalRead(int p){return g_din[p];}
inline int analogRead(int p){return g_ain[p];}
inline void attachInterrupt(int,void(*)(),int){} inline void detachInterrupt(int){}

#include "avr/pgmspace.h"
struct Print{virtual size_t write(uint8_t)=0;virtual size_t write(const uint8_t*b,size_t n){size_t k=0;while(n--)k+=write(*b++);return k;}size_t write(const char*b,size_t n){return write((const uint8_t*)b,n);}size_t write(const char*s){return write(s,strlen(s));}
 size_t print(const char*s){return write(s,strlen(s));}size_t print(const __FlashStringHelper*s){return print((const char*)s);}size_t print(const String&s){return write(s.c_str(),s.length());}size_t print(char c){return write((uint8_t)c);}
 size_t num(unsigned long v,int b){char t[80];ultoa(v,t,b);if(b==16)for(char*p=t;*p;p++)*p=toupper(*p);return print(t);}size_t snum(long v,int b){return v<0&&b==10?print('-')+num(-v,b):num(v,b);}
 size_t print(uint8_t v,int b=10){return num(v,b);}size_t print(int v,int b=10){return snum(v,b);}size_t print(int16_t v,int b=10){return snum(v,b);}size_t print(uint16_t v,int b=10){return num(v,b);}size_t print(unsigned v,int b=10){return num(v,b);}size_t print(long v,int b=10){return snum(v,b);}size_t print(unsigned long v,int b=10){return num(v,b);}size_t print(bool v){return num(v,10);}
 size_t print(double v,int d=2){char t[60];snprintf(t,60,"%.*f",d,v);return print(t);}
 struct IPA_;template<class T,class=decltype(((const T*)0)->a[0])>size_t print(const T&i){for(int q=0;q<4;q++){if(q)print('.');num(i.a[q],10);}return 1;}
 size_t println(){return print("\r\n");}template<class T>size_t println(const T&v){return print(v)+println();}size_t println(const char*s){return print(s)+println();}size_t println(double v,int d){return print(v,d)+println();}virtual void flush(){}};
struct IPAddress{uint8_t a[4]={0,0,0,0};IPAddress(){}IPAddress(const uint8_t*b){memcpy(a,b,4);}IPAddress(int b,int c,int d,int e){a[0]=b;a[1]=c;a[2]=d;a[3]=e;}uint8_t&operator[](int i){return a[i];}uint8_t operator[](int i)const{return a[i];}bool operator==(const IPAddress&o)const{return !memcmp(a,o.a,4);}bool operator!=(const IPAddress&o)const{return !(*this==o);}
 bool fromString(const String&s){return fromString(s.c_str());}bool fromString(const char*s){uint16_t acc=0;uint8_t dots=0;while(*s){char c=*s++;if(c>='0'&&c<='9'){acc=acc*10+(c-'0');if(acc>255)return false;}else if(c=='.'){if(dots==3)return false;a[dots++]=acc;acc=0;}else return false;}if(dots!=3)return false;a[3]=acc;return true;}};
extern std::string g_ser;
struct Ser:Print{void flush(){}size_t write(uint8_t)override{return 1;}using Print::write;void begin(long){}void begin(long,int){}void end(){}void setTimeout(int){}int available(){return g_ser.size();}int read(){if(g_ser.empty())return -1;int c=(uint8_t)g_ser[0];g_ser.erase(0,1);return c;}int peek(){return g_ser.empty()?-1:(uint8_t)g_ser[0];}String readStringUntil(char t){String s("");while(!g_ser.empty()){char c=read();if(c==t)break;s+=c;}return s;}};
extern std::string g_ser3;struct Ser3:Ser{int available(){return g_ser3.size();}int read(){if(g_ser3.empty())return -1;int c=(uint8_t)g_ser3[0];g_ser3.erase(0,1);return c;}};
typedef Ser3 HardwareSerial;extern Ser Serial;extern Ser3 Serial3;extern uint16_t TCNT1;extern "C" char*__brkval;extern char __heap_start;
inline uint32_t micros(){return g_ms*1000;}
#define cli()
#define sei()
#define SP ((size_t)&__heap_start)
inline void delayMicroseconds(int){}
#define lowByte(w) ((uint8_t)((w)&0xff))
#define highByte(w) ((uint8_t)((w)>>8))
#define isDigit isdigit
inline bool isHexadecimalDigit(int c) { return isxdigit(c); }
template<class A,class B>inline auto min(A a,B b)->decltype(a+b){return a<b?a:b;}
template<class A,class B>inline auto max(A a,B b)->decltype(a+b){return a>b?a:b;}

// A/D converter
static uint8_t ADCSRA,ADCSRB,ADMUX;static uint16_t ADC=225;
#ifndef ISR
static uint8_t OCR0B,TIMSK0;
#define OCIE0B 2
#define ISR(v) void v()
#define snprintf_P snprintf
#endif
#define ADSC 6
#define MUX5 3
#define REFS0 6
#ifndef _BV
#define _BV(b) (1<<(b))
#endif
#undef bit_is_set
#define bit_is_set(r,b) 0
#define eeprom_is_ready() 1
#define strstr_P strstr
