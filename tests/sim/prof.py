# Copyright (C) 2026-2027  Ondřej Hala
# SPDX-License-Identifier: GPL-3.0-or-later
"""Kde procesor tráví čas a co testy nespustily. Data ukládá out/board, když běží s PROF=od,do (ms).

  python3 prof.py cas prof.out firmware.elf            nejnáročnější funkce
  python3 prof.py pokryti firmware.elf prof.out ...    co se nespustilo ani v jednom z běhů
"""
import struct, sys, bisect, collections, re, subprocess
def symbols(elf):
    r = {}
    for l in subprocess.run(['avr-nm', '-C', '-n', elf], capture_output=True, text=True).stdout.splitlines():
        m = re.match(r'([0-9a-f]{8}) ([tTwW]) (.*)', l)
        if m: r[int(m[1], 16)] = m[3]
    return sorted(r.items())
def load(f): return struct.unpack('131072I', open(f, 'rb').read())
def instructions(elf):
    """Adresy instrukcí po funkcích, data ve flash se vynechají"""
    fn, r = '?', []
    for l in subprocess.run(['avr-objdump', '-d', '-C', elf], capture_output=True, text=True).stdout.splitlines():
        m = re.match(r'[0-9a-f]{8} <(.*)>:$', l)
        if m: fn = m[1]; continue
        m = re.match(r' *([0-9a-f]+):\t(?:[0-9a-f]{2} )+ *\t(\S+)', l)
        if m and not m[2].startswith('.'): r.append((int(m[1], 16), fn))
    return r
if len(sys.argv) < 4: sys.exit(__doc__)
if sys.argv[1] == 'cas':
    sy = symbols(sys.argv[3]); a = [x[0] for x in sy]; c = collections.Counter()
    for i, v in enumerate(load(sys.argv[2])):
        if v: c[sy[bisect.bisect_right(a, i * 2) - 1][1] if i * 2 >= a[0] else '?'] += v
    T = sum(c.values()); print(f'{T / 16000:.0f} ms')
    for n, v in c.most_common(24): print(f'{100 * v / T:5.1f} % {n[:90]}')
else:
    hit = [0] * 131072
    for f in sys.argv[3:]:
        for i, v in enumerate(load(f)):
            if v: hit[i] = 1
    al, un = collections.Counter(), collections.Counter()
    first = {s for s, _ in symbols(sys.argv[2])}; start = min(first)
    for ad, fn in instructions(sys.argv[2]):
        if '__trampolines' in fn or '__vectors' in fn or 'progmem' in fn.lower(): continue
        al[fn] += 1; un[fn] += not hit[ad // 2]
    T = sum(al.values()); print(f'Spuštěno {100 * (T - sum(un.values())) / T:.1f} % instrukcí z {T}, běhů {len(sys.argv) - 3}')
    print('Nikdy nespuštěné funkce:'); [print(f'  {al[f]:5d}  {f[:100]}') for f, n in un.most_common() if n == al[f]]
    print('Spuštěné jen zčásti (chybějící instrukce / všechny):'); [print(f'  {n:5d} / {al[f]:5d}  {f[:100]}') for f, n in un.most_common(45) if 0 < n < al[f]]
