#!/usr/bin/env python3
# Copyright (C) 2026-2027  Ondřej Hala
# SPDX-License-Identifier: GPL-3.0-or-later
"""Přeloží oba firmwary pro počítač a posílá jim náhodné vstupy.  Volá se přes run.py fuzz <kroků> <semínko>
Kontroluje chyby paměti (ASan, UBSan) a že bez platného hesla se nic nezmění a nic neprozradí."""
import os, re, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.abspath(os.path.join(HERE, '../../..')); OUT = os.path.join(HERE, '../out'); GEN = os.path.join(OUT, 'fuzz'); LIB = os.path.join(ROOT, 'FW/LIBS')


def avr_types(s):  # na počítači mají int a long jinou velikost
    s = re.sub(r'^#line.*$', '', s.replace('\r', ''), flags=re.M)
    for a, b in ((r'\bunsigned long\b', 'uint32_t'), (r'\bunsigned int\b', 'uint16_t'), (r'\blong\b', 'int32_t'), (r'\bint\b', 'int16_t'), (r'__attribute__\(\(section\("[^"]*"\)\)\)', ''), (r'#include <Arduino.h>', '#include "Arduino.h"')): s = re.sub(a, b, s)
    return s


def lib(n):
    for e in ('h', 'cpp'):
        s = avr_types(open(os.path.join(LIB, n + '.' + e), newline='').read())
        if n.endswith('RailduinoDebug') and e == 'cpp':
            s = re.sub(r'#define STACK_FILL.*?static char\* heapEnd', '#define STACK_FILL 0xC5\nstatic char* heapEnd', s, flags=re.S)
            s = re.sub(r'void resetReason\(void\) __attribute__.*?\n}\n', 'static uint8_t GPIOR0;\n', s, flags=re.S)
            s = s.replace('extern char* __brkval;', '').replace('extern char __heap_start;', '').replace('extern struct FreeBlock* __flp;', 'static struct FreeBlock* __flp=0;')
        if n.endswith('RailduinoUpdate') and e == 'cpp':  # flash je pole, zápis hlídá povolenou oblast
            def cut(a, b, new):  # nahradí část od textu a po text b
                nonlocal s
                i = s.index(a); s = s[:i] + new + s[s.index(b, i):]
            frame = re.search(r'#define UPD13_FRAME +(\w+)', open(os.path.join(LIB, 'RailduinoUpdate/boot2013.h')).read())[1]
            s = s.replace('#include "boot2013.h"', '')
            cut('extern const char __data_load_end', 'static uint32_t crcByte', f'static uint32_t firmwareEnd() {{ return 116000; }}\nbyte updFrameArea[{frame}];\n')
            cut('#define BOOT_CHECK_LEN', '// Identification of a firmware', 'enum {BOOT_UNKNOWN, BOOT_NEW, BOOT_2013};\nbyte FirmwareUpdate::lockBits() { return 0xCF; }\nstatic byte bootType() { return BOOT_2013; }\nbool FirmwareUpdate::possible() { return true; }\n'
                'static bool writePage(uint32_t a) { if (a < firmwareEnd() || a > UPD_RECORD || (a & 255)) { puts("WRITE OUTSIDE OF THE FREE FLASH"); abort(); } memcpy(g_flash + a, updFrameArea + UPD_DATA, 256); return true; }\n')
            i = s.index('// ---------------------------------------------------------------- start'); j = s.index('// ---------------------------------------------------------------- update'); s = s[:i] + s[j:]
            s = s.replace('asm volatile("jmp 0x3bb00");', 'throw 2;')
        open(os.path.join(GEN, os.path.basename(n) + '.' + e), 'w').write(s)


def main(steps, seed, only=''):
    os.makedirs(GEN, exist_ok=True)
    for n in ('RailduinoWeb/RailduinoWeb', 'RailduinoWeb/RailduinoDebug', 'RailduinoUpdate/RailduinoUpdate', 'MgsModbus/MgsModbus', 'SimpleModbusSlave/SimpleModbusSlave', 'RailduinoPanel/RailduinoPanel'): lib(n)
    open(os.path.join(GEN, 'panel_page.h'), 'w').write(open(os.path.join(LIB, 'RailduinoPanel/panel_page.h'), encoding='utf-8').read())
    for f in ('layout.h', 'copier.h'): open(os.path.join(GEN, f), 'w').write(open(os.path.join(LIB, 'RailduinoUpdate', f)).read())
    bad = 0
    for k, d in [x for x in (('relay', ['-DADDR=1', '-DOUTREGS=13']), ('led', ['-DLED', '-DADDR=10', '-DOUTREGS=102'])) if not only or x[0] == only]:
        s = avr_types(open(os.path.join(OUT, k, 'sketch', k + '.ino.cpp'), newline='').read())
        if k == 'led': i = s.index('extern const char __data_load_end;'); s = s[:i] + 'byte flashState = 3; uint32_t flashWant = 0; void checkFlash() {}\n' + s[s.index('// All switches as they are now', i):]  # flash na počítači není
        size = re.search(r'modbus_configure\(.*, ([^,]+), Mb\.MbData\)', s)[1]  # velikost registrů tak, jak ji předává firmware
        keys = set(re.findall(r'F\("(\w+)="\)', s)) | set(re.findall(r'F\("(alias_\w+_|relay|hss|lss|anaOut)"\)', s)) | set(re.findall(r'url(?:Param|Number)\(\w+, F\("(\w+)"\)', s)) | {'relay', 'ao', 'val', 'x'}
        open(os.path.join(GEN, k + '.cpp'), 'w').write(s + f'\n#define RTU_SIZE {size}\nstatic const char*KEYS[]={{' + ','.join(f'"{x}"' for x in sorted(keys)) + '};\n#include "fuzz.inc"\n')
        exe = os.path.join(GEN, k)
        subprocess.run(['g++', '-std=gnu++17', '-w', '-fpermissive', '-O1', '-g', '-fsanitize=address,undefined', '-fno-sanitize-recover=undefined', *d, '-I' + GEN, '-I' + os.path.join(HERE, 'stub'), '-I' + HERE, '-include', 'Arduino.h', *[os.path.join(GEN, x + '.cpp') for x in (k, 'RailduinoWeb', 'RailduinoDebug', 'RailduinoUpdate', 'MgsModbus', 'SimpleModbusSlave', *(['RailduinoPanel'] if k == 'led' else []))], os.path.join(HERE, 'stub/WString.cpp'), '-o', exe], check=True)
        r = subprocess.run([exe, steps, seed], capture_output=True, text=True, errors='replace', env=dict(os.environ, ASAN_OPTIONS='detect_leaks=0'))
        bad += r.returncode != 0; print(k, (r.stdout + r.stderr)[-1500:].strip())
    return bad


if __name__ == '__main__': sys.exit(main(*(sys.argv[1:] + ['40000', '1'])[:2] if len(sys.argv) < 3 else sys.argv[1:4]))
