#!/usr/bin/env python3
# Copyright (C) 2026-2027  Ondřej Hala
# SPDX-License-Identifier: GPL-3.0-or-later
"""Testy desek Railduino na stole.  Spusť:  python3 railduino_test.py

Nic se neinstaluje, stačí Python 3.8+. Počítač musí být ve stejné síti (VLAN) jako testovaná deska.
Netestuj desku zapojenou v rozvaděči: test spíná výstupy.
"""
import argparse, base64, getpass, http.client, json, os, random, re, shutil, socket, statistics, subprocess, sys, tempfile, threading, time, zlib

ADDR_RELAY, ADDR_LED = 15, 15            # adresa na DIP přepínačích, LED desku testuj samostatně (jinak --adresa 14)
BENCH_ADDR = {14, 15}                   # jiné adresy program odmítne, aby omylem nespínal desku v provozu
UDP_CMD, UDP_LISTEN = 44444, 55555
CHUNK = 2048
BOOT_ADDR, BOOT_LEN, BOOT_CRC = 0x3E000, 5928, 0x28781D7C

# Rozšířené zapojení: výstup -> vstupy, které se mají sepnout
LOOP = {**{f'ro{i}': [i] + ([16 + i] if i <= 8 else []) for i in range(1, 10)},
        'ho1': [10], 'ho2': [11], 'ho3': [12], 'ro10': [13], 'ro11': [14], 'ro12': [15], 'ho4': [16]}


class Fail(Exception):
    pass


class Operator:
    """Rozhovor s člověkem. V simulaci se nahrazuje."""
    def say(self, t): print(t, flush=True)
    def do(self, t, key=None): input(f'\n👉 {t}\n   [Enter = hotovo] ')
    def yes(self, t, key=None):
        while True:
            a = input(f'\n❓ {t} [a = ano, n = ne, p = přeskočit] ').strip().lower()[:1]
            if a in ('a', 'y'): return True
            if a == 'n': return False
            if a == 'p': return None
    def number(self, t, key=None):
        while True:
            a = input(f'\n❓ {t} (Enter = přeskočit) ').strip().replace(',', '.')
            if not a: return None
            try: return float(a)
            except ValueError: pass
    def hint(self, t, key=None): print(f'\n👉 {t}', flush=True)


class Listener(threading.Thread):
    """Zprávy, které desky posílají (UDP broadcast)"""
    def __init__(self, port):
        super().__init__(daemon=True)
        self.s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        if hasattr(socket, 'SO_REUSEPORT'): self.s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEPORT, 1)
        self.s.bind(('', port)); self.s.settimeout(0.5)
        self.msgs, self.cv = [], threading.Condition()
        self.start()
    def run(self):
        while True:
            try: d, a = self.s.recvfrom(1500)
            except socket.timeout: continue
            except OSError: return
            with self.cv:
                self.msgs.append((time.time(), a[0], d.decode('latin1').strip()))
                if len(self.msgs) > 200000: del self.msgs[:100000]
                self.cv.notify_all()
    def wait(self, rx, since, timeout):
        end, i = time.time() + timeout, 0
        rx = re.compile(rx)
        with self.cv:
            while True:
                for t, ip, m in self.msgs[-3000:]:
                    if t >= since:
                        f = rx.match(m)
                        if f: return t, ip, f
                left = end - time.time()
                if left <= 0: return None
                self.cv.wait(left)


class Board:
    def __init__(self, kind, addr, ip, pw, port=80, udp=UDP_CMD):
        self.kind, self.addr, self.ip, self.pw, self.port, self.udp = kind, addr, ip, pw, port, udp
        self.name = f'rail{addr}'
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    def http(self, method, path, body=None, auth=True, own=True, timeout=12, extra=None, tries=1):
        h = dict(extra or {})
        if own: h['X-Railduino'] = '1'
        if auth: h['Authorization'] = 'Basic ' + base64.b64encode(f'admin:{self.pw if auth is True else auth}'.encode()).decode()
        for n in range(tries):
            try:
                c = http.client.HTTPConnection(self.ip, self.port, timeout=timeout)
                c.request(method, path.replace(' ', '%20'), body, h)
                r = c.getresponse(); d = r.read().decode('utf-8', 'replace'); c.close()
                return r.status, d
            except (OSError, http.client.HTTPException):
                if n == tries - 1: raise
                time.sleep(1)
    def get(self, path, tries=4):
        s, d = self.http('GET', path, tries=tries)
        if s == 401: raise Fail('Deska odmítla heslo.')
        if s != 200: raise Fail(f'{path}: odpověď {s} {d[:80]}')
        return json.loads(d)
    def status(self): return self.get('/status')
    def health(self): return self.get('/health')
    def info(self): return self.get('/update/info')
    def set(self, q):
        s, d = self.http('GET', '/command?' + q, tries=3)
        if s != 200: raise Fail(f'Příkaz {q}: {s} {d[:80]}')
    def cmd(self, c): self.sock.sendto(f'{self.name} {c}'.encode(), (self.ip, self.udp))
    def alive(self, timeout):
        """Čeká, až deska odpoví na webu"""
        end = time.time() + timeout
        while time.time() < end:
            try:
                if self.http('GET', '/health', timeout=3)[0] == 200: return True
            except (OSError, http.client.HTTPException): pass
            time.sleep(1)
        return False


def wait_for(f, timeout, step=0.2):
    end = time.time() + timeout
    while True:
        r = f()
        if r or time.time() > end: return r
        time.sleep(step)


# ---------------------------------------------------------------- firmware
def load_hex(path):
    d = open(path, 'rb').read()
    if d[:1] != b':': return d
    out, hi, end = {}, 0, False
    for l in d.decode('ascii').split():
        b = bytes.fromhex(l[1:])
        if sum(b) & 255: raise Fail(f'Soubor {path} je poškozený.')
        a = b[1] * 256 + b[2]
        if b[3] == 0:
            for i, x in enumerate(b[4:-1]): out[hi + a + i] = x
        elif b[3] == 1: end = True
        elif b[3] == 2: hi = (b[4] * 256 + b[5]) * 16
        elif b[3] == 4: hi = (b[4] * 256 + b[5]) << 16
    if not end: raise Fail(f'Soubor {path} není celý.')
    return bytes(out.get(i, 255) for i in range(max(out) + 1))


def marker(d):
    m = re.search(rb'RAILDUINO-FW:1:(\w+):([^;]{1,60});', d if isinstance(d, bytes) else d.encode())
    return (m[1].decode(), m[2].decode()) if m else (None, None)


def update(b, fw, progress=None, crc=None):
    """Aktualizace přes web, vrací text chyby nebo None"""
    def post(q, body=b''):
        for n in range(6):
            try: return b.http('POST', '/update?' + q, body, timeout=20)
            except (OSError, http.client.HTTPException):
                if n == 5: raise
                time.sleep(1)
    s, d = post(f'begin={len(fw)}&crc={(zlib.crc32(fw) if crc is None else crc):x}')
    if s != 200: return d.strip()
    p = bad = 0
    while p < len(fw):
        s, d = post(f'part={p}', fw[p:p + CHUNK])
        if s == 200: p += CHUNK
        else:
            bad += 1; i = b.info()
            if bad > 5 or i['size'] != len(fw): return d.strip()
            p = i['received']
        if progress: progress(min(p, len(fw)) / len(fw))
    try: s, d = b.http('POST', '/update?finish=1', b'', timeout=20)
    except (OSError, http.client.HTTPException): return None
    return None if s == 200 else d.strip()


def avrdude(port, *args):
    exe = shutil.which('avrdude')
    if not exe: raise Fail('Chybí program avrdude. Na Macu: brew install avrdude')
    r = subprocess.run([exe, '-p', 'atmega2560', '-c', 'wiring', '-P', port, '-b', '115200', '-D', *args], capture_output=True, text=True)
    if r.returncode: raise Fail('avrdude skončil chybou:\n' + r.stderr[-800:])


def usb_check_loader(port, op):
    op.say('Čtu paměť desky přes USB, asi půl minuty...')
    with tempfile.TemporaryDirectory() as t:
        f = os.path.join(t, 'flash.bin'); avrdude(port, '-U', f'flash:r:{f}:r'); d = open(f, 'rb').read()
    ok = any(zlib.crc32(d[BOOT_ADDR:BOOT_ADDR + n].ljust(n, b'\xff')) == c for n, c in ((BOOT_LEN, BOOT_CRC), (7454, 0x14A27E35)))  # druhý je z roku 2013
    op.say('✅ Zavaděč je známý, aktualizace přes web bude fungovat.' if ok else
           '⚠️ Zavaděč je jiný, než čekám. Aktualizaci přes web na téhle desce nepoužívej a dej mi vědět.')
    return ok


# ---------------------------------------------------------------- testy
class Suite:
    def __init__(self, b, lis, op, a):
        self.b, self.lis, self.op, self.a, self.results = b, lis, op, a, []
    def run(self, name, f):
        self.op.say(f'\n━━ {name}')
        t = time.time()
        try: r = f(); ok, note = (None, r[1]) if isinstance(r, tuple) else (True, r or '')
        except Fail as e: ok, note = False, str(e)
        except (OSError, http.client.HTTPException, ValueError) as e: ok, note = False, f'Deska neodpovídá správně ({type(e).__name__}: {e})'
        self.results.append((name, ok, note, time.time() - t))
        self.op.say(('✅ ' if ok else '❌ ' if ok is False else '⏭  ') + name + (f': {note}' if note else ''))
        return ok
    SKIP = (None, 'přeskočeno')

    # ---- společné
    def t_info(self):
        i, h = self.b.info(), self.b.health()
        kind, ver = marker(i['fw'])
        if kind != self.b.kind: raise Fail(f'Na desce je firmware pro {kind}.')
        if h['minFree'] < 500: raise Fail(f'Málo volné paměti: {h["minFree"]} B')
        return f'firmware {ver}, IP {self.b.ip}, nejméně volné RAM {h["minFree"]} B'
    def t_security(self):
        b = self.b
        for what, want, kw in (('bez hesla', 401, dict(auth=False)), ('se špatným heslem', 401, dict(auth='spatne-heslo-1')), ('bez hlavičky', 403, dict(own=False))):
            s, _ = b.http('GET', '/command?description=x' if b.kind == 'relay' else '/command?desc=x', tries=3, **kw)
            if s != want: raise Fail(f'Příkaz {what} vrátil {s} místo {want}.')
        me = b.get('/log?since=0')['next']
        s, d = b.http('GET', '/security?masterIP=192.0.2.77', tries=3)
        if s != 200: raise Fail('Filtr IP nejde nastavit.')
        try:
            before = self.reg()
            b.cmd('ro1 on' if b.kind == 'relay' else 'ao1 77'); time.sleep(1)
            if self.reg() != before: raise Fail('Deska poslechla počítač, i když měl filtr povolit jinou adresu.')
        finally: b.http('GET', '/security?masterIP=', tries=5)
        rows = b.get(f'/log?since={me}')['rows']
        if not any(r[0] == 2 for r in rows): raise Fail('Odmítnutý příkaz není v ladicím výpisu.')
        return 'heslo, hlavička i filtr IP fungují'
    def reg(self):
        s = self.b.status()
        return (s['relays'], s['hssPWM'], s['lssPWM'], s['anaOuts']) if self.b.kind == 'relay' else (s['led'], s['ao'])
    def off(self):
        if self.b.kind == 'relay':
            for i in range(1, 13): self.b.cmd(f'ro{i} off'); time.sleep(.03)
            for i in range(1, 5): self.b.cmd(f'ho{i} off'); self.b.cmd(f'lo{i} off'); time.sleep(.03)
            for i in (1, 2): self.b.cmd(f'ao{i} 0')
        else:
            for i in range(1, 13): self.b.cmd(f'ao{i} 0'); time.sleep(.03)
            for i in range(1, 17): self.b.cmd(f'led{i} rgb 0'); time.sleep(.03)
        time.sleep(.5)
    def t_pause(self):
        b = self.b; on, key = ('ro2 on', lambda: b.status()['relays'][1]) if b.kind == 'relay' else ('ao2 200', lambda: b.status()['ao'][1])
        self.off()
        if b.http('GET', '/pause?min=5', tries=3)[0] != 200: raise Fail('Pauza nejde zapnout.')
        try:
            b.cmd(on); time.sleep(1)
            if key(): raise Fail('Výstup se během pauzy změnil.')
        finally: b.http('GET', '/pause?min=0', tries=5)
        if not wait_for(key, 4): raise Fail('Příkaz z pauzy se po skončení neprovedl.')
        self.off(); return 'příkaz počkal a po pauze se provedl'
    def t_restart(self):
        b = self.b; r0 = b.health()['restarts']
        t = time.time(); b.cmd('rst'); time.sleep(1.5)
        if not b.alive(60): raise Fail('Deska se po restartu do minuty neozvala.')
        h = b.health()
        if h['restarts'] != r0 + 1 or h['last'] != 'requested restart': raise Fail(f'Restart je zapsaný jinak: {h["last"]}')
        return f'zpět za {time.time() - t:.0f} s'
    def t_power(self):
        self.op.do('Odpoj desce napájení, počkej 5 sekund a zapoj ho.', 'power')
        t = time.time()
        if not self.b.alive(90): raise Fail('Deska se po zapnutí neozvala.')
        h = self.b.health()
        if h['last'] != 'power on': self.op.say(f'   (deska hlásí: {h["last"]})')
        st = self.reg()
        if self.b.kind == 'relay' and (any(st[0]) or any(st[1])): raise Fail('Po zapnutí jsou některé výstupy sepnuté.')
        return f'naběhla, od potvrzení {time.time() - t:.0f} s'
    def t_lan(self):
        b = self.b; r0, u0 = b.health()['restarts'], b.health()['up']
        self.op.do('Vytáhni síťový kabel z desky.', 'lan0')
        self.op.say(f'   Čekám {self.a.vypadek} s...'); time.sleep(self.a.vypadek)
        self.op.do('Zapoj síťový kabel zpátky.', 'lan1')
        t = time.time()
        if not b.alive(120): raise Fail('Deska se po zapojení kabelu neozvala.')
        h = b.health()
        if h['restarts'] != r0 or h['up'] < u0: raise Fail(f'Deska se během výpadku restartovala ({h["last"]}).')
        b.cmd('ro1 on' if b.kind == 'relay' else 'ao1 100')
        if not wait_for(lambda: (b.status()['relays'][0] if b.kind == 'relay' else b.status()['ao'][0]), 5): raise Fail('Po obnovení sítě deska neposlouchá příkazy.')
        self.off(); return f'síť zpět za {time.time() - t:.0f} s, bez restartu'
    def t_onewire(self):
        b, op = self.b, self.op
        relay = b.kind == 'relay'
        if relay: b.set('oneWireCycle=5000')
        def sensors():
            s = b.status()
            return {x['sn']: x for x in (s['ds18b20'] + s['ds2438'] if relay else s['sensors'])}
        found = sensors()
        if not found:
            op.do('Připoj čidla Dallas (viz návod: 5V, 1W, GND). Potom desku restartuju, čidla se hledají jen při startu.', 'ow1')
            self.t_restart(); found = sensors()
        if not found: raise Fail('Deska nenašla žádné čidlo. Zkontroluj zapojení.')
        wait1 = 40 if relay else 100
        def fresh(sn, since): return self.lis.wait(rf'{b.name} 1w\d? {sn} (-?[\d.]+)', since, wait1)
        temps = {}
        for sn in found:
            m = fresh(sn, time.time() - 5)
            if not m: raise Fail(f'Čidlo {sn} neposlalo teplotu.')
            temps[sn] = float(m[2][1])
            if not -10 < temps[sn] < 50: raise Fail(f'Čidlo {sn} hlásí {temps[sn]} °C.')
        op.say('   ' + ', '.join(f'{k}: {v} °C' for k, v in temps.items()))
        op.hint('Zahřej jedno čidlo v prstech, nejdéle 3 minuty.', 'warm')
        t0, end, warm = time.time(), time.time() + 180, None
        while time.time() < end and not warm:
            for sn in found:
                m = self.lis.wait(rf'{b.name} 1w\d? {sn} (-?[\d.]+)', t0, .3)
                last = [x for x in self.lis.msgs[-500:] if x[0] > t0 and f' {sn} ' in x[2]]
                if last and float(last[-1][2].split()[3]) > temps[sn] + 1: warm = sn, float(last[-1][2].split()[3])
        if not warm: raise Fail('Teplota žádného čidla se nezvedla o 1 °C.')
        op.say(f'   Čidlo {warm[0]} se ohřálo na {warm[1]} °C.')
        op.do('Odpoj vodič 1W (data) od desky.', 'ow0')
        if not wait_for(lambda: all(x['err'] for x in sensors().values()), wait1 * 2, 2): raise Fail('Deska neoznačila odpojená čidla jako chybná.')
        t = time.time(); quiet = self.lis.wait(rf'{b.name} 1w', t, 12 if relay else 60)
        if quiet: raise Fail(f'Deska posílá teplotu i bez čidla: {quiet[2][0]}')
        op.do('Připoj vodič 1W zpátky.', 'ow1')
        if not wait_for(lambda: not any(x['err'] for x in sensors().values()), wait1 * 2, 2): raise Fail('Čidla se po připojení neozvala.')
        if relay: b.set('oneWireCycle=30000')
        return f'{len(found)} čidel, odpojení i návrat správně'
    def t_update(self):
        b, op, d = self.b, self.op, self.a.firmware
        def fw(n): return load_hex(os.path.join(d, n))
        k = 'rele' if b.kind == 'relay' else 'LED'
        try: a, c, wrong = fw(f'{k}.hex'), fw(f'{k}_zkusebni.hex'), fw(('LED' if k == 'rele' else 'rele') + '.hex')
        except FileNotFoundError as e: return None, f'chybí soubor {e.filename}'
        cur = marker(b.info()['fw'])[1]
        first, second = (c, a) if marker(a)[1] == cur else (a, c) if marker(c)[1] == cur else (c, a)
        sent = [0]
        def bar(p): # příkazy musí fungovat i během přenosu
            print(f'\r   odesláno {p * 100:3.0f} %', end='', flush=True)
            for _ in range(5): b.cmd(f'ao1 {sent[0] % 50}'); sent[0] += 1
            if p >= 1 and b.kind == 'led':
                time.sleep(1); got = b.health()['commands'] - before
                if got != sent[0]: raise Fail(f'Během přenosu deska provedla {got} příkazů z {sent[0]}.')
                op.say(f'\n   Během přenosu prošlo všech {got} příkazů.')
        e = update(b, wrong[:65536]); print()
        if not e or 'another module' not in e: raise Fail(f'Deska neodmítla firmware pro jinou desku ({e}).')
        e = update(b, first[:20480], crc=1); print()
        if not e or 'checksum' not in e: raise Fail(f'Deska neodmítla poškozený firmware ({e}).')
        op.say('   Cizí i poškozený firmware odmítla. Teď skutečná aktualizace.')
        for n, img in enumerate((first, second)):
            want = marker(img)[1]; sent[0] = 0; before = b.health().get('commands', 0); e = update(b, img, bar); print()
            if e: raise Fail(e)
            if n: op.hint('Teď desku VYPNI ze zásuvky, po 5 sekundách zapni. Aktualizace má pokračovat sama.', 'cut')
            t = time.time(); op.say('   Deska přepisuje firmware, asi 20 až 60 s...'); time.sleep(3)
            def new():
                try: return marker(b.info()['fw'])[1] == want
                except (OSError, Fail, ValueError, http.client.HTTPException): return False
            if not wait_for(new, 180, 2): raise Fail('Nový firmware se neozval do 3 minut. Zkus desku vypnout a zapnout, jinak ji nahraj přes USB.')
            op.say(f'   ✅ běží {want} (za {time.time() - t:.0f} s)' + (' i přes výpadek napájení' if n else ''))
        return 'tam i zpět, jednou s výpadkem napájení'

    # ---- reléová deska
    def t_relays_ear(self):
        while True:
            self.op.hint('Poslouchej: relé 1 až 12 postupně sepnou a rozepnou, po jedné sekundě.', 'ear'); time.sleep(2)
            for i in range(1, 13):
                print(f'\r   relé {i:2d}', end='', flush=True); self.b.cmd(f'ro{i} on'); time.sleep(.6)
                if not self.b.status()['relays'][i - 1]: print(); raise Fail(f'Relé {i} se podle desky nesepnulo.')
                self.b.cmd(f'ro{i} off'); time.sleep(.4)
            print()
            r = self.op.yes('Cvaklo všech 12 relé (12× sepnutí a rozepnutí)?', 'clicks')
            if r is None: return self.SKIP
            if r: return
            if not self.op.yes('Pustit znovu?', 'again'): raise Fail('Některé relé necvaklo.')
    def t_inputs_touch(self):
        self.op.hint('Drátkem od +24 V (VCC) se postupně dotkni svorek I1 až I24. Pořadí je jedno, stačí půl sekundy. Konec: všech 24 nebo 5 minut.', 'touch')
        t0, seen = time.time(), {}
        while len(seen) < 24 and time.time() < t0 + 300:
            for t, _, m in list(self.lis.msgs[-400:]):
                f = re.match(rf'{self.b.name} di(\d+) 1$', m)
                if f and t > t0 and int(f[1]) not in seen:
                    seen[int(f[1])] = t; print(f'\r   funguje {len(seen)}/24, chybí: {" ".join(str(i) for i in range(1, 25) if i not in seen)}          ', end='', flush=True)
            time.sleep(.1)
        print()
        if len(seen) < 24: raise Fail('Neozvaly se vstupy ' + ', '.join(f'I{i}' for i in range(1, 25) if i not in seen))
        time.sleep(1.5)
        if any(self.b.status()['digInputs']): raise Fail('Některý vstup zůstal sepnutý.')
        return '24 z 24'
    def t_analog(self):
        b = self.b; b.set('anaInputCycle=2000')
        try:
            worst = 0
            for v in (0, 64, 128, 192, 255):
                for i in (1, 2): b.cmd(f'ao{i} {v if i == 1 else 255 - v}')
                want = [v / 255 * 1023, (255 - v) / 255 * 1023]; err = [100, 100]; got = [0, 0]
                def near():
                    nonlocal err, got
                    got = b.status()['anaInputs']; err = [(g - w) / 1023 * 100 for g, w in zip(got, want)]
                    return max(map(abs, err)) <= self.a.tolerance
                time.sleep(2.5)
                if not wait_for(near, 6, .5):
                    i = 0 if abs(err[0]) > abs(err[1]) else 1
                    raise Fail(f'AO{i + 1} na {want[i] / 102.3:.1f} V, ale AI{i + 1} měří {got[i] / 102.3:.1f} V.')
                worst = max(worst, *map(abs, err))
        finally: b.set('anaInputCycle=10000'); self.off()
        return f'největší odchylka {worst:.1f} %'
    def t_high_wire(self):
        b = self.b
        for i in range(1, 5):
            self.op.hint(f'Propoj drátkem H{i} s libovolným vstupem I1–I24.', f'h{i}')
            end, ok = time.time() + 120, 0
            while time.time() < end and ok < 3:
                t = time.time(); b.cmd(f'ho{i} on'); on = self.lis.wait(rf'{b.name} di(\d+) 1$', t, 1.2)
                t = time.time(); b.cmd(f'ho{i} off'); off = on and self.lis.wait(rf'{b.name} di{on[2][1]} 0$', t, 1.2)
                ok = ok + 1 if off else 0
            if ok < 3: raise Fail(f'H{i} nesepnul žádný vstup.')
            self.op.say(f'   ✅ H{i}')
        return 'H1 až H4 spínají'
    def t_low(self):
        b = self.b; bad = []
        for i in range(1, 5):
            b.cmd(f'lo{i} on')
            v = self.op.number(f'L{i} je sepnutý. Kolik voltů naměříš mezi V+ (červená) a L{i} (černá)?', f'l{i}')
            b.cmd(f'lo{i} off')
            if v is None: return self.SKIP
            if not v > 9: bad.append(f'L{i} {v} V')
        if bad: raise Fail('Neseplo: ' + ', '.join(bad))
        return 'L1 až L4 spínají'
    def t_pwm(self):
        b = self.b; b.cmd('ho1_pwm 128'); f = self.op.number('H1 má mít poloviční výkon. Kolik voltů (stejnosměrně) naměříš mezi H1 a GND?', 'pwm')
        vcc = self.op.number('A kolik mezi V+ a GND?', 'vcc') if f is not None else None
        b.cmd('ho1 off')
        if f is None or vcc is None: return self.SKIP
        if not .35 < f / vcc < .65: raise Fail(f'{f} V z {vcc} V není polovina.')
        return f'{f / vcc * 100:.0f} % napětí'
    def di(self): return self.b.status()['digInputs']
    def t_loop_map(self):
        b = self.b; self.off(); time.sleep(1.5); base = self.di()
        if any(base): raise Fail('Všechny výstupy jsou vypnuté, ale sepnuté jsou vstupy ' + ', '.join(f'I{i + 1}' for i, x in enumerate(base) if x))
        bad = []
        for o, ins in LOOP.items():
            want = [1 if i + 1 in ins else 0 for i in range(24)]
            b.cmd(o + ' on'); ok = wait_for(lambda: self.di() == want, 3); got = self.di()
            b.cmd(o + ' off'); ok2 = wait_for(lambda: not any(self.di()), 3)
            if not ok: bad.append(f'{o}: čekám {",".join("I%d" % i for i in ins)}, sepnuto {",".join("I%d" % (i + 1) for i, x in enumerate(got) if x) or "nic"}')
            elif not ok2: bad.append(f'{o} nejde vypnout')
        if bad: raise Fail('; '.join(bad))
        return f'{len(LOOP)} výstupů a 24 vstupů, každý zvlášť'
    def t_latency(self):
        b, ds, lost = self.b, [], 0
        for n in range(self.a.cykly):
            o = random.choice(list(LOOP)); i = LOOP[o][0]
            for v, w in (('on', 1), ('off', 0)):
                t = time.time(); b.cmd(f'{o} {v}'); m = self.lis.wait(rf'{b.name} di{i} {w}$', t, 3)
                if m: ds.append((m[0] - t) * 1000)
                else:
                    lost += 1
                    if self.di()[i - 1] != w: self.off(); raise Fail(f'{o} {v}: výstup nereagoval (pokus {n + 1}).')
                time.sleep(.05)
            if n % 20 == 0: print(f'\r   cyklus {n}/{self.a.cykly}', end='', flush=True)
        print()
        if lost > len(ds) * .02: raise Fail(f'{lost} hlášení vstupů nedorazilo.')
        return f'{len(ds)} sepnutí, reakce v průměru {statistics.mean(ds):.0f} ms, nejdéle {max(ds):.0f} ms' + (f', {lost} hlášení se ztratilo v síti' if lost else '')
    def t_pulses(self):
        b = self.b; b.set('pulseSendCycle=2000'); b.set('pulseOnDI10=1')
        try:
            b.cmd('ho1_pwm 128'); time.sleep(3); t = time.time(); vals = []
            for _ in range(3):
                m = self.lis.wait(rf'{b.name} di10 (\d+)$', t, 6)
                if not m: raise Fail('Počítání pulzů nic neposlalo.')
                vals.append(int(m[2][1])); t = m[0] + .01
        finally: b.cmd('ho1 off'); b.set('pulseOnDI10=0'); b.set('pulseSendCycle=10000')
        hz = statistics.mean(vals[1:]) / 2
        if not 440 < hz < 540: raise Fail(f'PWM má mít 490 Hz, naměřeno {hz:.0f} Hz.')
        return f'{hz:.0f} Hz (má být 490)'
    def t_stress(self, minutes=None):
        """Náhodné příkazy, web a kontrola vstupů proti výstupům"""
        b = self.b; minutes = minutes or self.a.minuty; self.off(); h0 = b.health(); end = time.time() + minutes * 60
        want, n, checks, web, last, worst = {o: 0 for o in LOOP}, 0, 0, 0, 0, None
        relay = b.kind == 'relay'; ao = [0] * 12
        while time.time() < end:
            for _ in range(random.randint(5, 40)):
                if relay:
                    o = random.choice(list(LOOP)); v = random.randint(0, 1); want[o] = v; b.cmd(f'{o} {"on" if v else "off"}')
                else: i = random.randrange(12); ao[i] = random.randrange(256); b.cmd(f'ao{i + 1} {ao[i]}')
                n += 1; time.sleep(random.choice((.01, .03, .1)))
            if random.random() < .3: b.http('GET', random.choice(('/', '/debug', '/log?since=0', '/health')), tries=5); web += 1
            if random.random() < .1: b.sock.sendto(bytes(random.randrange(256) for _ in range(random.randrange(1, 200))), (b.ip, b.udp))
            if relay and self.a.zapojeno:
                exp = [0] * 24
                for o, v in want.items():
                    for i in LOOP[o]: exp[i - 1] |= v
                ok = wait_for(lambda: self.di() == exp, 5)
            elif relay:
                r = lambda: b.status(); ok = wait_for(lambda: [want[f'ro{i}'] for i in range(1, 13)] == r()['relays'], 5)
            else: ok = wait_for(lambda: b.status()['ao'] == ao, 5)
            if not ok:
                st = b.status(); has = {**{f'ro{i + 1}': x for i, x in enumerate(st['relays'])}, **{f'ho{i + 1}': x for i, x in enumerate(st['hss'])}} if relay else {}
                bad = [f'{o} má být {"zapnutý" if v else "vypnutý"}' for o, v in want.items() if relay and has[o] != v] or [f'vstupy {self.di()}, čekám {exp}' if relay and self.a.zapojeno else f'AO {st.get("ao")}, čekám {ao}']
                raise Fail(f'Po {n} příkazech stav nesouhlasí: ' + ', '.join(bad))
            checks += 1
            if time.time() - last > 60:
                last = time.time(); h = b.health(); worst = h
                with open(self.a.zaznam, 'a') as f: f.write(json.dumps({'t': int(last), 'n': n, **h}) + '\n')
                if h['restarts'] != h0['restarts']: raise Fail(f'Deska se restartovala: {h["last"]}')
                print(f'\r   zbývá {(end - last) / 60:.0f} min, {n} příkazů, volná RAM {h["free"]} B, nejméně {h["minFree"]} B, nejdelší průchod {h["maxLoop"]} ms   ', end='', flush=True)
        print(); self.off(); h = b.health()
        if h['heap'] > h0['heap'] + 300: raise Fail(f'Obsazená paměť vzrostla z {h0["heap"]} na {h["heap"]} B.')
        return f'{n} příkazů, {checks} kontrol, {web} stránek, bez restartu, obsazená paměť {h0["heap"]} → {h["heap"]} B'

    # ---- LED deska
    def t_led_ao(self):
        b = self.b
        for i in range(1, 13):
            b.cmd(f'ao{i} 128')
            v = self.op.number(f'Kolik voltů naměříš na výstupu AO{i}? Má být 5 V.', f'lao{i}')
            b.cmd(f'ao{i} 0')
            if v is None: return (None, 'přeskočeno') if i == 1 else f'změřeno {i - 1} z 12 výstupů'
            if not 4.6 < v < 5.4: raise Fail(f'AO{i} má {v} V místo 5 V.')
        return '12 výstupů, 5 V'
    def t_led_strip(self):
        r = self.op.yes('Máš po ruce LED pásek nebo modul WS2811?', 'strip')
        if not r: return self.SKIP
        for i in range(1, 17):
            if not self.op.yes(f'Připoj ho na výstup LED {i}. Je připojený? (p = další už nezkoušet)', f'strip{i}'): return f'vyzkoušeno {i - 1} z 16 výstupů' if i > 1 else self.SKIP
            for c, n in ((255, 'červená'), (255000, 'zelená'), (255000000, 'modrá')): self.b.cmd(f'led{i} rgb {c}'); time.sleep(1)
            self.b.cmd(f'led{i} rgb 255255255'); self.b.cmd(f'led{i} blk 1000'); time.sleep(4); self.b.cmd(f'led{i} blk 0'); self.b.cmd(f'led{i} rgb 0')
            r = self.op.yes('Svítila postupně červená, zelená, modrá a pak bílá plynule dýchala?', 'colors')
            if not r: raise Fail(f'LED {i} nesvítila správně.')
        return '16 výstupů'

    def report(self, title):
        ok = sum(r[1] is True for r in self.results); bad = sum(r[1] is False for r in self.results); skip = sum(r[1] is None for r in self.results)
        lines = [f'# {title}', '', time.strftime('%d. %m. %Y %H:%M') + f', {self.b.name}, {self.b.ip}', '', f'**{ok} v pořádku, {bad} chyb, {skip} přeskočeno**', '', '| Test | Výsledek | Poznámka |', '|---|---|---|']
        lines += [f'| {n} | {"OK" if r else "CHYBA" if r is False else "přeskočeno"} | {t} |' for n, r, t, _ in self.results]
        try: lines += ['', '```', json.dumps(self.b.health()), json.dumps(self.b.info()), '```']
        except Exception: pass
        f = f'vysledek_{self.b.name}_{time.strftime("%Y-%m-%d_%H%M")}.md'
        open(f, 'w', encoding='utf-8').write('\n'.join(lines) + '\n')
        self.op.say(f'\n{"✅" if not bad else "❌"} {ok} v pořádku, {bad} chyb, {skip} přeskočeno. Zapsáno do {f}')
        return bad


def find(kind, addr, lis, a, op):
    """Najde desku podle hlášení v síti, LED desku i prohledáním sítě"""
    if a.ip: return a.ip
    op.say(f'Hledám desku rail{addr}...')
    since = time.time() - 60
    m = lis.wait(rf'rail{addr} ', since, 15 if kind == 'relay' else 3)
    if m: return m[1]
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.connect(('192.0.2.1', 9)); net = s.getsockname()[0].rsplit('.', 1)[0]; found = []
    def probe(i):
        try:
            c = http.client.HTTPConnection(f'{net}.{i}', a.http_port, timeout=2); c.request('GET', '/status'); r = c.getresponse(); d = r.read().decode('utf-8', 'replace')
            if r.getheader('WWW-Authenticate', '').find('Railduino') >= 0 or '"passwordSet"' in d: found.append(f'{net}.{i}')
        except (OSError, http.client.HTTPException): pass
    ts = [threading.Thread(target=probe, args=(i,), daemon=True) for i in range(1, 255)]
    [t.start() for t in ts]; [t.join(6) for t in ts]
    raise Fail(f'Deska rail{addr} se neozvala.' + (f' V síti {net}.x odpovídají Railduina: {", ".join(found)}. Spusť program znovu s --ip a správnou adresou.' if found else ' Zkontroluj napájení, kabel a DIP přepínače.'))


def connect(kind, lis, a, op):
    addr = a.adresa or (ADDR_RELAY if kind == 'relay' else ADDR_LED)
    if addr not in BENCH_ADDR and not a.opravdu: raise Fail(f'rail{addr} může být deska v provozu. Na stole nastav DIP přepínačem adresu {ADDR_RELAY if kind == "relay" else ADDR_LED}.')
    b = Board(kind, addr, find(kind, addr, lis, a, op), a.heslo, a.http_port, a.udp_port)
    s, d = b.http('GET', '/status', auth=False, tries=5)
    if not b.pw: b.pw = getpass.getpass('Heslo desky (nová deska: vymysli si ho, 8–30 znaků bez diakritiky): ')
    if s == 200:
        s, d = b.http('GET', '/password', auth=False, extra={'X-New': base64.b64encode(b.pw.encode()).decode()}, tries=3)
        if s != 200: raise Fail(d.strip())
        op.say('Heslo je nastavené, jméno je admin.')
    s, d = b.http('GET', '/status', tries=3)
    if s != 200: raise Fail('Heslo nesouhlasí.' if s == 401 else d.strip())
    st = json.loads(d); got = st.get('addr', addr)
    if got != addr: raise Fail(f'Na {b.ip} je deska s adresou {got}, ne {addr}.')
    if ('relays' in st) != (kind == 'relay'): raise Fail('Na téhle adrese je jiný typ desky.')
    return b


def quick(s):
    r = s.run
    r('Spojení a firmware', s.t_info); r('Heslo a filtr IP', s.t_security); r('Pauza Miniserveru', s.t_pause)
    if s.b.kind == 'relay':
        r('Relé poslechem', s.t_relays_ear); r('Digitální vstupy dotykem', s.t_inputs_touch); r('Výstupy H1–H4', s.t_high_wire)
        r('Analogové výstupy do vstupů', s.t_analog); r('Výstupy L1–L4 multimetrem', s.t_low)
    else: r('Analogové výstupy multimetrem', s.t_led_ao); r('LED výstupy', s.t_led_strip)
    r('Čidla Dallas', s.t_onewire); r('Restart příkazem', s.t_restart); r('Vypnutí napájení', s.t_power)
    r('Aktualizace přes web', s.t_update)


def extended(s):
    r = s.run; relay = s.b.kind == 'relay'
    r('Spojení a firmware', s.t_info); r('Heslo a filtr IP', s.t_security); r('Pauza Miniserveru', s.t_pause)
    if relay:
        s.a.zapojeno = r('Každý výstup do svého vstupu', s.t_loop_map)
        if not s.a.zapojeno: s.op.say('   Oprav zapojení podle návodu a spusť test znovu. Pokračuju bez propojení.')
        else: r('Rychlost reakce', s.t_latency); r('Pulzní vstup a PWM', s.t_pulses)
        r('Analogové výstupy do vstupů', s.t_analog); r('Výstupy L1–L4 multimetrem', s.t_low); r('PWM multimetrem', s.t_pwm)
    else: r('Analogové výstupy multimetrem', s.t_led_ao); r('LED výstupy', s.t_led_strip)
    r('Čidla Dallas', s.t_onewire); r('Vytažený síťový kabel', s.t_lan); r('Restart příkazem', s.t_restart); r('Vypnutí napájení', s.t_power)
    r('Aktualizace přes web', s.t_update); r(f'Zátěž {s.a.minuty:g} minut', s.t_stress)


def night(s):
    if s.b.kind == 'relay': s.a.zapojeno = s.run('Každý výstup do svého vstupu', s.t_loop_map)
    s.run(f'Zátěž {s.a.hodiny:g} hodin', lambda: s.t_stress(s.a.hodiny * 60))


def main(op=None, argv=None):
    op = op or Operator()
    p = argparse.ArgumentParser(description='Testy desek Railduino na stole')
    p.add_argument('test', nargs='?', choices=['rychly', 'rozsireny', 'noc', 'usb', 'aktualizace'])
    p.add_argument('--led', action='store_true', help='testuje se LED deska (jinak reléová)')
    p.add_argument('--ip'); p.add_argument('--adresa', type=int); p.add_argument('--heslo', default=os.environ.get('RAILDUINO_HESLO', ''))
    p.add_argument('--port', help='USB port pro nahrání, například /dev/cu.usbserial-1410 nebo COM3')
    p.add_argument('--firmware', default=os.path.join(os.path.dirname(os.path.abspath(__file__)), 'firmware'))
    p.add_argument('--minuty', type=float, default=15); p.add_argument('--hodiny', type=float, default=8); p.add_argument('--cykly', type=int, default=200)
    p.add_argument('--vypadek', type=float, default=60, help='délka výpadku sítě v sekundách'); p.add_argument('--tolerance', type=float, default=5)
    p.add_argument('--opravdu', action='store_true', help=argparse.SUPPRESS); p.add_argument('--http-port', type=int, default=80, help=argparse.SUPPRESS)
    p.add_argument('--udp-port', type=int, default=UDP_CMD, help=argparse.SUPPRESS); p.add_argument('--listen-port', type=int, default=UDP_LISTEN, help=argparse.SUPPRESS)
    a = p.parse_args(argv); a.zapojeno = False; a.zaznam = f'zaznam_{time.strftime("%Y-%m-%d_%H%M")}.jsonl'
    if not a.test:
        op.say('1  nahrát firmware přes USB (první krok)\n2  rychlý test, asi 20 minut\n3  rozšířený test s propojenými svorkami, asi hodina\n4  noční zátěž, 8 hodin')
        a.test = {'1': 'usb', '2': 'rychly', '3': 'rozsireny', '4': 'noc'}.get(input('Volba: ').strip()) or sys.exit('Neznámá volba.')
        a.led = input('Deska: r = reléová, l = LED: ').strip().lower().startswith('l')
    kind = 'led' if a.led else 'relay'
    try:
        if a.test == 'usb':
            if not a.port: a.port = input('USB port (Mac: ls /dev/cu.usb*): ').strip()
            usb_check_loader(a.port, op); f = os.path.join(a.firmware, 'LED.hex' if a.led else 'rele.hex')
            if marker(load_hex(f))[0] != kind: raise Fail('Soubor s firmwarem je pro jinou desku.')
            op.do(f'Nahraju {os.path.basename(f)}. Je připojená opravdu {"LED" if a.led else "reléová"} deska?', 'usb'); op.say('Nahrávám, asi minutu...')
            avrdude(a.port, '-U', f'flash:w:{f}:i'); op.say('✅ Nahráno.'); return 0
        lis = Listener(a.listen_port); b = connect(kind, lis, a, op); s = Suite(b, lis, op, a)
        try:
            if a.test == 'aktualizace': s.run('Aktualizace přes web', s.t_update)
            else: {'rychly': quick, 'rozsireny': extended, 'noc': night}[a.test](s)
        except KeyboardInterrupt: op.say('\nPřerušeno.')
        try: s.off()
        except Exception: pass
        return s.report({'rychly': 'Rychlý test', 'rozsireny': 'Rozšířený test', 'noc': 'Noční zátěž', 'aktualizace': 'Aktualizace'}[a.test] + (' LED desky' if a.led else ' reléové desky'))
    except Fail as e: op.say(f'❌ {e}'); return 1
    except (OSError, http.client.HTTPException) as e: op.say(f'❌ Spojení selhalo: {e}'); return 1


if __name__ == '__main__':
    try: sys.exit(1 if main() else 0)
    except (KeyboardInterrupt, EOFError): print('\nKonec.')
