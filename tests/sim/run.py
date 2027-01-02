#!/usr/bin/env python3
"""Simulátor desek Railduino: překlad firmwaru a testy bez hardwaru.  Návod: README.md

  python3 run.py build                    přeloží firmwary (i zkušební verzi) a simulátor
  python3 run.py scenarios                hesla, filtr IP, ladění, zmizelý klient, první start, výpadek routeru
  python3 run.py led_extra                jen LED deska: RS485, interval 1-Wire, víc než 10 čidel (je i ve scenarios)
  python3 run.py faults                   LED deska: poruchy 1-Wire, cizí čipy, vadné pakety a vadné odpovědi DHCP (je i ve scenarios)
  python3 run.py bench relay rychly       testy ze složky ../bench proti simulované desce (relay|led, rychly|rozsireny)
  python3 run.py cuts                     výpadky proudu při aktualizaci
  python3 run.py soak relay 60            dlouhý běh, 60 s simulovaného času (relay|led)
  python3 run.py fuzz 40000 1             náhodné vstupy s kontrolou paměti (počet kroků, semínko)
  python3 run.py upgrades                 každá vydaná verze -> nová -> zpátky, nastavení zůstane (i jen led, relay nebo číslo verze)
  python3 run.py settings led             výpadek napájení při každém zápisu hesla a nastavení (relay|led)
  python3 run.py wear led 60              kolikrát se za dlouhý běh zapisuje do EEPROM (relay|led)
  python3 run.py limits                   RAM, velikost a nejdelší průchod proti meze.json, `limits ulozit` je přepíše
  python3 run.py release                  zkopíruje přeložené firmwary do ../bench/firmware
"""
import json, os, random, re, shutil, struct, subprocess, sys, zlib
from concurrent.futures import ThreadPoolExecutor
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(os.path.dirname(HERE)); OUT = os.environ.get('SIM_OUT') or os.path.join(HERE, 'out')  # druhá složka = překlad během jiných testů
HW = os.environ.get('ARDUINO_HW', '/usr/share/arduino/hardware')
SKETCH = {'relay': 'FW/Railduino_2_1/Railduino_2_1.ino', 'led': 'FW/Railduino_LED.ino'}
DIP = {'relay': 1, 'led': 3}
OLD = os.environ.get('BOOT', '').endswith('boot2013.bin')  # zamčený zavaděč z roku 2013: BOOT=…/boot2013.bin LOCK=0xCF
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
    # Kontrolní součet celého firmwaru, deska si podle něj hlídá paměť. Jeho 4 bajty se počítají jako 0xFF
    mark, b, e = b'RAILDUINO-CRC:\xff\xff\xff\xff', open(out(name + '.bin'), 'rb').read(), open(elf(name), 'rb').read()
    if mark in b:
        assert b.count(mark) == e.count(mark) == 1
        open(elf(name), 'wb').write(e.replace(mark, mark[:-4] + struct.pack('<I', zlib.crc32(b))))
        sh(['avr-objcopy', '-O', 'binary', '-R', '.eeprom', elf(name), out(name + '.bin')])
        sh(['avr-objcopy', '-O', 'ihex', '-R', '.eeprom', elf(name), elf(name)[:-3] + 'hex'])
    nm = {l.split()[-1]: int(l.split()[0], 16) for l in sh(['avr-nm', elf(name)], capture_output=True, text=True).stdout.splitlines() if len(l.split()) == 3}
    size, limit = nm['__data_load_end'], (COPIER // 512 - 1) * 256
    print(f'{name}: {size} B, do limitu aktualizace přes web zbývá {limit - size} B')
    assert size <= limit, 'Firmware je pro aktualizaci přes web moc dlouhý.'
    assert nm['__ctors_start'] < 0x10000, 'Texty stránek přesáhly prvních 64 kB flash.'
    assert nm['__vector_12'] >= 0x200 and nm['_Z8updStartv'] >= 0x200, 'Kód aktualizace nesmí být v prvních dvou stránkách.'


def texts():
    """Čísla a příkazy v textech webu musí sedět s firmwarem, jinak web radí špatně."""
    rd = lambda p: open(os.path.join(ROOT, p), encoding='utf-8', errors='replace').read()
    ino, sec = rd(SKETCH['led']), rd('FW/LIBS/RailduinoWeb/RailduinoWeb.cpp'); num = lambda n: int(re.search(rf'#define {n} +(\d+)', ino)[1]); bad = []
    for l in ('cs', 'en'):
        t = json.loads(rd(f'FW/web/lang/{l}.json'))
        want = {'cyc': f"{num('oneWireCycleMin') // 1000}–{num('oneWireCycleMax') // 1000} s", 'calP': f"{num('vccLimit') / 1000:.1f} V".replace('.', ',' if l == 'cs' else '.')}
        bad += [f'{l} {k}: chybí „{w}“' for k, w in want.items() if w not in t[k]]
        for k in ('fcP', 'limU', 'authU'): bad += [f'{l} {k}: chybí „{w}“' for w in ('password reset', '115200', '10 s', '5') if w not in t[k]]
        bad += [f'{l} {k}: GND na svorkách není, má být 0V' for k, x in t.items() if re.search(r'\bGND\b', x)]
    bad += [f'firmware nezná příkaz USB „{c}“' for c in ('password reset', 'filter off') if f'PSTR("{c}")' not in sec]
    if 'within 10 s' not in ino: bad.append('firmware: lhůta mezi stisky resetu už není 10 s, uprav texty')
    if bad: sys.exit('texty webu nesedí s firmwarem:\n  ' + '\n  '.join(bad))

def build():
    os.makedirs(OUT, exist_ok=True); texts()
    sh([sys.executable, os.path.join(ROOT, 'FW/web/build.py'), '--check'])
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
    simulate('relay', 'eeprom', '/dev/null', 16000, '-')  # první zápis celé EEPROM trvá asi 11 s
    shutil.copy(os.path.join(d, 'ee.out'), out('relay.eeprom')); print('EEPROM připravená')


def simulate(k, name, script, ms, ee=None, env=None, fw=None, timeout=3600, dip=0):   # dip = další zapnuté přepínače v číslování simulátoru, 4 = na LED desce DIP6 (Modbus RTU)
    d = out('run', name); os.makedirs(d, exist_ok=True)
    # LED deska má síťový čip W5100 se 4 spojeními, potvrzení odeslaných dat a odpověď routeru chvíli trvá
    e = dict(os.environ, BOOT=os.environ.get('BOOT') or out('boot.bin'), **(dict(W5100='1', TXLAG='0.4', PINGLAG='0.6') if k == 'led' else {})); e.update(env or {})
    ee = ee or (out('relay.eeprom') if k == 'relay' else '-')
    r = subprocess.run([os.environ.get('BOARD') or out('board'), elf(fw or k), str(DIP[k] | dip), str(ms), ee, '0', script], cwd=d, env=e, capture_output=True, text=True, errors='replace', timeout=timeout)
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
    return bad + led_extra() + faults() + led_web()


def faults(only=()):
    """Poruchy, které na stole jde vyrobit jen těžko. Deska nesmí spadnout, musí dál plnit příkazy a po odstranění poruchy se vzpamatovat"""
    os.makedirs(out('tmp'), exist_ok=True); ee = bytearray(b'\xff' * 4096); ee[10:14] = (5000).to_bytes(4, 'little'); open(out('tmp/faults.eep'), 'wb').write(ee); ee[1] = 1; open(out('tmp/modbus.eep'), 'wb').write(ee); bad = 0
    AU = '|Authorization: Basic YWRtaW46VGFqbmUtSGVzbG8gMQ=='; PW = 'req /password|X-Railduino: 1|X-New: VGFqbmUtSGVzbG8gMQ=='
    T = {  # název: (příkazy simulátoru, konec v ms)
        'f_bus': (['9000 owbus 1 short', '9000 owbus 2 open', '29900 light 4400', '30000 udp rail3 ao1 55', '30200 req /live', '30300 req /status', '30500 owbus 1 ok', '30500 owbus 2 ok', '57900 light 3000', '58000 req /status'], 58500),
        'f_noise': (['4000 owbus 1 noise 31', '4000 owbus 2 noise 31', '29000 req /status'], 29500),
        'f_cut': (['4000 owcut 1', '27000 req /status'], 27500),
        'f_chips': (['0 owadd 1 101122334455 23.5', '0 owadd 2 3a1122334455 0', '0 owadd 2 28aabbccdd01 85', '34000 req /status', '34200 req /log?since=0'], 34700),
        'f_scan': (['0 ow 1 0', f'2500 {PW}', f'4000 req /status{AU}', '4600 ow 1 1', f'4700 req /command?scan=1{AU}|X-Railduino: 1', f'7000 req /status{AU}', '16900 light 4400', f'17000 req /status{AU}'], 17500),
        'f_slow': (['3000 lag 100 700', '3100 req /'] + [f'{3200 + i * 50} udp rail3 ao{i % 12 + 1} {i % 200 + 1}' for i in range(120)] + ['3400 udp rail3 led3 dim 9'] * 2 + ['30000 lag 0 0', '33000 req /health', '33300 req /live'], 33800),
        'f_net': (['4000 net empty', '4050 net junk 40', '4100 net junk 300', '4200 net long 300', '4300 net long 1400', '4500 net zero 60', '4700 udp rail3 ao2 99', '5000 req /live'], 5500)}
    mb = lambda f, r, v, d='': f'mb 00 01 00 00 00 {6 + len(d.split()):02x} 03 {f:02x} {r >> 8:02x} {r & 255:02x} {v >> 8:02x} {v & 255:02x} {d}'
    # Zámek hesla: technik se přihlásí, potom někdo z jiné adresy hádá. Během zámku nesmí projít ani správné heslo z cizí adresy
    BAD = '|Authorization: Basic YWRtaW46c3BhdG5lMTIz'
    T['f_lock'] = ([f'2500 {PW}', f'4000 req /live{AU}', '4400 from 192.168.50.66'] + [f'{4500 + i * 600} req /live{BAD}' for i in range(5)] + [f'7600 req /live{AU}', '7900 from 192.168.50.10', f'8000 req /live{AU}', '8400 from 192.168.50.66', f'38000 req /live{AU}'], 38500)
    # Modbus TCP: všechny funkce, vadné dotazy a klient, který nečte odpovědi
    MB = [(3, 0, 2), (4, 0, 125), (1, 0, 9), (2, 0, 2000), (6, 3, 0x1234), (5, 64, 0xFF00), (16, 6, 2, '04 00 11 00 22'), (15, 128, 9, '02 ff 01'), (3, 0, 0), (3, 0xFFFF, 9), (16, 6, 123, '04 00 11'), (9, 0, 1), (3, 3, 6)]
    T['f_modbus'] = ([f'{4000 + i * 200} {mb(*x)}' for i, x in enumerate(MB)] + ['7000 lag 900000 900000'] + [f'{7100 + i * 100} {mb(4, 0, 125)}' for i in range(150)] + [f'{7120 + i * 100} udp rail3 ao{i % 12 + 1} {i % 200 + 1}' for i in range(150)] + ['23000 lag 0 0', '25500 req /live', '26000 ' + mb(3, 3, 6), '26500 req /health'], 27000)
    for i in range(1, 6): T[f'f_dhcp{i}'] = ([f'0 dhcpbad {i}', '14000 req /status'], 14500)
    # Podpětí: výstupy jedou dál, do paměti se nezapisuje. Potom krátké výpadky, které RAM přežije, nesmějí vypadat jako stisky resetu
    H = f'{AU}|X-Railduino: 1'; NP = 'X-New: Tm92ZS1IZXNsbzI='  # nové heslo Nove-Heslo2
    T['f_vcc'] = ([f'2500 {PW}', f'3000 req /command?desc=Dobre{H}', '4000 vcc 3800', f'4300 req /command?desc=Zle{H}', f'4600 req /command?modbus=1{H}', f'4900 req /password{H}|X-Old: YWRtaW46VGFqbmUtSGVzbG8gMQ==|{NP}', f'5300 req /security?masterIP=192.168.50.99{H}',
                   '5500 udp rail3 ao1 55', f'5700 req /live{AU}', f'5900 req /status{AU}', '6000 vcc 5000', f'10000 req /command?desc=Zase{H}', f'10500 req /status{AU}', f'10900 req /live{AU}', f'11200 req /log?since=0{AU}'], 11600)
    # Pět výpadků a potom klid: další reset by obnovení výchozího nastavení zrušil a test by nic nepoznal
    # f_flick má napětí nízké 120 ms, f_dip jen 5 ms a 4,6 V, protože skutečná deska se zastavila už mezi 4,6 a 4,4 V. f_push je opravdové tlačítko při dobrém napětí
    T['f_flick'] = ([f'2500 {PW}', f'3000 req /command?desc=Test{H}'] + [e for t in range(6000, 21000, 3000) for e in (f'{t - 120} vcc 3900', f'{t} reset 2', f'{t + 40} vcc 5000')] + [f'33000 req /status{AU}'], 33500)
    for n, ms in (('f_dip', 5), ('f_push', 0)):
        T[n] = ([f'2500 {PW}', f'3000 req /command?desc=Test{H}'] + [e for t in range(6000, 21000, 3000) for e in ([f'{t - ms} vcc 4600'] if ms else []) + [f'{t} reset 2', f'{t + 40} vcc 5000']] + [f'33000 req /status{AU}', f'34500 req /log?since=0{AU}'], 35000)
    # Požadavky jdou po půl vteřině: první přihlášení po startu a čidla zdrží odpověď až 0,35 s a další požadavek by se ztratil
    # Kalibrace 5 V: přepočet, hranice podpětí podle ní, restart ji nezmění, nesmysl se odmítne, 0 ji zruší
    T['f_cal'] = ([f'2500 {PW}', f'3500 req /health{AU}', f'4300 req /command?vcc=4850{H}', f'5000 req /health{AU}', f'5800 req /command?vcc=4000{H}', f'6500 req /command?vcc=x{H}', '7000 vcc 4600', f'7500 req /command?desc=Zle{H}', '8200 vcc 5000',
                   '12000 reset 2', f'17000 req /health{AU}', f'17800 req /command?vcc=0{H}', f'18500 req /health{AU}', f'19300 req /command?vcc=5500{H}', f'20000 req /health{AU}'], 20800)
    # Špatná kalibrace dělá z dobrého napětí podpětí. Opravit ji musí jít, ostatní ukládání zůstane odmítnuté
    T['f_cal2'] = ([f'2500 {PW}', '3200 vcc 4300', f'4000 req /command?desc=Zle{H}', f'4600 req /command?vcc=4900{H}', f'5300 req /health{AU}', f'5900 req /command?vcc=0{H}', f'6500 req /health{AU}', f'7000 req /live{BAD}|X-Railduino: 1', f'7700 req /live{BAD}'], 8400)
    # Výpadek uprostřed ukládání hesla: simulátor zapisuje do EEPROM hned, proto se rozepsaný záznam připraví předem
    # f_save0 = značka rozepsaného hesla, f_save1 = značka je, ale obsah nesedí s kontrolním součtem
    for i in (0, 1): ee[3000:3042] = bytes([0x5A if i else 0xA5]) + bytes(range(1, 42)); open(out(f'tmp/save{i}.eep'), 'wb').write(ee); T[f'f_save{i}'] = (['3000 req /status', '4000 req /command?desc=Zle|X-Railduino: 1', f'5000 {PW}', '7000 req /status', f'8500 req /status{AU}'], 9500)
    # (jedno zelené bliknutí na konci smí přidat zpráva s teplotou)
    # Aktualizace: od začátku nahrávání bliká jen zelená, i když přijde příkaz nebo Najít desku. Zrušená i opuštěná (20 s ticha) světla vrátí
    WR = AU + '|X-Railduino: 1|Content-Length: 0'; UP = 'post /update?begin=50000&crc=1' + WR
    T['f_upd'] = ([f'2500 {PW}', f'4000 {UP}', f'4600 req /command?find=1{WR}'] + [f'{5000 + i * 500} udp rail3 ao1 {i + 1}' for i in range(6)] + ['8600 light 3000', f'8700 req /status{AU}', f'9000 req /command?find=0{WR}', f'9300 post /update?cancel=1{WR}', '13000 light 3000', f'13100 req /status{AU}',
                   f'13500 {UP}', f'32500 req /status{AU}', f'38000 req /status{AU}', '38200 light 3000'], 38700)
    # Stavová zpráva: hned po startu, při každé změně poruchy (nejvýš jednou za 5 s) a jinak po minutě. Nakonec zaseknutí, po něm se hlásí nečekaný restart
    T['f_state'] = ([f'2500 {PW}', '12000 owbus 1 short', '20000 owbus 1 ok', f'30000 req /pause?min=1{H}', f'37000 req /pause?min=0{H}', '44000 vcc 4300', '50500 vcc 5000', '60000 hang x', f'138000 req /live{AU}'], 139000)
    T['f_state2'] = (['9000 ow 1 0', '9000 ow 2 0', '58000 ow 1 1', '58000 ow 2 1', '110000 req /live'], 111000)
    # Přetečení millis() po 49 dnech a výpadek sítě s rozečtenou stránkou
    nm = {l.split()[-1]: l.split()[0][-4:] for l in sh(['avr-nm', elf('led')], capture_output=True, text=True).stdout.splitlines() if len(l.split()) == 3}
    T['f_49d'] = ([f'3000 poke {nm["timer0_millis"]} ffffe000'] + [f'{4000 + i * 100} udp rail3 ao{i % 12 + 1} {i % 200 + 1}' for i in range(200)] + ['25000 req /health', '25300 req /status', '25600 req /live'], 26000)
    # Poškozený firmware v paměti: jeden bit v textu stránky, který se nespouští
    place = int(next(l.split()[0] for l in sh(['avr-nm', elf('led')], capture_output=True, text=True).stdout.splitlines() if 'panelPage' in l), 16) + 3000
    T['f_flash'] = (['20000 req /health', f'20300 flip {place:x}', '20400 udp rail3 ao1 55', '20600 req /live'], 21000)
    T['f_flash2'] = ([f'10 flip {place:x}', '25000 req /health', '25300 udp rail3 ao1 55', '25500 req /live', '25800 req /log?since=0'], 26200)
    T['f_net0'] = (['3000 req /', '3030 vanish x', '3040 net0 x', '60000 net1 x', '61000 udp rail3 ao1 55', '75000 req /live', '75300 req /health'], 75700)
    # Síťový čip se sám resetuje (rušení, pokles napětí) a zapomene adresy, procesor běží dál. Kontrola sítě je každých 10 s
    T['f_chip'] = (['9000 udp rail3 ao1 11', '10000 chip x', '10500 udp rail3 ao1 22', '32000 udp rail3 ao1 55', '32300 req /live', '32700 req /health', '33100 req /log?since=0'], 33600)
    T['f_dhcp6'] = (['0 dhcpbad 6', '30000 dhcpbad 0', '79000 req /status'], 79500) # náhodné volby v odpovědi, potom zase v pořádku
    # Modbus RTU po RS485: v pauze se zápis odmítne stejně jako u Modbus TCP (i na adresu 0 pro všechny), čtení jde dál a po pauze zápis zase platí
    rtu = lambda f, r, v, d='', a=3: f'rtu {a:02x} {f:02x} {r >> 8:02x} {r & 255:02x} {v >> 8:02x} {v & 255:02x} {d}'.strip()
    T['f_rtu'] = ([f'2500 {PW}', '2600 ' + rtu(3, 90, 1), f'3000 req /live{AU}', '3500 ' + rtu(6, 90, 120), f'3700 req /live{AU}', f'4000 req /pause?min=5{AU}|X-Railduino: 1', '4400 ' + rtu(6, 90, 7), '4600 ' + rtu(16, 90, 2, '04 00 08 00 09'), '4800 ' + rtu(6, 90, 10, a=0),
                   '5100 ' + rtu(3, 90, 1), f'5400 req /live{AU}', f'5700 req /pause?min=0{AU}|X-Railduino: 1', f'6100 req /live{AU}', '6400 ' + rtu(16, 90, 2, '04 00 14 00 15'), f'6800 req /live{AU}'], 7200)
    if only: T = {k: v for k, v in T.items() if k in only}  # jen vybrané běhy, ostatní výsledky zůstanou z minula
    def one(n):
        f = out('tmp', n + '.txt'); open(f, 'w').write('\n'.join(sorted(T[n][0], key=lambda x: int(x.split()[0]))) + '\n')
        for x in os.listdir(out('run', n)) if os.path.isdir(out('run', n)) else []: os.remove(out('run', n, x))
        return n, simulate('led', n, f, T[n][1], out('tmp/modbus.eep' if n == 'f_modbus' else f'tmp/{n[2:]}.eep' if n[:6] == 'f_save' else 'tmp/faults.eep'), env=dict(OWD='led', **(dict(BOOT=os.path.join(HERE, 'boot2013.bin'), LOCK='0xCF') if n == 'f_upd' else {})), dip=4 if n == 'f_rtu' else 0)  # zápis do flash chce zavaděč, který deska pozná
    def js(n, i): return json.loads(open(out('run', n, f'http{i:02d}.out'), 'rb').read().split(b'\r\n\r\n', 1)[1])
    def check(text, ok):
        nonlocal bad
        bad += not ok; print('OK   ' if ok else 'CHYBA', 'poruchy:', text, flush=True)
    with ThreadPoolExecutor(int(os.environ.get('SOUBEZNE', 2))) as ex: o = dict(ex.map(one, T)) # jeden průchod všemi čidly trvá asi 25 s
    check('bez pádů a restartů', all('CRASH' not in x and (' CHIP RESET' not in x or n == 'f_state') and '!!!' not in x and 'END' in x for n, x in o.items()))  # f_state se zasekne schválně
    real = {'28': (21.5, 19.25, 85), '26': (22.75,), '10': (23.5,)}
    def sane(q): return all(x['temp'] in real[x['sn'][:2]] for x in q['sensors'] if x['ok'])
    if 'f_rtu' in T:
        tx = [x.split() for x in re.sub(r'\n.*?RTU TX ', ' ', '\n'.join(x for x in o['f_rtu'].splitlines() if 'RTU ' in x)).split('\n') if 'RTU RX' in x]; tx = [x[5:] for x in tx][1:]; v = [js('f_rtu', i)['ao'][:2] for i in (2, 4, 6, 7)]; h = [[js('f_rtu', i)[k] for k in ('light', 'cmdAge')] for i in (1, 2)]
        check(f'Miniserver je slyšet i po Modbusu: čtení nestačí, zápis ano (kontrolka, stáří příkazu) {h}', h[0] == [4, -1] and h[1][0] == 1 and h[1][1] in (0, 1))
        check(f'Modbus RTU v pauze: zápis se odmítne, čtení jde, po pauze zápis platí {v} {[" ".join(x) for x in tx]}', len(tx) == 6 and [x[1:3] for x in tx[1:3]] == [['86', '06'], ['90', '06']] and tx[3] == [] and tx[4][1:5] == ['03', '02', '00', '78'] and tx[5][1] == '10' and v == [[120, 0], [120, 0], [120, 0], [20, 21]])
    if only and set(only) <= {'f_dhcp6', 'f_rtu'}: return bad
    if 'f_vcc' in T:
        c = re.findall(r'HTTP/1\.1 (\d+)', o['f_vcc']); lo, st, s2, hi = (js('f_vcc', i) for i in (6, 7, 9, 10)); lg = open(out('run', 'f_vcc', 'http11.out'), 'rb').read()
        check(f'podpětí: nastavení se odmítne, výstupy jedou dál {c}', c == ['200', '200', '503', '503', '503', '503'] + ['200'] * 6 and lo['lowV'] == 1 and st['light'] == 5 and lo['ao'][0] == 55 and st['desc'] == 'Dobre' and st['modbus'] == 0 and st['masterIP'] == '0.0.0.0')
        check('po návratu napětí se zase ukládá', 'lowV' not in hi and s2['desc'] == 'Zase' and s2['light'] != 5 and b'too low' in lg and b'dropped to 3.8' in lg)
        c = re.findall(r'HTTP/1\.1 (\d+)', o['f_cal']); v = [js('f_cal', i) for i in (1, 3, 7, 9, 11)]; v = [(x['vcc'], x['vccRef']) for x in v]
        check(f'kalibrace 5 V {v} {c}', c == ['200'] * 4 + ['400', '400', '503'] + ['200'] * 5 and all(abs(x[0] - w) <= 30 for x, w in zip(v, (5000, 4850, 4850, 5000, 5500))) and v[1][1] == v[2][1] and v[3][1] == 1100)
        q = open(out('run', 'f_flick', 'http02.out'), 'rb').read(); check('5 krátkých výpadků nesmaže heslo ani nastavení', o['f_flick'].count('RESET BY') == 5 and q.startswith(b'HTTP/1.1 200') and b'"desc":"Test"' in q and b'"passwordSet":1' in q)
        q, g, u = (open(out('run', n, f'http{i:02d}.out'), 'rb').read() for n, i in (('f_dip', 2), ('f_dip', 3), ('f_push', 2)))
        check('5 výpadků po 5 ms nesmaže heslo ani nastavení a záznam je odliší od tlačítka', o['f_dip'].count('RESET BY') == 5 and b'"desc":"Test"' in q and b'"passwordSet":1' in q and b'short power failure' in g and b'dropped to 4.6' in g)
        check('5 stisků tlačítka při dobrém napětí výchozí nastavení obnoví', b'"desc":""' in u and b'"passwordSet":0' in u)
        for i in (0, 1) if 'f_save0' in o else ():
            c = re.findall(r'HTTP/1\.1 (\d+)', o[f'f_save{i}']); check(f'rozepsané heslo po výpadku: web to řekne a je jen pro čtení, nové heslo platí {c}', c == ['200', '403', '200', '401', '200'] and js(f'f_save{i}', 0)['passwordSet'] == 0 and js(f'f_save{i}', 0)['passLost'] == 1 and 'passLost' not in js(f'f_save{i}', 4) and js(f'f_save{i}', 4)['passwordSet'] == 1)
        h, s2, v = js('f_49d', 0), js('f_49d', 1), js('f_49d', 2); check(f"přetečení hodin po 49 dnech: {h['commands']}/200 příkazů", h['commands'] == 200 and s2['up'] < 60 and v['ao'] == [i % 200 + 1 for i in (192, 193, 194, 195, 196, 197, 198, 199, 188, 189, 190, 191)] and all(x['ok'] for x in s2['sensors']))
        v, h = js('f_net0', 0), js('f_net0', 1); check(f"výpadek sítě na 57 s: potom se příkaz i web povedou, nejdelší průchod {h['maxLoop']} ms", v['ao'][0] == 55 and h['restarts'] == 0 and h['maxLoop'] < 200)
        h, a, b = js('f_flash', 0), js('f_flash2', 0), js('f_flash2', 1); check(f"kontrola firmwaru v paměti: v pořádku {h['flash']}, změněný bit pozná {a['flash']}", h['flash'][0] == 1 and a['flash'][0] == 2 and b['fwBad'] == 1 and b['ao'][0] == 55 and 'fwBad' not in js('f_flash', 1) and b'firmware in memory is damaged' in open(out('run', 'f_flash2', 'http02.out'), 'rb').read())
        if only and 'f_chip' not in only: return bad
        v, h = js('f_chip', 0), js('f_chip', 1); check('síťový čip ztratil nastavení: deska ho obnoví bez restartu a příkaz projde', 'CHIP LOST' in o['f_chip'] and v['ao'][0] == 55 and h['restarts'] == 0 and b'module re-initialized' in open(out('run', 'f_chip', 'http02.out'), 'rb').read())
        if only and 'f_lock' not in only: return bad
    if 'f_modbus' in T:
        c = re.findall(r'HTTP/1\.1 (\d+)', o['f_lock']) if 'f_lock' in o else []
        if c: check(f'zámek hesla: cizí adresa neprojde ani se správným heslem, technik ano {c}', c == ['200', '200'] + ['401'] * 4 + ['429', '429', '200', '200'])
        r = [x.split() for x in re.findall(r'TCP TX ((?:[0-9a-f]{2} )+)', o['f_modbus'])]; h = js('f_modbus', 1)
        check(f'Modbus TCP: zápis a čtení registrů, vadné dotazy bez odpovědi ({len(r)} krátkých odpovědí)', r[-1][7:9] == ['03', '0c'] and r[-1] == r[-2] and r[-1][9:11] == ['12', '34'] and r[-1][15:19] == ['00', '11', '00', '22'])
        check(f"Modbus klient, který nečte odpovědi: {h['commands']}/150 příkazů, nejdelší průchod {h['maxLoop']} ms, potom Modbus jede dál", h['commands'] == 150 and h['maxLoop'] < 200)
        if only and 'f_bus' not in only: return bad
    if 'f_state' in T:
        st = [(float(a), [int(x) for x in b.split()]) for a, b in re.findall(r'^ *([\d.]+)  TX .*?\'rail3 st ([\d ]+)\'', o['f_state'], re.M)]; f = [b[0] for _, b in st]; gap = [b[0] - a[0] for a, b in zip(st, st[1:])]; i = f.index(32) if 32 in f else -1
        check(f'stavová zpráva ohlásí i odvolá zkrat, pozastavení, podpětí a nečekaný restart, v klidu po minutě: {[(round(a / 1000, 1), *b) for a, b in st]}', f == [0, 2, 0, 64, 0, 8, 0, 32, 32] and st[5][1][2] < 4500 and all(len(b) == 5 and b[1] == 0 for _, b in st) and [b[4] for _, b in st] == [0] * 7 + [1, 1]
              and 12000 < st[1][0] < 16000 and 20000 < st[2][0] < 24000 and min(gap) >= 4990 and abs(gap[-1] - 60000) < 300 and st[-1][1][3] - st[-2][1][3] == 60)
        if only and only[0] == 'f_state': return bad
    if 'f_cal2' in T:
        q = [re.search(rb'HTTP/1.1 (\d+)', open(out('run', 'f_cal2', f'http{i:02d}.out'), 'rb').read())[1].decode() for i in (1, 2, 4)]; r = [js('f_cal2', i)['vccRef'] for i in (3, 5)]
        check(f'kalibraci jde opravit i při hlášeném podpětí: odpovědi {q}, reference {r}', q == ['503', '200', '200'] and r[0] > 1200 and r[1] == 1100)
        z = [open(out('run', 'f_cal2', f'http{i:02d}.out'), 'rb').read() for i in (6, 7)]
        check('špatné heslo: výzvu k přihlášení dostane jen otevření stránky, ne její dotazy na pozadí', all(x.startswith(b'HTTP/1.1 401') for x in z) and [b'WWW-Authenticate' in x for x in z] == [False, True])
        if only and only[0] == 'f_cal2': return bad
    if 'f_state2' in T:
        st = [x.split() for x in re.findall(r" TX .*?'rail3 st ([\d ]+)'", o['f_state2'])]; st = [(int(x[0]), int(x[1])) for x in st]
        check(f'stavová zpráva počítá vadná čidla a po návratu je odvolá: {st}', st[0] == (0, 0) and (1, 2) in st and st[-1] == (0, 0))
        if only and only[0] == 'f_state2': return bad
    if 'f_upd' in T:
        st = [js('f_upd', i)['light'] for i in (3, 6, 8, 9)]; n = [(int(x), int(y)) for x, y in re.findall(r'LIGHT blue (\d+) green (\d+)', o['f_upd'])]
        check(f'aktualizace: bliká jen zelená, po zrušení a po opuštění zase běžný stav: {st}, napočítáno {n}', st == [6, 1, 6, 1] and n[0][0] == 0 and n[0][1] == 6 and n[1] == (3, 0) and n[2][0] == 3 and n[2][1] < 2 and js('f_upd', 3)['ao'][0] == 6)
        if only and 'f_bus' not in only: return bad
    a, b = js('f_bus', 1), js('f_bus', 2)
    check('zkrat a odpojení sběrnice: příkazy se plní', js('f_bus', 0)['ao'][0] == 55)
    check(f"zkrat a odpojení: čidla hlásí chybu {[x['err'] for x in a['sensors']]}", sum(x['err'] for x in a['sensors']) > 0 and sane(a))
    check('po opravě sběrnice se čidla vrátí', all(x['ok'] and x['err'] == 0 for x in b['sensors']) and sane(b))
    check(f"web rozliší zkrat a sběrnici, kde nikdo neodpovídá {a['bus']} {b['bus']}", [x[0] for x in a['bus']] == [1, 2] and [x[0] for x in b['bus']] == [0, 0] and a['bus'][0][1] < 500 < 4000 < b['bus'][0][1])
    check('odpojené čidlo se počítá jako mlčící, ne jako rušení', all(x.get('none', 0) and not x.get('bad') for x in a['sensors']))
    q = js('f_chips', 0); sn = {x['sn'][:2]: x for x in q['sensors']}; tx = re.findall(r"dst=255\.255\.255\.255:55555 len=\d+ '([^']*)'", o['f_chips'])
    check(f"neznámý čip se neposílá jako teplota, web ho ukáže {q['bus']}", '3a' not in sn and len(q['bus'][1]) == 3 and q['bus'][1][2].startswith('3a') and not any(' 3a' in x for x in tx) and len(q['sensors']) == 5)
    check(f"DS18S20 má správnou teplotu {sn['10']['temp']}", sn['10']['ok'] and sn['10']['temp'] == 23.5 and any('101122334455' in x and '23.50' in x for x in tx))
    check('85 °C se počítá zvlášť', any(x.get('hot') for x in q['sensors'] if x['temp'] == 85) and not any(x.get('hot') for x in q['sensors'] if x['temp'] != 85))
    q = [js('f_scan', i) for i in (1, 3, 4)]
    check(f"tlačítko Prohledat znovu najde čidlo hned {[len(x['sensors']) for x in q]}", [len(x['sensors']) for x in q] == [2, 3, 3] and any(x['n'] for x in q[2]['sensors']) and sane(q[2]))
    n = js('f_noise', 0); check(f"rušení: vadná čtení se zahodí {[x['err'] for x in n['sensors']]}", sane(n) and sum(x.get('bad', 0) for x in n['sensors']) > 0)
    c = js('f_cut', 0); check('čidlo odpojené uprostřed čtení nepošle nesmysl', sane(c) and sum(x['err'] for x in c['sensors']) > 0)
    check('prázdné, náhodné a příliš dlouhé pakety: další příkaz projde', js('f_net', 0)['ao'][:3] == [77, 99, 0]) # dlouhý paket začíná platným příkazem ao1 77, ten se provede
    h, v = js('f_slow', 1), js('f_slow', 2); z = open(out('run', 'f_slow', 'http00.out'), 'rb').read().split(b'\r\n\r\n', 1)
    n = int(re.search(rb'Content-Length: (\d+)', z[0], re.I)[1]) if b'ength' in z[0] else len(z[1])
    check(f"pomalá síť (potvrzení 100 až 700 ms): všech 122 příkazů hned, stránka celá, nejdelší průchod {h['maxLoop']} ms", h['commands'] == 122 and h['maxLoop'] < 200 and len(z[1]) == n > 20000 and v['ao'] == [i % 200 + 1 for i in range(108, 120)] and v['led'][2][3] == 9)
    n = [int(x) for k in ('f_bus', 'f_scan') for x in re.findall(r'LIGHT blue (\d+)', o[k])]; k = [a['light'], b['light'], q[2]['light']]
    check(f'kontrolka: závada 5 bliknutí, v pořádku 1, bez příkazu 4: {k}, napočítáno {n}', k == [5, 1, 4] and n == [10, 3, 8])
    if only: return bad
    for i, w in enumerate(('uříznutá', 'pro jiný dotaz', 's vadnou délkou', 'odmítnutá', 'poslaná dvakrát'), 1):
        q = js(f'f_dhcp{i}', 0); k = o[f'f_dhcp{i}'].count('DHCP msg'); check(f'DHCP odpověď {w}: web běží, IP {q["ip"]}, dotazů {k}', k < 60 and q['ip'].startswith('192.168.'))
    q = js('f_dhcp6', 0); check(f'DHCP odpověď s náhodným obsahem: po nápravě se deska vzpamatuje sama, IP {q["ip"]}', q['ip'].startswith('192.168.'))
    return bad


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
    # Čidlo 1 při startu chybí a připojí se později, čidlo 0 vypadne a vrátí se. Pořadí (registry Modbus) se nesmí změnit
    os.makedirs(out('tmp'), exist_ok=True); ee = bytearray(b'\xff' * 4096); ee[10:14] = (5000).to_bytes(4, 'little'); open(out('tmp/cycle5.eep'), 'wb').write(ee)
    f = out('tmp', 'new_sensor_led.txt'); open(f, 'w').write('\n'.join(['0 ow 1 0', '6000 req /status', '8000 ow 1 1', '34000 req /status', '34500 ow 0 0', '52000 req /status', '52500 ow 0 1', '69000 req /status', '69400 req /log?since=0']) + '\n')
    o = simulate('led', 'new_sensor_led', f, 70000, out('tmp/cycle5.eep'), env=dict(OWD='led')); q = [status('new_sensor_led', i)['sensors'] for i in range(4)]; ad = [[(x['bus'], x['sn']) for x in y] for y in q]
    check(f'čidlo připojené za provozu se najde bez restartu {[len(x) for x in q]}', len(q[0]) == 2 and len(q[1]) == 3 and 'new 1-Wire sensor' in open(out('run', 'new_sensor_led', 'http04.out'), 'rb').read().decode())
    check('pořadí čidel se nezmění a vypadlé se vrátí samo', ad[1] == ad[2] == ad[3] and [x for x in ad[1] if x in ad[0]] == ad[0] and any(x['err'] > 0 for x in q[2]) and all(x['ok'] and x['err'] == 0 for x in q[3]))
    check('hledání čidel bez pádů', '!!!' not in o and 'CRASH' not in o and 'RESET' not in o and 'END' in o)
    # Signál pro LED na všech 16 výstupech: každý má svoji barvu a jas, časování hlídá board.c na takty
    f = out('tmp', 'signal_led.txt'); col = [(i * 15 + 7, 255 - i * 11, i * 37 % 256) for i in range(16)]; dim = [0, 1, 2, 127, 128, 200, 254, 255] * 2
    ev = [f'{3000 + i * 25} udp rail3 led{i + 1} rgb {b:03d}{g:03d}{r:03d}' for i, (r, g, b) in enumerate(col)] + [f'{3500 + i * 25} udp rail3 led{i + 1} dim {d}' for i, d in enumerate(dim)]
    open(f, 'w').write('\n'.join(ev + ['4100 udp rail3 led16 blk 300', '4700 udp rail3 led16 blk 0'] + ['5000 udp rail3 ao1 9'] * 39 + ['5000 udp rail3 led1 dim 255', '5300 req /health']) + '\n')
    o = simulate('led', 'signal_led', f, 5600); got = {}
    for n, c in re.findall(r'LED (\d+) = (\w+)', o.split("RX 'rail3 ao1 9'")[0]): got[int(n)] = c
    want = {i + 1: ''.join(f'{v * (d + 1) >> 8:02x}' for v in c) for i, (c, d) in enumerate(zip(col, dim))}
    check('signál LED na všech 16 výstupech, barva i jas', got == want and 'LED signal: 0 = 6-6, 1 = 14-14, bit = 20-20' in o and '!!!' not in o)
    check('dýchání mění jas plynule', len(re.findall(r'LED 16 = ', o)) > 20)
    t0, t1 = float(re.search(r"([\d.]+)  RX 'rail3 ao1 9'", o)[1]), float(re.findall(r'([\d.]+)  LED 1 = ', o)[-1])
    check(f'dávka 40 příkazů je hotová do 75 ms ({t1 - t0:.0f} ms)', t1 - t0 < 75 and status('signal_led', 0)['commands'] == 74)
    s = status('rs485_led', 1)
    check('příkazy po RS485', s['ao'][:7] == [11, 22, 0, 0, 55, 0, 77] and s['led'][11] == [3, 2, 1, 40, 1234])
    check('dlouhé a cizí zprávy se zahodí', s['ao'][2:4] == [0, 0] and s['ao'][5] == 0)
    check('čidla se posílají i na RS485', len(re.findall(r"RS485 'rail3 1w[12] ", a)) >= 3)
    check('text zpráv čidel přesně jako dřív, adresa malými písmeny', all(f"'{m}'" in a for m in ('rail3 1w1 261122334455091 22.75 2.51 0.010', 'rail3 1w1 28a1b2c3d41115 19.25')) and not re.search(r"'rail3 1w\d \w*[A-F]", a + o) and all(x['sn'] == x['sn'].lower() for x in q[3]))
    check('interval 1-Wire: výchozí, změna, uložení', s['cycle'] == 60000 and status('rs485_led', 4)['cycle'] == 30000 and status('rs485_led', 6)['cycle'] == 30000)
    check('interval mimo rozsah se odmítne', re.findall(r'<- HTTP/1\.1 (\d+)', a)[2:4] == ['200', '400'])
    t = [float(x) for x in re.findall(r"^\s*([\d.]+)  TX .*'rail3 1w1 26", a, re.M)]
    check(f'čidla v nastaveném intervalu {t}', any(abs(y - x - 30000) < 500 for x, y in zip(t, t[1:])))
    m = status('many_sensors_led', 0)
    check('11 čidel: 10 se čte, upozornění', m['more'] == [1, 0] and sum(x['bus'] == 1 for x in m['sensors']) == 10)
    check('bez chyb paměti a pádů', all('!!!' not in o and 'CRASH' not in o and 'END' in o for o in (a, b)))
    return bad


def led_web(only=()):
    """Webserver LED desky po krocích: přednost příkazů, obsazená spojení, kontrola routeru, stránka z mezipaměti, Modbus při pauze"""
    A = '|Authorization: Basic YWRtaW46VGFqbmUtSGVzbG8gMQ=='; W = A + '|X-Railduino: 1'; PW = 'req /password|X-Railduino: 1|X-New: VGFqbmUtSGVzbG8gMQ=='
    tag = re.search(r'panelTag\[\] PROGMEM = "([^"]+)"', open(os.path.join(ROOT, 'FW/LIBS/RailduinoPanel/panel_page.h')).read())[1]
    page = bytes(int(x) for part in re.findall(r'panelPage2?\[\] PROGMEM = \{(.*?)\};', open(os.path.join(ROOT, 'FW/LIBS/RailduinoPanel/panel_page.h')).read(), re.S) for x in part.replace('\n', '').split(',') if x)
    ee = bytearray(b'\xff' * 4096); ee[1] = 1; ee[200:200 + 41] = b'Lampa'.ljust(41, b'\0'); ee[856:856 + 41] = 'Žaluzie'.encode().ljust(41, b'\0')
    os.makedirs(out('tmp'), exist_ok=True); open(out('tmp/names.eep'), 'wb').write(ee)
    ee = bytearray(b'\xff' * 4096); ee[10:14] = (5000).to_bytes(4, 'little'); open(out('tmp/cycle5.eep'), 'wb').write(ee)
    def run(name, ms, lines, ee=None, **env):
        f = out('tmp', name + '.txt'); open(f, 'w').write('\n'.join(sorted(lines, key=lambda x: int(x.split()[0]))) + '\n'); return simulate('led', name, f, ms, ee, env)
    def body(name, i):
        h, b = open(out('run', name, f'http{i:02d}.out'), 'rb').read().split(b'\r\n\r\n', 1); return h.decode(), b
    def js(name, i): return json.loads(body(name, i)[1])
    mb = lambda f, r, v: f'mb 00 01 00 00 00 06 03 {f:02x} {r >> 8:02x} {r & 255:02x} {v >> 8:02x} {v & 255:02x}'
    B = [f'2500 {PW}', f'3000 req /command?desc=Test{W}']
    T = {
        'web_basic': (9500, [f'2500 {PW}', f'3000 req /{A}', f'3990 req /{A}|If-None-Match: "{tag}"', f'4100 req /status{A}', f'4400 req /names{A}', f'4600 req /command?find=1{W}', f'4800 req /command?desc=Kumb%C3%A1l%20%22A%22{W}',
                             f'5000 req /command?deleteNames=1{W}', f'5400 req /live{A}', f'6500 req /status{A}', f'6800 req /names{A}', f'7000 req /command?led=2&rgb=0a141e{W}', f'7200 req /command?led=99&dim=1{W}', f'7400 req /command?ao=3&val=300{W}',
                             f'7600 req /command?find=0{W}', f'7900 req /status{A}', f'8200 req /nic{A}', f'8400 req /command?led=2&dim=9{A}', f'8700 req /health{A}'], out('tmp/names.eep')),
        'web_crowd': (13500, ['2500 idle x', '2550 idle x', '2600 idle x', '2700 udp rail3 ao1 11', '3000 req /live', '3300 udp rail3 ao2 22', '6500 req /live', '6600 idle x', '9800 req /status', '10500 req /', '10520 vanish x', '10800 udp rail3 ao3 33', '11000 stat x'], None),
        'web_busy': (10000, [f'{3000 + i * 12} udp rail3 ao{i % 12 + 1} {i % 200}' for i in range(300)] + ['4500 req /live', '9000 req /live', '9400 req /health'], None),
        'web_ping': (36000, [f'{3000 + i * 700} req /{"" if i % 6 == 0 else "live"}' for i in range(44)] + [f'{3100 + i * 230} udp rail3 ao{i % 12 + 1} {i % 200}' for i in range(135)] + ['35000 req /health'], None),
        'web_memory': (7500, [f'2500 {PW}', f'3000 req /{"x" * 270}{A}', f'3700 req /{"x" * 270}{A}', '4200 req /status|Authorization: Basic YWRtaW46c3BhdG5lMTIz', f'5000 req /{"x" * 270}|Authorization: Basic YWRtaW46c3BhdG5lMTIz', f'5700 req /password{"x" * 270}{W}|X-Old: VGFqbmUtSGVzbG8gMQ==|X-New: VGFqbmUtSGVzbG8gMQ==', f'6500 req /health{A}'], None),
        'web_login': (12000, [f'2500 {PW}', f'3000 req /health?clear=1{W}'] + [f'{t} req /live|Authorization: Basic YWRtaW46c3BhdG5lMTIz' for t in range(4000, 10500, 1300)] + [f'{3100 + i * 40} udp rail3 ao{i % 12 + 1} {i % 200}' for i in range(200)] + ['11200 req /health' + A], None),
        # Ukládání za běhu: zápis bajtu do EEPROM trvá 3,4 ms a web na něj nesmí čekat
        'web_save': (8500, [f'2500 {PW}', f'3000 req /health?clear=1{W}', f'3400 req /command?oneWireCycle=23000{W}', f'3700 req /command?oneWireCycle=47000{W}', f'4000 req /command?oneWireCycle=12000{W}', f'4400 req /health{A}', f'4600 req /health?clear=1{W}',
                            f'5000 req /command?desc=Nocni%20zkouska%200123456789abcdef{W}', f'5060 req /status{A}', f'5800 req /health{A}', f'6000 req /command?desc=Nocni%20zkouska%20fedcba9876543210{W}', f'6060 req /command?oneWireCycle=38000{W}', f'7000 req /status{A}', f'7400 req /health{A}',
                            # Ikonu si prohlížeč stahuje sám a bez hesla, přihlašovací okno smí otevřít jen stránka
                            '7600 req /favicon.ico', '7800 req /apple-touch-icon.png', '8000 req /'], None),
        # Nedokončený dlouhý požadavek ve chvíli, kdy se posílá nejdelší zpráva čidla (DS2438, 3,6 s). Ve verzi .6 zbylo v desce jen 44 B
        'web_rude': (8000, ['3100 part 800', f'6100 req /{"x" * 700}'] + [f'{t} udp rail3 led2 rgb 001002003' for t in range(3010, 6500, 40)] + ['7000 req /health'], out('tmp/cycle5.eep'), dict(OWD='led')),
        # Kontrolky: počítá se skutečné blikání výstupů. Najít desku má přednost před běžným stavem i pauzou, zpráva ho neruší
        'web_lights': (17500, [f'2500 {PW}', '3200 udp rail3 ao1 5', f'3500 req /command?find=1{W}', '4700 udp rail3 ao1 6', '5000 light 1000', f'5100 req /status{A}', f'5400 req /command?find=0{W}', '8600 light 3000', f'8700 req /status{A}',
                               f'9000 req /pause?min=1{W}', '13200 light 4000', f'13300 req /status{A}', f'13600 req /command?find=1{W}', '15000 light 1000', f'15100 req /status{A}', f'15400 req /command?find=0{W}', f'15700 req /pause?min=0{W}', f'16500 req /status{A}'], None),
        'web_supply': (13000, ['2000 req /status', '6000 req /status', '6100 adc 3 500', '10500 req /status', '10700 req /log?since=0', '10900 udp rail3 ao1 9', '11200 req /status'], None),
        'web_sweep': (9000, [f'2500 {PW}', f'3000 req /live{A}', f'3400 req /command?sweep=4&from=0&to=200&time=2&min=1{W}', f'4400 req /live{A}', f'5400 req /live{A}', f'6400 req /live{A}', '6600 udp rail3 ao4 7', f'6900 req /live{A}', f'7100 req /command?sweep=4&from=0{W}', f'7300 req /command?sweep=5&from=50&to=90&time=9&min=1{W}', f'7600 req /live{A}', f'7900 req /command?sweep=0{W}', f'8200 req /live{A}'], None),
        'web_factory': (19000, ['2200 req /password?reset=1|X-Railduino: 1', f'2500 {PW}', f'3000 req /command?modbus=1{W}', f'3400 req /command?oneWireCycle=30000{W}', f'3600 req /command?desc=Test{W}', f'3900 req /security?masterIP=192.168.50.10{W}', f'4200 req /status{A}', f'4500 req /password?reset=1{W}|X-Old: YWRtaW46c3BhdG5l', f'5000 req /password?reset=1{W}|X-Old: YWRtaW46VGFqbmUtSGVzbG8gMQ==', '18000 req /status'], out('tmp/names.eep')),
        # Obnova tlačítkem reset: 4 stisky, 5 zaseknutí programu ani stisk během blikání nesmějí nic smazat, 5 stisků ano
        'web_button4': (24500, B + [f'{t} reset 2' for t in (4000, 7000, 10000, 13000)] + [f'23500 req /status{A}', f'24000 req /health{A}'], None),
        'web_button5': (25000, B + [f'{t} reset 2' for t in (4000, 7000, 10000, 13000, 16000)] + ['24000 req /status', '24500 req /log?since=0'], None),
        'web_button6': (25000, B + [f'{t} reset 2' for t in (4000, 7000, 10000, 13000, 16000, 19000)] + [f'24000 req /status{A}'], None),
        'web_hang': (64000, B + [f'{t} hang x' for t in (4000, 16000, 28000, 40000, 52000)] + [f'63000 req /status{A}', f'63500 req /health{A}'], None),
        'web_modbus': (7000, [f'2500 {PW}', '3000 ' + mb(6, 90, 120), '3200 ' + mb(3, 90, 1), f'3500 req /pause?min=5{W}', '4200 ' + mb(6, 90, 7), '4400 ' + mb(3, 90, 1), f'4600 req /status{A}', f'4900 req /pause?min=0{W}', f'5300 req /status{A}', '5500 ' + mb(6, 90, 9), f'5800 req /status{A}', f'6300 req /live{A}'], out('tmp/names.eep')),
        'web_router_down': (75000, ['0 noping 1', '3000 req /live', '30000 udp rail3 ao1 5', '50000 req /live', '70000 req /health', '72000 udp rail3 ao2 6', '73000 req /live'], None)}
    bad = 0; L = {}
    def check(text, ok, note=''):
        nonlocal bad
        bad += not ok; print('OK   ' if ok else 'CHYBA', 'web:', text, note if not ok else '', flush=True)
    with ThreadPoolExecutor(os.cpu_count()) as ex:
        for n, o in zip(T, ex.map(lambda k: run(k, *T[k][:3], **(T[k][3] if len(T[k]) > 3 else {})), T)): L[n] = o
    codes = lambda n: re.findall(r'<- HTTP/1\.1 (\d+)', L[n])
    n = 'web_basic'
    check('odpovědi', codes(n) == ['200', '200', '304'] + ['200'] * 9 + ['400', '400', '200', '200', '404', '403', '200'], codes(n))
    try:
        check('stránka došla celá', body(n, 1)[1] == page); check('nezměněná stránka se neposílá znovu', body(n, 2)[1] == b'' and tag in body(n, 2)[0])
        a, b, c = js(n, 3), js(n, 9), js(n, 15)
        check('staré názvy se ukážou a smažou', a['oldNames'] == 2 and js(n, 4)[0] == 'Lampa' and js(n, 4)[16] == 'Žaluzie' and b['oldNames'] == 0 and not any(js(n, 10)))
        check('Najít desku běží a jde vypnout', 28 <= js(n, 8)['find'] <= 30 and c['find'] == 0, (js(n, 8)['find'], c['find']))
        check('popis desky se uloží', b['desc'] == 'Kumbál A', b['desc']); check('DIP přepínače', (a['dip'], a['dipNow'], a['addr']) == (a['dip'], a['dip'], 3) and a['dip'] & 16, a['dip'])
        check('barva z webu, chybné hodnoty beze změny', c['led'][1][:3] == [10, 20, 30] and c['ao'][2] == 0, (c['led'][1], c['ao'][:4]))
        n = 'web_crowd'; check('volná spojení neblokují příkazy ani web', js(n, 0)['ao'][:2] == [11, 22] and 'ao1OCR' in L[n], (codes(n), js(n, 0)['ao'][:3]))
        n = 'web_busy'; check('při spoustě příkazů má web odpovědět 503 a pak se vrátit', codes(n) == ['503', '200', '200'], codes(n)); check('žádný příkaz se neztratil', js(n, 2)['commands'] == 300, js(n, 2)['commands'])
        n = 'web_ping'; h = js(n, len(codes(n)) - 1); g = h['ping']
        check('kontrola routeru s otevřeným webem', g['ok'] >= 3 and g['noReply'] + g['noArp'] + g['wrong'] == 0, g); check('všechny příkazy i odpovědi', h['commands'] == 135 and len(codes(n)) == 45, (h['commands'], len(codes(n))))
        print('       ', dict(maxLoop=h['maxLoop'], longStage=h['longStage'], minFree=h['minFree'], stages=h['stages']))
        n = 'web_memory'; h = js(n, 6); check('dlouhé požadavky a hesla nevyčerpají paměť', codes(n) == ['200', '404', '404', '401', '401', '403', '200'] and h['minFree'] >= 250 and h['heap'] < 400, (codes(n), h['minFree'], h['heap'], h['free']))
        n = 'web_login'; h = js(n, len(codes(n)) - 1)
        check('ověření hesla nezdrží příkazy', codes(n) == ['200', '200'] + ['401'] * 4 + ['429', '200'] and h['commands'] == 200 and h['maxLoop'] <= 25, (codes(n), h['commands'], h['maxLoop'], h['longStage']))
        n = 'web_save'; h = [js(n, i)['stages']['web'] for i in (5, 9, 13)]; x = open(out('run', n, 'ee.out'), 'rb').read(); print('       ', 'web při ukládání (ms):', h)
        check('ukládání nastavení nezdrží příkazy', max(h) <= 12, h)
        check('nastavení se uloží celé', js(n, 8)['desc'].endswith('abcdef') and js(n, 12)['cycle'] == 38000 and int.from_bytes(x[10:14], 'little') == 38000 and x[91:132].rstrip(b'\0') == b'Nocni zkouska fedcba9876543210', (x[10:14], x[91:132]))
        z = [body(n, i)[0] for i in (14, 15, 16)]; check('ikona neotevře přihlašovací okno, stránka ano', codes(n)[14:] == ['401'] * 3 and ['WWW-Authenticate' in y for y in z] == [False, False, True], (codes(n), z))
        n = 'web_rude'; h = json.loads(re.findall(rb'\{"up".*', max((open(out('run', n, x), 'rb').read() for x in os.listdir(out('run', n)) if x.startswith('http')), key=lambda b: b.count(b'"minFree"')))[0])
        check('nedokončené a dlouhé požadavky při čidlech nevyčerpají paměť', h['minFree'] >= 400 and L[n].count("rail3 1w") >= 2, (h['minFree'], h['free'], L[n].count("rail3 1w"))); print('       ', dict(minFree=h['minFree'], free=h['free']))
        n = 'web_modbus'; tx = re.findall(r'TCP TX (.*)', L[n]); check('Modbus: zápis v pauze se odmítne, čtení funguje', len(tx) == 5 and tx[2].split()[7:9] == ['86', '06'] and tx[1].split()[-1] == '78' and tx[3].split()[-1] == '78' and js(n, 5)['ao'][0] == 9, (tx, js(n, 5)['ao'][:2]))
        n = 'web_sweep'; v = [js(n, i) for i in (3, 4, 5, 6)]
        check('rozmítání jede plynule tam a zpátky', abs(v[0]['ao'][3] - 100) < 12 and v[1]['ao'][3] > 185 and abs(v[2]['ao'][3] - 100) < 12 and v[0]['sweep'][:3] == [4, 0, 200] and 55 < v[0]['sweep'][3] < 60, [(x['ao'][3], x['sweep']) for x in v])
        check('příkaz rozmítání ukončí, chybné se odmítne, zastavení vrátí hodnotu', v[3]['ao'][3] == 7 and v[3]['sweep'] == [0] and codes(n)[7] == '400' and 50 <= js(n, 9)['ao'][4] < 60 and js(n, 11)['ao'][4] == 0 and js(n, 11)['sweep'] == [0], (v[3]['ao'], codes(n), js(n, 9)['ao'], js(n, 11)['ao']))
        n = 'web_factory'; a, b = js(n, 6), js(n, 9); k = ('passwordSet', 'modbus', 'cycle', 'desc', 'masterIP', 'oldNames')
        check('základní nastavení chce současné heslo', codes(n)[0] == '403' and codes(n)[7:9] == ['403', '200'], codes(n))
        check('základní nastavení smaže všechno a adresa zůstane', [a[x] for x in k[:5]] == [1, 1, 30000, 'Test', '192.168.50.10'] and [b[x] for x in k] == [0, 0, 60000, '', '0.0.0.0', 0] and b['addr'] == 3 and b['up'] < 14, [[x[y] for y in k] for x in (a, b)])
        kept = lambda n, i: (js(n, i)['passwordSet'], js(n, i)['desc'])
        check('4 stisky resetu ani stisk během blikání nic nesmažou', kept('web_button4', 2) == (1, 'Test') and kept('web_button6', 2) == (1, 'Test') and js('web_button4', 3)['last'] == 'reset button', (kept('web_button4', 2), kept('web_button6', 2), js('web_button4', 3)['last']))
        check('5 stisků resetu obnoví základní nastavení', kept('web_button5', 2) == (0, '') and 'default settings by the button' in body('web_button5', 3)[1].decode(), kept('web_button5', 2))
        check('5 zaseknutí programu za sebou není stisk tlačítka', kept('web_hang', 2) == (1, 'Test') and js('web_hang', 3)['last'].startswith('unexpected restart') and js('web_hang', 3)['restarts'] == 5, (kept('web_hang', 2), js('web_hang', 3)['last'], js('web_hang', 3)['restarts']))
        n = 'web_supply'; check('chybějící 24 V se pozná a příkazy fungují dál', [js(n, i)['supply'] for i in (1, 2, 4)] == [1, 0, 0] and js(n, 1)['light'] == 4 and js(n, 4)['light'] == 5 and '24 V supply' in body(n, 3)[1].decode() and js(n, 4)['ao'][0] == 9 and js(n, 4)['dipNow'] == 19, [(js(n, i)['supply'], js(n, i)['light'], js(n, i)['dipNow']) for i in (0, 1, 2, 4)])
        n = 'web_lights'; g = [(js(n, i)['light'], js(n, i)['find'] > 0, js(n, i)['pause'] > 0) for i in (2, 4, 6, 8, 11)]; c = [(int(x), int(y)) for x, y in re.findall(r'LIGHT blue (\d+) green (\d+)', L[n])]
        check('kontrolky: hlášený stav odpovídá skutečnému blikání i při hledání a pauze', g == [(1, True, False), (1, False, False), (0, False, True), (0, True, True), (1, False, False)] and all(3 <= x <= 5 for x in c[0] + c[3]) and c[1][0] == 3 and c[2][0] == 2, (g, c))
        check('kontrolka hlásí mlčící router', js('web_router_down', 3)['light'] == 3, js('web_router_down', 3)['light'])
        n = 'web_router_down'; h = js(n, 2); check('výpadek routeru: příkazy i web fungují dál', codes(n) == ['200'] * 4 and js(n, 3)['ao'][:2] == [5, 6], codes(n)); print('       ', h['ping'], dict(maxLoop=h['maxLoop'], longStage=h['longStage']))
    except (OSError, KeyError, ValueError, IndexError) as e: check(f'{n}: {type(e).__name__} {e}', False, codes(n))
    check('bez chyb paměti, pádů a vadných pingů', all('!!!' not in o and 'CRASH' not in o and 'END' in o and (' RESET ' not in o or k in ('web_factory', 'web_hang') or 'web_button' in k) for k, o in L.items()), [k for k, o in L.items() if '!!!' in o or ' RESET ' in o or 'END' not in o])
    return bad


# ---------------------------------------------------------------- výpadky proudu
def snapshot(k):
    """Flash v okamžiku, kdy je nový firmware přijatý a začíná kopírování"""
    mid = lambda b: zlib.crc32(re.search(rb'(RAILDUINO-FW:1:\w+:[^;]{1,60});', b)[1]) ^ 0xffffffff
    h = open(os.path.join(ROOT, 'FW/LIBS/RailduinoUpdate/copier.h')).read()
    cop = bytes(int(x) for x in re.search((r'copierCode13' if OLD else r'copierCode\b') + r'\[\] PROGMEM = \{(.*?)\}', h, re.S)[1].replace('\n', '').split(',') if x.strip())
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
    w = re.search(r'WEB RUNS: firmware (\w+)', o); return a, bool(w) and w[1] == 'NEW' and '!!!' not in o and (not OLD or int(re.search(r'green light (\d+)', o)[1]) > 5), re.findall(r'POWER CUT.*', o)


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
    elif a[0] == 'web': sys.exit(bool(led_web(a[1:])))
    elif a[0] == 'scenarios':
        if a[1:] == ['zbytek']: faults = led_web = led_extra = lambda *x: 0   # jdou pustit zvlášť a souběžně
        sys.exit(scenarios())
    elif a[0] == 'led_extra': sys.exit(led_extra())
    elif a[0] == 'faults': sys.exit(faults(a[1:]))
    elif a[0] == 'cuts': sys.exit(cuts())
    elif a[0] == 'soak': sys.exit(soak(*a[1:]))
    elif a[0] in ('upgrades', 'settings', 'wear', 'limits'):
        import robust
        sys.exit(bool(robust.upgrades(a[1:]) if a[0] == 'upgrades' else robust.limits(save=a[1:] == ['ulozit']) if a[0] == 'limits' else getattr(robust, a[0])(*a[1:])))
    elif a[0] == 'release': release()
    elif a[0] == 'bench': sys.exit(subprocess.run([sys.executable, '-u', os.path.join(HERE, 'bench_sim.py'), *a[1:]]).returncode)
    elif a[0] == 'noc': sys.exit(subprocess.run([sys.executable, '-u', os.path.join(HERE, 'noc_sim.py'), *a[1:]]).returncode)
    elif a[0] == 'fuzz': sys.exit(subprocess.run([sys.executable, os.path.join(HERE, 'host/fuzz.py'), *a[1:]]).returncode)
    else: print(__doc__)
