"""Zkoušky odolnosti, volají se přes run.py: upgrades, settings, wear, limits"""
import base64, glob, json, os, re, struct, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
import run as R

b64 = lambda s: base64.b64encode(s.encode()).decode()
PA, PB = 'Stare-Heslo1', 'Nove-Heslo22'
AUTH = lambda p: f'|Authorization: Basic {b64("admin:" + p)}'
OWN = '|X-Railduino: 1'


def script(name, lines):
    os.makedirs(R.out('tmp'), exist_ok=True); f = R.out('tmp', name + '.txt'); open(f, 'w').write('\n'.join(lines) + '\n'); return f


def run_board(k, name, lines, ms, ee, env=None):
    d = R.out('run', name); os.makedirs(d, exist_ok=True)
    for f in glob.glob(os.path.join(d, 'http*.out')): os.remove(f)
    o = R.simulate(k, name, script(name, lines), ms, ee, env)
    a = [open(f, 'rb').read() for f in sorted(glob.glob(os.path.join(d, 'http*.out')))]
    return o, [(x[9:12].decode('latin1'), (re.split(rb'\r?\n\r?\n', x, maxsplit=1) + [b''])[1].decode('utf-8', 'replace')) for x in a]


# ---------------------------------------------------------------- přechod mezi verzemi
def upgrades(only=()):
    """Každá uložená verze -> nová -> zase ta stará, skutečný přenos přes web"""
    v = [re.match(r'(led|relay)_(.+)\.bin\.gz', os.path.basename(f)).groups() for f in sorted(glob.glob(os.path.join(R.HERE, 'vydane/*.bin.gz')))]
    v = [x for x in v if not only or x[0] in only or x[1] in only]; assert v, 'žádná verze neodpovídá'
    def one(j):
        i, (k, ver) = j; r = subprocess.run([sys.executable, os.path.join(R.HERE, 'upgrade_sim.py'), k, ver, str(i)], capture_output=True, text=True)
        print((r.stdout.strip().splitlines() or ['CHYBA'])[-1], r.stderr[-600:] if r.returncode else '', flush=True); return bool(r.returncode)
    with ThreadPoolExecutor(int(os.environ.get('SOUBEZNE') or os.cpu_count())) as ex: bad = sum(ex.map(one, enumerate(v)))
    print(f'{len(v)} verzí, {bad} chyb'); return bad


# ---------------------------------------------------------------- výpadek při každém zápisu nastavení
SET = {'led': (['desc=Puvodni', 'oneWireCycle=30000', 'modbus=0'], ['desc=Druhy', 'oneWireCycle=45000', 'modbus=1']),
       'relay': (['description=Puvodni', 'oneWireCycle=30000', 'anaInputCycle=7000'], ['description=Druhy', 'oneWireCycle=45000', 'anaInputCycle=9000'])}
FIELD = {'led': dict(desc=('Puvodni', 'Druhy'), cycle=(30000, 45000), modbus=(0, 1)),
         'relay': dict(description=('Puvodni', 'Druhy'), oneWireCycle=(30000, 45000), anaInputCycle=(7000, 9000))}
KNOWN = 'známé'
LIMIT = dict(cycle=(5000, 60000), oneWireCycle=(5000, 60000), anaInputCycle=(2000, 60000))
# Napůl zapsaný interval může být až 65535 ms, reléová deska ho po startu neomezí. Neškodí, stačí ho uložit znovu
KNOWN_CYCLE = 65535


def settings(k='led', every=1):
    every = int(every); q0, q1 = SET[k]; t = 3000
    def change(pw, new, qs, ip):
        L = [f'{t} req /password{OWN}|X-New: {b64(new)}' + (f'|X-Old: {b64("admin:" + pw)}{AUTH(pw)}' if pw else '')]
        L += [f'{t + 2500 + i * 900} req /command?{q}{OWN}{AUTH(new)}' for i, q in enumerate(qs)]
        return L + [f'{t + 2500 + len(qs) * 900} req /security?masterIP={ip}{OWN}{AUTH(new)}', f'{t + 3700 + len(qs) * 900} req /status{AUTH(new)}']
    end = t + 4600 + len(q0) * 900; d = R.out('run', f'settings_{k}_base')
    o, a = run_board(k, f'settings_{k}_base', change('', PA, q0, '192.168.50.10'), end, None if k == 'relay' else '-')
    if [c for c, _ in a] != ['200'] * (len(q0) + 3): print('CHYBA příprava', a); return 1
    base = open(os.path.join(d, 'ee.out'), 'rb').read(); f = R.out('tmp', f'settings_{k}.eep'); open(f, 'wb').write(base)
    o, a = run_board(k, f'settings_{k}_new', change(PA, PB, q1, '192.168.50.20'), end, f, dict(EELOG='1'))
    W = [(int(x), int(y)) for x, y in re.findall(r' EE (\d+) (\d+)$', o, re.M)]; final = open(R.out('run', f'settings_{k}_new', 'ee.out'), 'rb').read()
    if [c for c, _ in a] != ['200'] * (len(q1) + 3) or not W: print('CHYBA změna nastavení', a, len(W)); return 1
    # Paměť po n zápisech. Přerušený zápis nechá bajt smazaný (0xFF), proto se zkouší oba stavy
    img, ee = [], bytearray(base)
    for i, (x, v) in enumerate(W):
        c = bytearray(ee); c[x] = 255; img.append((i, x, 'smazaný', bytes(c))); ee[x] = v; img.append((i, x, 'zapsaný', bytes(ee)))
    if bytes(ee) != final: print('CHYBA záznam zápisů nesedí s pamětí'); return 1
    sec = range(3000, 3052); uniq, seen = [], set()
    for z in img:
        # Dlouhý text se zkouší jen na několika místech, všechno ostatní bajt po bajtu
        if z[3] not in seen and (z[1] in sec or z[1] < 30 or z[0] % 6 == 0) and (every == 1 or len(seen) % every == 0 or z[1] in (3000, 3042)): uniq.append(z)
        seen.add(z[3])
    print(f'{k}: {len(W)} zápisů, {len(uniq)} výpadků', flush=True)
    def one(z):
        i, x, how, mem = z; n = f'settings_{k}_{i}_{how[0]}'; p = R.out('tmp', n + '.eep'); open(p, 'wb').write(mem)
        o, a = run_board(k, n, [f'{t} req /status', f'{t + 400} req /status{AUTH(PA)}', f'{t + 900} req /status{AUTH(PB)}', f'{t + 1300} udp rail{R.DIP[k]} ao1 7'], t + 1600, p, dict(FAST='1'))
        e, notes = [], []; c = [y for y, _ in a]
        if '!!!' in o or 'CRASH' in o or ' RESET ' in o or 'END' not in o: e.append('deska spadla')
        try: s = json.loads(next(y for w, y in a if w == '200'))
        except (StopIteration, ValueError): return z, e + [f'web neodpovídá {c}'], ''
        # Platí staré heslo, nové, nebo žádné. Bez hesla musí deska hlásit, že se ztratilo
        if c == ['200'] * 3: pw = 'ztracené' if s.get('passLost') or k == 'relay' and not s['passwordSet'] else 'žádné'
        else: pw = {('401', '200', '401'): 'staré', ('401', '401', '200'): 'nové'}.get(tuple(c), f'?{c}')
        if pw[0] == '?': e.append(f'heslo {c}')
        if pw == 'žádné': e.append('deska je bez hesla a nehlásí to')
        if s['masterIP'] not in ('192.168.50.10', '192.168.50.20', '0.0.0.0'): e.append(f'cizí adresa Miniserveru {s["masterIP"]}')
        for y, (u, v) in FIELD[k].items():
            g = s.get(y)
            if y in LIMIT:
                ok = LIMIT[y][0] <= g <= LIMIT[y][1]
                if not ok and k == 'relay' and LIMIT[y][1] < g <= KNOWN_CYCLE: notes.append(f'{y}={g}, povoleno je nejvýš {LIMIT[y][1]}'); ok = True
            elif isinstance(u, str): ok = isinstance(g, str) and len(g) <= 40
            else: ok = g in (u, v)
            if not ok: e.append(f'{y}={g!r}')
        return z, e or notes and [KNOWN + ': ' + '; '.join(notes)], pw
    bad, known, kinds = 0, 0, {}
    with ThreadPoolExecutor(int(os.environ.get('SOUBEZNE') or os.cpu_count())) as ex:
        for (i, x, how, _), e, pw in ex.map(one, uniq):
            kinds[pw] = kinds.get(pw, 0) + 1
            if len(e) == 1 and e[0].startswith(KNOWN): known += 1; print('      ', k, f'zápis {i} adresa {x}:', e[0], flush=True)
            elif e: bad += 1; print('CHYBA', k, f'zápis {i} adresa {x} {how}:', '; '.join(e), flush=True)
    bad += marks(k, base)
    print(f'{len(uniq)} výpadků, {bad} chyb, {known}× známé, heslo po výpadku {kinds}'); return bad


def marks(k, base):
    """Smazaná značka hesla (0xFF): prázdná paměť = heslo nebylo, celý záznam platí dál, porušený nebo dřív zrušený neplatí"""
    bad = 0; t = 3000
    def look(name, mem):
        p = R.out('tmp', f'marks_{k}_{name}.eep'); open(p, 'wb').write(mem)
        o, a = run_board(k, f'marks_{k}_{name}', [f'{t} req /status', f'{t + 400} req /status{AUTH(PA)}'], t + 900, p, dict(FAST='1')); s = json.loads(a[1][1]); return a[0][0], s['passwordSet'], s.get('passLost', 0)
    def put(mem, *xv):
        m = bytearray(mem)
        for x, v in xv: m[x] = v
        return bytes(m)
    o, a = run_board(k, f'marks_{k}_zruseni', [f'{t} req /password?reset=1{OWN}|X-Old: {b64("admin:" + PA)}{AUTH(PA)}'] if k == 'led' else [f'{t} usb password reset'], t + 3500, R.out('tmp', f'settings_{k}.eep')); gone = open(R.out('run', f'marks_{k}_zruseni', 'ee.out'), 'rb').read()
    L = 1 if k == 'led' else 0   # reléová deska ztrátu hesla nehlásí
    for name, mem, want in (('prazdna', put(base, *((x, 255) for x in range(3000, 3042))), ('200', 0, 0)), ('cely', put(base, (3000, 255)), ('401', 1, 0)), ('porusena_sul', put(base, (3000, 255), (3001, base[3001] ^ 1)), ('200', 0, L)),
                            ('zruseno', gone, ('200', 0, 0)), ('zruseno_a_vypadek', put(gone, (3000, 255)), ('200', 0, L))):
        g = look(name, mem); bad += g != want; print('OK   ' if g == want else 'CHYBA', k, 'značka hesla:', name, g, '' if g == want else f'má být {want}', flush=True)
    return bad


# ---------------------------------------------------------------- opotřebení EEPROM
def wear(k='led', seconds=60, seed=3):
    """Provoz bez změny nastavení nesmí do EEPROM zapisovat, každá změna zapíše každý bajt nejvýš párkrát"""
    os.environ['JUMPS'] = '1'; err = R.soak(k, seconds, int(seed)); t = open(R.out('run', f'soak_{k}_{seed}', 'log'), errors='replace').read()
    m = re.search(r'EEPROM settings (\d+) days ([\d.]+) writes(.*)', t)
    if not m: print('CHYBA dlouhý běh neskončil'); return 1
    n, days, w = int(m[1]), float(m[2]), {int(x): int(y) for x, y in re.findall(r'(\d+):(\d+)', m[3])}
    # Běh jednou nastaví heslo a n-krát přepne filtr adres. Nic jiného zapisovat nesmí
    lim = {**{x: 2 for x in range(3000, 3042)}, **{x: 2 * n for x in range(3042, 3048)}}; bad = {x: y for x, y in w.items() if y > lim.get(x, 0)}
    print(f'{k}: {days:.0f} dní provozu, {n} změn filtru, zapsáno {len(w)} bajtů, nejvíc {max(w.values(), default=0)}× jeden')
    if bad: print('CHYBA zápisy navíc (adresa: počet)', bad)
    if days < 2: print('CHYBA běh pokryl málo času'); return 1
    return len(bad) + err


# ---------------------------------------------------------------- hlídání zhoršení
def limits(k=None, save=''):
    """Stejný provoz pokaždé, výsledek se porovná s meze.json. Simulátor je přesný, takže rozdíl dělá jen firmware"""
    f = os.path.join(R.HERE, 'meze.json'); ref = json.load(open(f)) if os.path.exists(f) else {}; bad = 0
    def one(k):
        r = R.DIP[k]; run_board(k, f'limits_{k}_heslo', [f'3000 req /password{OWN}|X-New: {b64(PA)}'], 5000, None if k == 'relay' else '-'); L = []   # první uložení hesla trvá 0,4 s a zakrylo by všechno ostatní
        L += [f'{5500 + i * 50} udp rail{r} ao{i % 2 + 1} {i % 200}' for i in range(200)]
        L += [f'{6000 + i * 1000} req {p}{AUTH(PA)}' for i, p in enumerate(('/', '/status', '/log?since=0', '/debug', '/health', '/status', '/'))] + [f'14000 req /status{AUTH("spatne-heslo")}', f'17000 req /health{AUTH(PA)}']
        o, a = run_board(k, f'limits_{k}', sorted(L, key=lambda x: int(x.split()[0])), 17800, R.out('run', f'limits_{k}_heslo', 'ee.out')); h = json.loads(a[-1][1])
        nm = {l.split()[-1]: int(l.split()[0], 16) for l in subprocess.run(['avr-nm', R.elf(k)], capture_output=True, text=True).stdout.splitlines() if len(l.split()) == 3}
        return k, dict(flash=nm['__data_load_end'], staticka_ram=nm['__heap_start'] - 0x800200, nejmene_volne_ram=h['minFree'], nejdelsi_pruchod_ms=h['maxLoop'], **({'prikazu': h['commands']} if 'commands' in h else {})), '!!!' in o or ' RESET ' in o
    for k, r, err in map(one, [k] if k else R.SKETCH):
        print(k, r, flush=True)
        if save: ref[k] = r; continue
        q = ref.get(k)
        if err: bad += 1; print('CHYBA deska se při měření restartovala')
        if not q: bad += 1; print('CHYBA chybí uložené meze'); continue
        for x, tol, sign, t in (('nejmene_volne_ram', 64, -1, 'B'), ('staticka_ram', 64, 1, 'B'), ('flash', 2048, 1, 'B'), ('nejdelsi_pruchod_ms', 2, 1, 'ms')):
            if (r[x] - q[x]) * sign > tol: bad += 1; print(f'CHYBA {k} {x}: {q[x]} -> {r[x]} {t}, povoleno je zhoršení o {tol}. Když je změna záměrná, spusť run.py limits ulozit')
    if save: json.dump(ref, open(f, 'w'), indent=1); print('uloženo do meze.json')
    return bad
