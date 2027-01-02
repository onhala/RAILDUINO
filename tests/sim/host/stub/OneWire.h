// Copyright (C) 2026-2027  Ondřej Hala
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Arduino.h"
typedef std::vector<uint8_t> Rom;
extern std::map<int,std::vector<Rom>> g_ow;   // pin -> sensors
struct OneWire{void reset_search(){}int pin;size_t idx=0;int rd=0;OneWire(int p):pin(p){}
 bool search(uint8_t*a){auto&v=g_ow[pin];if(idx>=v.size()){idx=0;return false;}memcpy(a,v[idx++].data(),8);return true;}
 int reset(){rd=0;return 1;}void select(uint8_t*){}void write(int,int=0){}
 static uint8_t crc8(const uint8_t*p,int n){uint8_t c=0;while(n--){uint8_t b=*p++;for(int i=8;i;i--){uint8_t m=(c^b)&1;c>>=1;if(m)c^=0x8C;b>>=1;}}return c;}
 int read(){static uint8_t s[9]={0x97,0x01,0,0,0x5f,0xff,0x0c,0x10,0};s[8]=crc8(s,8);return s[rd++%9];}};   // 25.4375
