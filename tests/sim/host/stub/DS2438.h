// Copyright (C) 2026-2027  Ondřej Hala
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "OneWire.h"
#define DS2438_CHA 0
#define DS2438_CHB 1
struct DS2438{DS2438(OneWire*){}void begin(){}void update(uint8_t*){}bool isError(){return false;}bool isSilent(){return false;}double getTemperature(){return -5.44;}float getVoltage(int c){return c?0.123f:2.5f;}};
