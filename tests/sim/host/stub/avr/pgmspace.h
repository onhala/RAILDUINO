// Copyright (C) 2026-2027  Ondřej Hala
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string.h>
#include <stdint.h>
#define PROGMEM
#define PGM_P const char*
#define PSTR(s) (s)
#define pgm_read_byte(p) (*(const uint8_t*)(p))
#define strncpy_P strncpy
#define strcpy_P strcpy
#define strlen_P strlen
#define strcmp_P strcmp

#define pgm_read_dword(p) (*(const uint32_t*)(p))
#define pgm_read_word(p) (*(const uint16_t*)(p))
#define strncmp_P strncmp
#define strncasecmp_P strncasecmp
#define memcpy_P memcpy

extern unsigned char g_flash[0x40000];
#include <type_traits>
static inline uint8_t pgm_read_byte_far(uint32_t a){if(a>=0x100000000ull)return 0;extern const char firmwareMarker[];if(a>=0x50000&&a<0x50100)return firmwareMarker[a-0x50000];if(a>=0x40000){abort();}return g_flash[a];}
#define pgm_get_far_address(x) 0x50000UL
