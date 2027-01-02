// Copyright (C) 2026-2027  Ondřej Hala
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Arduino.h"
extern int g_led[100][3];
inline void sendLed(uint8_t pin,uint8_t r,uint8_t g,uint8_t b){g_led[pin][0]=r;g_led[pin][1]=g;g_led[pin][2]=b;}
