# Copyright (C) 2026-2027  Ondřej Hala
# SPDX-License-Identifier: GPL-3.0-or-later
"""Přechod ze starší verze na novou a zpátky přes web, nastavení musí zůstat.  Volá se přes run.py upgrades
python3 upgrade_sim.py led|relay VERZE POŘADÍ"""
import base64, gzip, os, subprocess, sys, threading
k, ver, n = sys.argv[1], sys.argv[2], int(sys.argv[3])
os.environ['OFF'] = str(200 + n * 30); sys.argv = ['x', k, 'rychly']   # každý běh má svoje porty
import bench_sim as S
R, T, K = S.R, S.T, S.K
OUT = os.environ.get('SIM_OUT') or os.path.join(S.HERE, 'out')
d = os.path.join(OUT, 'run', f'upgrade_{k}_{ver}'); os.makedirs(d, exist_ok=True)
old = gzip.open(os.path.join(S.HERE, 'vydane', f'{k}_{ver}.bin.gz')).read(); new = open(os.path.join(OUT, k + '.bin'), 'rb').read()
open(os.path.join(d, 'old.bin'), 'wb').write(old)
addr = '3' if k == 'led' else '15'
env = dict(os.environ, OWD=k, UDPIN=str(S.UI), UDPOUT=str(S.UL), BOOT=os.environ.get('BOOT') or os.path.join(OUT, 'boot.bin'))
if k == 'led': env.update(W5100='1', TXLAG='0.4', PINGLAG='0.6')
log = open(os.path.join(d, 'log'), 'w')
p = subprocess.Popen([os.path.join(OUT, 'board'), os.path.join(d, 'old.bin'), addr, '90000000', '-', '0', '/dev/null', '0', str(S.HT)], cwd=d, stdout=log, stderr=subprocess.STDOUT, env=env)
SET = {'led': ['desc=Stara verze', 'modbus=1', 'oneWireCycle=30000'], 'relay': ['description=Stara verze', 'serialNumber=Zkouska', 'oneWireCycle=30000', 'anaInputCycle=7000']}[k]
KEYS = {'led': ('desc', 'modbus', 'cycle', 'passwordSet', 'masterIP'), 'relay': ('description', 'serialNumber', 'oneWireCycle', 'anaInputCycle', 'passwordSet', 'masterIP')}[k]


def fail(t): print('CHYBA', k, ver, t, flush=True); p.terminate(); sys.exit(1)
def boot(b, want, what):
    end = T.time() + 180 * K
    while T.time() < end:
        try:
            if R.marker(b.info()['fw'])[1] == want: return
        except (OSError, ValueError, KeyError, R.http.client.HTTPException, R.Fail): pass
        T.sleep(2)
    fail(f'{what}: deska se do 3 minut neozvala jako {want}')
def settings(b): s = b.status(); return {x: s[x] for x in KEYS if x in s}


def stuck(): print('CHYBA', k, ver, 'do 45 minut neskončila', flush=True); p.kill(); os._exit(1)
guard = threading.Timer(2700, stuck); guard.daemon = True; guard.start()
try:
    b = R.Board(k, int(addr), '127.0.0.1', 'Tajne-Heslo1', S.HT, S.UI); va, vb = R.marker(old)[1], R.marker(new)[1]
    for _ in range(60):   # první start zapisuje celou EEPROM
        try:
            if b.http('GET', '/password', auth=False, extra={'X-New': base64.b64encode(b.pw.encode()).decode()})[0] == 200: break
        except (OSError, R.http.client.HTTPException): pass
        T.sleep(2)
    else: fail('nejde nastavit heslo')
    boot(b, va, 'první start')
    for q in SET: b.http('GET', '/command?' + q, tries=3)
    if b.http('GET', '/security?masterIP=127.0.0.1', tries=3)[0] != 200: fail('nejde nastavit filtr')
    T.sleep(1 * K); s0 = settings(b)
    if 'Stara' not in str(s0.get('desc', s0.get('description'))) or not s0.get('passwordSet') or s0.get('masterIP') != '127.0.0.1': fail(f'nastavení se neuložilo {s0}')
    for fw, want, what in ((new, vb, 'na novou'), (old, va, 'zpátky')):
        e = R.update(b, fw)
        if e: fail(f'{what}: {e}')
        boot(b, want, what); s = settings(b); bad = {x: (s0[x], s[x]) for x in s0 if x in s and s[x] != s0[x]}
        if bad: fail(f'{what}: změnilo se nastavení {bad}')
        if b.http('GET', '/status', auth=False)[0] != 401: fail(f'{what}: web pustí bez hesla')
    log.flush(); t = open(os.path.join(d, 'log'), errors='replace').read(); w = [l for l in t.splitlines() if '!!!' in l or 'CRASH' in l]
    if w: fail(f'simulátor hlásí {w[:3]}')
    print('OK   ', k, ver, '-> nová ->', ver, s0, flush=True)
except (R.Fail, OSError, ValueError, KeyError, R.http.client.HTTPException) as e: fail(f'{type(e).__name__} {e}')
finally: p.terminate()
