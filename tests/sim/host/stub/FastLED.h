// Copyright (C) 2026-2027  Ondřej Hala
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Arduino.h"
inline uint8_t scale8(uint8_t i,uint8_t s){return ((uint16_t)i*(1+(uint16_t)s))>>8;}
inline uint8_t dim8_video(uint8_t x){return ((x*x)>>8)+(x?1:0);}
inline uint8_t ease(uint8_t i){uint8_t ii=scale8(i,i),iii=scale8(ii,i);uint16_t r=3*ii-2*iii;return r>255?255:r;}
inline uint8_t cubicwave8(uint8_t x){if(x&0x80)x=255-x;return ease(x<<1);}
