// Copyright (C) 2026-2027  Ondřej Hala
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string.h>
extern unsigned char g_ee[4096];
struct EE{int length(){return 4096;}void write(int a,uint8_t v){put(a,v);}uint8_t read(int a){uint8_t v;get(a,v);return v;}void update(int a,uint8_t v){put(a,v);}template<class T>T&get(int a,T&t){if(a<0||a+sizeof(T)>4096)abort();memcpy((void*)&t,g_ee+a,sizeof(T));return t;}template<class T>const T&put(int a,const T&t){if(a<0||a+sizeof(T)>4096)abort();memcpy(g_ee+a,(const void*)&t,sizeof(T));return t;}};extern EE EEPROM;
