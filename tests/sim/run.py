#!/usr/bin/env python3
"""Simulátor desek Railduino: překlad firmwaru a testy bez hardwaru.  Návod: README.md

  python3 run.py build                    přeloží firmwary (i zkušební verzi) a simulátor
  python3 run.py scenarios                hesla, filtr IP, ladění, zmizelý klient, první start, výpadek routeru
  python3 run.py led_extra                jen LED deska: RS485, interval 1-Wire, víc než 10 čidel (je i ve scenarios)
  python3 run.py bench relay rychly       testy ze složky ../bench proti simulované desce (relay|led, rychly|rozsireny)
  python3 run.py cuts                     výpadky proudu při aktualizaci
  python3 run.py soak relay 60            dlouhý běh, 60 s simulovaného času (relay|led)
  python3 run.py fuzz 40000 1             náhodné vstupy s kontrolou paměti (počet kroků, semínko)
  python3 run.py release                  zkopíruje přeložené firmwary do ../bench/firmware
"""
import json, os, random, re, shutil, struct, subprocess, sys, zlib
from concurrent.futures import ThreadPoolExecutor
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(os.path.dirname(HERE)); OUT = os.path.join(HERE, 'out')
HW = os.environ.get('ARDUINO_HW', '/usr/share/arduino/hardware')
SKETCH = {'relay': 'FW/Railduino_2_1/Railduino_2_1.ino', 'led': 'FW/Railduino_LED.ino'}
DIP = {'relay': 1, 'led': 3}
COPIER, RECORD, TRAMPOLINE = 0x3BB00, 0x3BF00, 0x200


def sh(cmd, **kw): return subprocess.run(cmd, check=True, **kw)
def out(*p): return os.path.join(OUT, *p)
def elf(n): return out(n, n + '.ino.elf')


# ---------------------------------------------------------------- překlad
def firmware(name, src):
    d = out('src', name); os.makedirs(d, exist_ok=True); os.makedirs(out(name), exist_ok=True); os.makedirs(out('tools', 'ctags'), exist_ok=True)
    f = os.path.join(d, name + '.ino'); open(f, 'w', newline='').write(src)
    # arduino-builder z Ubuntu nezná program ctags, cesta se doplňuje
    hw = out('hw'); os.makedirs(hw, exist_ok=True)
    if not os.path.exists(os.path.join(hw, 'arduino')): os.symlink(os.path.join(HW, 'arduino'), os.path.join(hw, 'arduino'))
    open(os.path.join(hw, 'platform.txt'), 'w').write('tools.ctags.path=/usr/bin\ntools.ctags.cmd.path={path}/arduino-ctags\ntools.ctags.pattern="{cmd.path}" -u --language-force=c++ -f - --c++-kinds=svpf --fields=KSTtzns --line-directives "{source_file}"\ntools.avrdude.path={runtime.tools.avrdude.path}\npreproc.macros.flags=-w -x c++ -E -CC\n')
    r = subprocess.run(['arduino-builder', '-compile', '-hardware', hw, '-tools', out('tools'), '-libraries', os.path.join(ROOT, 'FW/LIBS'), '-fqbn', 'arduino:avr:mega:cpu=atmega2560', '-build-path', out(name), '-warnings', 'all', f], capture_output=True, text=True)
    open(out(name + '.log'), 'w').write(r.stdout + r.stderr)
    if r.returncode: sys.exit(f'Překlad {name} selhal:\n' + '\n'.join(l for l in r.stderr.splitlines() if 'error' in l)[:3000])
    sh(['avr-objcopy', '-O', 'binary', '-R', '.eeprom', elf(name), out(name + '.bin')])
    nm = {l.split()[-1]: int(l.split()[0], 16) for l in sh(['avr-nm', elf(name)], capture_output=True, text=True).stdout.splitlines() if len(l.split()) == 3}
    size, limit = nm['__data_load_end'], (COPIER // 512 - 1) * 256
    print(f'{name}: {size} B, do limitu aktualizace přes web zbývá {limit - size} B')
    assert size <= limit, 'Firmware je pro aktualizaci přes web moc dlouhý.'
    assert nm['__ctors_start'] < 0x10000, 'Texty stránek přesáhly prvních 64 kB flash.'
    assert nm['__vector_12'] >= 0x200 and nm['_Z8updStartv'] >= 0x200, 'Kód aktualizace nesmí být v prvních dvou stránkách.'


def build():
    os.makedirs(OUT, exist_ok=True)
    sh(['avr-objcopy', '-I', 'ihex', '-O', 'binary', os.path.join(HW, 'arduino/avr/bootloaders/stk500v2/stk500boot_v2_mega2560.hex'), out('boot.bin')])
    for k, p in SKETCH.items():
        s = open(os.path.join(ROOT, p), newline='').read(); firmware(k, s)
        v = re.search(r'#define (?:FW_VERSION|fwVer) "([^"]+)"', s)[1]
        firmware(k + '_test', s.replace(f'"{v}"', f'"{v} TEST"'))
    inc = ['-I' + d for d in ('/usr/include/simavr', '/usr/include/simavr/avr') if os.path.isdir(d)] + os.environ.get('SIMAVR_CFLAGS', '').split()
    # Staticky: sdílená libsimavr volá svůj vlastní model SPI a avr_spi_fast.c by se nepoužil
    lib = os.environ.get('SIMAVR_LIBS', '-l:libsimavr.a -lelf').split()
    for c in ('board', 'soak'):
        sh(['gcc', '-O3', '-w', *inc, '-o', out(c), os.path.join(HERE, c + '.c'), os.path.join(HERE, 'avr_spi_fast.c'), *lib, '-lm']); print('simulátor', c)
    first_boot()


def first_boot():
    """EEPROM po prvním startu, další testy s ní začínají rychleji"""
    d = out('run', 'eeprom'); os.makedirs(d, exist_ok=True)
    simulate('relay', 'eeprom', '/dev/null', 9000, '-'); shutil.copy(os.path.join(d, 'ee.out'), out('relay.eeprom')); print('EEPROM připravená')


def simulate(k, name, script, ms, ee=None, env=None, fw=None, timeout=1500):
    d = out('run', name); os.makedirs(d, exist_ok=True)
    e = dict(os.environ, BOOT=out('boot.bin'), **(env or {}))
    ee = ee or (out('relay.eeprom') if k == 'relay' else '-')
    r = subprocess.run([out('board'), elf(fw or k), str(DIP[k]), str(ms), ee, '0', script], cwd=d, env=e, capture_output=True, text=True, errors='replace', timeout=timeout)
    open(os.path.join(d, 'log'), 'w').write(r.stdout + r.stderr); return r.stdout


# ---------------------------------------------------------------- scénáře
SCENARIOS = [  # soubor, konec v ms, očekávané odpovědi webu, povolené restarty
    ('sec', 23500, {'200': 12, '400': 2, '401': 9, '403': 5, '429': 2}, 1), ('dbg', 22500, {'200': 12, '400': 1, '403': 1}, 1),
    ('vanished_client', 13500, {'200': 1}, 0), ('first_boot', 29000, {}, 0), ('router_down', 44000, {}, 0)]


def scenarios():
    jobs = [(s, k) for s in SCENARIOS for k in SKETCH if os.path.exists(os.path.join(HERE, 'scenarios', f'{s[0]}_{k}.txt'))]
    def one(j):
        (n, ms, want, resets), k = j
        o = simulate(k, f'{n}_{k}', os.path.join(HERE, 'scenarios', f'{n}_{k}.txt'), ms, '-' if n == 'first_boot' else None)
        got = {}
        for c in re.findall(r'HTTP/1\.1 (\d+)', o): got[c] = got.get(c, 0) + 1
        rs = len(re.findall(r' RESET ', o)); ok = got == want and rs == resets and '!!!' not in o and 'CRASH' not in o and 'END' in o
        return n, k, ok, got, rs
    bad = 0
    with ThreadPoolExecutor(os.cpu_count()) as ex:
        for n, k, ok, got, rs in ex.map(one, jobs):
            bad += not ok; print('OK   ' if ok else 'CHYBA', n, k, '' if ok else f'odpovědi {got}, restarty {rs}', flush=True)
    return bad + led_extra()


def led_extra():
    """LED deska: příkazy po RS485, interval 1-Wire uložený přes restart, víc než 10 čidel na sběrnici"""
    def status(name, i): return json.loads(open(out('run', name, f'http{i:02d}.out'), 'rb').read().split(b'\r\n\r\n', 1)[1])
    def run(name, ms, **env): return simulate('led', name, os.path.join(HERE, 'scenarios', name + '.txt'), ms, env=env)
    bad = 0
    def check(text, ok):
        nonlocal bad
        bad += not ok; print('OK   ' if ok else 'CHYBA', 'led:', text, flush=True)
    with ThreadPoolExecutor(2) as ex:
        a = ex.submit(run, 'rs485_led', 71000, OWD='led'); b = ex.submit(run, 'many_sensors_led', 6000, OWMANY='1'); a, b = a.result(), b.result()
    s = status('rs485_led', 1)
    check('příkazy po RS485', s['ao'][:7] == [11, 22, 0, 0, 55, 0, 77] and s['led'][11] == [3, 2, 1, 40, 1234])
    check('dlouhé a cizí zprávy se zahodí', s['ao'][2:4] == [0, 0] and s['ao'][5] == 0)
    check('čidla se posílají i na RS485', len(re.findall(r"RS485 'rail3 1w[12] ", a)) >= 3)
    check('interval 1-Wire: výchozí, změna, uložení', s['cycle'] == 60000 and status('rs485_led', 4)['cycle'] == 30000 and status('rs485_led', 6)['cycle'] == 30000)
    check('interval mimo rozsah se odmítne', re.findall(r'<- HTTP/1\.1 (\d+)', a)[2:4] == ['200', '400'])
    t = [float(x) for x in re.findall(r"^\s*([\d.]+)  TX .*'rail3 1w1 26", a, re.M)]
    check(f'čidla v nastaveném intervalu {t}', any(abs(y - x - 30000) < 500 for x, y in zip(t, t[1:])))
    m = status('many_sensors_led', 0)
    check('11 čidel: 10 se čte, upozornění', m['more'] == [1, 0] and sum(x['bus'] == 1 for x in m['sensors']) == 10)
    check('bez chyb paměti a pádů', all('!!!' not in o and 'CRASH' not in o and 'END' in o for o in (a, b)))
    return bad


# ---------------------------------------------------------------- výpadky proudu
def snapshot(k):
    """Flash v okamžiku, kdy je nový firmware přijatý a začíná kopírování"""
    mid = lambda b: zlib.crc32(re.search(rb'(RAILDUINO-FW:1:\w+:[^;]{1,60});', b)[1]) ^ 0xffffffff
    h = open(os.path.join(ROOT, 'FW/LIBS/RailduinoUpdate/copier.h')).read()
    cop = bytes(int(x) for x in re.search(r'\{(.*)\}', h, re.S)[1].replace('\n', '').split(',') if x.strip())
    a, b = (open(out(n + '.bin'), 'rb').read() for n in (k, k + '_test'))
    f = bytearray(b'\xff' * 0x3E000); f[:len(a)] = a; n = (len(b) + 255) >> 8; st = (COPIER >> 8) - n; st -= st <= TRAMPOLINE
    f[TRAMPOLINE << 8:(TRAMPOLINE + 1) << 8] = bytes([0x0C, 0x94, 0, 0]) * 64
    for i in range(n):
        p = st + i + (st < TRAMPOLINE <= st + i); d = b[i * 256:i * 256 + 256]; f[p * 256:p * 256 + len(d)] = d
    f[COPIER:RECORD] = cop + bytes(RECORD - COPIER - len(cop)); f[RECORD:RECORD + 256] = struct.pack('<IIIHH', 0x31555244, mid(a), mid(b), st, n) + bytes(240)
    open(out(k + '.img'), 'wb').write(f)


def cut(a):
    k, c, seed = a
    o = simulate(k, f'cut_{k}_{c}_{seed}'.replace(',', '_'), '/dev/null', 200000, env=dict(FAST='1', NEWFW=out(k + '_test.bin'), IMG=out(k + '.img'), STOPOK='1', CUT=c, SEED=str(seed)))
    w = re.search(r'WEB RUNS: firmware (\w+)', o); return a, bool(w) and w[1] == 'NEW' and '!!!' not in o, re.findall(r'POWER CUT.*', o)


def cuts():
    for k in SKETCH: snapshot(k)
    o = simulate('led', 'cut_list', '/dev/null', 200000, env=dict(FAST='1', NEWFW=out('led_test.bin'), IMG=out('led.img'), STOPOK='1', SPMLOG='1'))
    n = len(re.findall(r' SPM \d+', o)); print('zápisů do flash při aktualizaci LED desky:', n)
    edge = [1, 2, 3, 4, 5, 6] + list(range(n - 5, n + 1)); mid = random.Random(1).sample(range(7, n - 5), 12)
    jobs = [('led', str(c), s) for c in edge for s in (1, 2, 3)] + [('led', str(c), 4) for c in mid] + [('led', f'{c},{c + 3}', 7) for c in mid[:6]] + [('relay', str(c), 5) for c in (1, 2, 5, 6, 300)]
    bad = known = 0
    with ThreadPoolExecutor(os.cpu_count()) as ex:
        for a, ok, c in ex.map(cut, jobs):
            if ok: continue
            # Napůl smazaná nultá stránka se nedá zachránit, pomůže jen USB
            if any(re.search(r'page 0 \(part [12]\)', x) for x in c): known += 1; print('známé  ', a, c, flush=True)
            else: bad += 1; print('CHYBA  ', a, c, flush=True)
    print(f'{len(jobs)} výpadků, {bad} chyb, {known}× zásah do rozepsané nulté stránky'); return bad


# ---------------------------------------------------------------- dlouhý běh
def soak(k, seconds, seed=1):
    nm = {l.split()[-1]: l.split()[0][-4:] for l in sh(['avr-nm', elf(k)], capture_output=True, text=True).stdout.splitlines() if len(l.split()) == 3}
    d = out('run', f'soak_{k}_{seed}'); os.makedirs(d, exist_ok=True)
    e = dict(os.environ, SYM=' '.join(nm.get(x, '0') for x in ('Mb', 'timer0_millis', '__brkval', '__flp', '__heap_start')), SOAK=str(seed), T0='4290000000', LED=str(int(k == 'led')))
    with open(os.path.join(d, 'log'), 'w') as f: subprocess.run([out('soak'), elf(k), str(DIP[k]), str(int(float(seconds) * 1000)), out('relay.eeprom') if k == 'relay' else '-', '0', '/dev/null'], cwd=d, env=e, stdout=f, stderr=subprocess.STDOUT)
    t = open(os.path.join(d, 'log'), errors='replace').read(); print('\n'.join(re.findall(r'.*days=.*', t)[-3:])); err = re.findall(r'.*(?:!!!|RESET).*', t); print('\n'.join(err[:20])); return len(err)


def release():
    for k, n in (('relay', 'rele'), ('led', 'LED')):
        for a, b in ((k, n), (k + '_test', n + '_zkusebni')): shutil.copy(out(a, a + '.ino.hex'), os.path.join(HERE, '../bench/firmware', b + '.hex')); print(b + '.hex')


if __name__ == '__main__':
    a = sys.argv[1:] or ['-h']
    if a[0] == 'build': build()
    elif a[0] == 'scenarios': sys.exit(scenarios())
    elif a[0] == 'led_extra': sys.exit(led_extra())
    elif a[0] == 'cuts': sys.exit(cuts())
    elif a[0] == 'soak': sys.exit(soak(*a[1:]))
    elif a[0] == 'release': release()
    elif a[0] == 'bench': sys.exit(subprocess.run([sys.executable, '-u', os.path.join(HERE, 'bench_sim.py'), *a[1:]]).returncode)
    elif a[0] == 'fuzz': sys.exit(subprocess.run([sys.executable, os.path.join(HERE, 'host/fuzz.py'), *a[1:]]).returncode)
    else: print(__doc__)
