#!/usr/bin/env python3
# Copyright (C) 2026-2027  Ondřej Hala
# SPDX-License-Identifier: GPL-3.0-or-later
"""Noční zkouška LED desky bez obsluhy. Stačí Python 3.8+, nic se neinstaluje.

  python3 noc_led.py --ip ADRESA_DESKY --hodiny 8 --slozka vysledky
  python3 noc_led.py --ip ADRESA_DESKY --zkouska          zkrácený průchod všech částí, asi 6 minut
  … --aktualizace firmware                                 úplně nakonec i aktualizace přes web tam a zpět

Pouští se jen na desku na stole: adresa 14 nebo 15 a LED firmware od 22122026.8. Před každou částí se to znovu ověří.
Konec předem: Ctrl+C, SIGTERM nebo soubor STOP ve složce s výsledky. Na konci vždy vypne výstupy.
Aktualizace potřebuje vedle sebe railduino_test.py a složku se soubory LED.hex, LED_zkusebni.hex a rele.hex. LED.hex musí být
přesně firmware, který na desce běží, jinak se nic nenahraje. Když se nepovede, může deska čekat na nahrání přes USB, proto je poslední.
Výsledky ve složce: souhrn.md (průběžně) a prubeh.log pro čtení, surová data pro další vývoj:
  zaznam.jsonl   měření částí, stav desky /status před každou částí a diagnostika /health po 15 s
  vypis.tsv      ladicí výpis z paměti desky: čas, druh, odesílatel, délka, text, číslo
  zpravy.tsv     všechno, co deska rozeslala po síti
Při částech „Web zavřený“ a „Klid“ se deska schválně nečte, jinak by neměřily to, co mají.
"""
import argparse, base64, gzip, http.client, json, os, random, re, secrets, signal, socket, sys, threading, time, urllib.parse

ALLOWED = {14, 15}
MIN_VER = 22122026.8
LOOP_MAX, WEB_MAX, RAM_MIN = 250, 12, 350      # ms, ms, B
VCC_MIN = 4500                                 # mV, pod tím deska nic neukládá
ALERT = 'gateway|re-init|unexpected|failed|failure|too low|dropped|damaged|missing|default settings'   # události, které se v noci nemají stát


class Problem(Exception): pass
class Stop(BaseException): pass
class Abort(Exception): pass


class Night:
    def __init__(s, a):
        s.a = a; s.k = a.pomalu; os.makedirs(a.slozka, exist_ok=True)
        s.t0 = time.time(); s.end = s.t0 + a.hodiny * 3600
        s.udp = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.lock = threading.Lock(); s.results = []; s.events = []; s.msgs = {}; s.gaps = []; s.since = 0; s.auth = None; s.mac = None
        s.expect_restart = 0; s.health = []; s.lost_contact = 0; s.silent = False; s.reading = threading.Lock(); s.missed = 0; s.sent = 0; s.odd = []; s.stopping = False; s.st = []; s.st_gaps = []
        s.pwfile = os.path.join(a.slozka, 'heslo'); s.logf = open(os.path.join(a.slozka, 'prubeh.log'), 'a', buffering=1); s.raw = open(os.path.join(a.slozka, 'zaznam.jsonl'), 'a', buffering=1)
        s.dump = open(os.path.join(a.slozka, 'vypis.tsv'), 'a', buffering=1); s.net = open(os.path.join(a.slozka, 'zpravy.tsv'), 'a', buffering=1)
        if os.path.exists(s.pwfile): s.auth = 'Basic ' + base64.b64encode(b'admin:' + open(s.pwfile, 'rb').read().strip()).decode()   # deska už heslo z minula má
        threading.Thread(target=s.listen, daemon=True).start()

    # ------------------------------------------------------------ výpis
    def say(s, t):
        l = time.strftime('%d.%m. %H:%M:%S ') + t; print(l, flush=True); s.logf.write(l + '\n')
    def rec(s, kind, **d): s.raw.write(json.dumps(dict(t=round(time.time(), 2), kind=kind, **d), ensure_ascii=False) + '\n')
    def check_stop(s):
        if s.stopping or os.path.exists(os.path.join(s.a.slozka, 'STOP')): raise Stop()
    def nap(s, sec):
        e = time.time() + sec
        while time.time() < e: s.check_stop(); time.sleep(min(.5, max(0, e - time.time())))

    # ------------------------------------------------------------ zprávy desky (UDP broadcast)
    def listen(s):
        u = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); u.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        try: u.bind(('', s.a.port_zprav))
        except OSError as e: s.say(f'Zprávy desky nejdou poslouchat ({e}), čidla se nehodnotí.'); return
        while True:
            d, a = u.recvfrom(1500); m = re.match(rf'rail{s.a.adresa} 1w(\d) (\S+)(?: (\S+))?', d.decode('latin1'))
            if a[0] == s.a.ip or s.a.simulator: s.net.write(f'{time.time():.2f}\t{d.decode("latin1").strip()!r}\n')
            if a[0] != s.a.ip and not s.a.simulator: continue
            x = re.fullmatch(rf'rail{s.a.adresa} st (\d+) (\d+) (\d+) (\d+) (\d+)', d.decode('latin1').strip())
            if x:   # stavová zpráva: bity, vadná čidla, mV, doba běhu v s, počet restartů
                now = time.time()
                with s.lock:
                    if s.st and now - s.st[-1][0] > 75 * s.k and now - s.expect_restart > 100 * s.k: s.st_gaps.append((now, now - s.st[-1][0]))
                    s.st.append((now, *map(int, x.groups())))
            if not m: continue
            now = time.time(); k = m[1] + ' ' + m[2]
            try: good = -30 < float(m[3]) <= 85
            except (TypeError, ValueError): good = False
            if not good: s.odd.append(f'{k}: {m[3]}')
            with s.lock:
                if k in s.msgs and now - s.msgs[k][0] > 100 * s.k and now - s.expect_restart > 130 * s.k: s.gaps.append((now, k, now - s.msgs[k][0]))
                s.msgs[k] = (now, s.msgs.get(k, (0, 0))[1] + 1)

    # ------------------------------------------------------------ deska
    def http(s, path, own=False, auth=True, timeout=8, tries=1, headers=None):
        h = dict(headers or {})
        if own: h['X-Railduino'] = '1'
        if auth and s.auth: h['Authorization'] = s.auth
        for n in range(tries):
            try:
                c = http.client.HTTPConnection(s.a.ip, s.a.port_web, timeout=timeout * s.k); c.request('GET', path, headers=h)
                r = c.getresponse(); d = r.read(); c.close(); return r.status, d
            except (OSError, http.client.HTTPException):
                if n == tries - 1: raise
                time.sleep(1)
    def js(s, path, **kw):
        kw.setdefault('tries', 4)
        for _ in range(8):
            c, d = s.http(path, **kw)
            if c != 503: break
            time.sleep(1.5)
        if c != 200: raise Problem(f'{path}: odpověď {c}')
        return json.loads(d.decode('utf-8', 'replace'))
    def change(s, path):
        c, d = s.http(path, own=True, tries=3)
        if c != 200: raise Problem(f'{path}: odpověď {c} {d[:60]!r}')
    def cmd(s, c):
        s.udp.sendto(f'rail{s.a.adresa} {c}'.encode(), (s.a.ip, s.a.port_prikazu)); s.sent += 1
    def guard(s):
        """Jen správná deska na stole, jinak konec"""
        d = s.js('/status', tries=6); v = re.search(r'LED \S+ (\d+\.\d+)', d.get('ver', ''))
        if d.get('addr') != s.a.adresa or s.a.adresa not in ALLOWED: raise Stop(f'Na {s.a.ip} je deska s adresou {d.get("addr")}, čekám {s.a.adresa}. Končím.')
        if not v or float(v[1]) < MIN_VER: raise Stop(f'Na desce je firmware {d.get("ver")}, potřebuji LED {MIN_VER} nebo novější. Končím.')
        if s.mac not in (None, d['mac']): raise Stop('Na adrese se ozvala jiná deska. Končím.')
        s.mac = d['mac']; s.rec('status', **{k: v for k, v in d.items() if k not in ('masterIP', 'lastCommandIP')}); return d
    def password(s):
        """Heslo je jen v souboru ve složce s výsledky, nikam se nevypisuje"""
        if os.path.exists(s.pwfile):
            s.auth = 'Basic ' + base64.b64encode(b'admin:' + open(s.pwfile, 'rb').read().strip()).decode()
            if s.http('/live', tries=4)[0] == 401: raise Stop('Deska nepřijala heslo ze souboru. Smaž ho přes USB příkazem password reset, nebo oprav soubor.')
        if s.js('/live')['passwordSet']: return
        pw = secrets.token_urlsafe(12); f = os.open(s.pwfile, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600); os.write(f, pw.encode()); os.close(f)
        c, _ = s.http('/password', own=True, auth=False, tries=2, headers={'X-New': base64.b64encode(pw.encode()).decode()})
        if c != 200: raise Stop(f'Heslo nejde nastavit ({c}).')
        s.auth = 'Basic ' + base64.b64encode(b'admin:' + pw.encode()).decode(); s.say(f'Nastaveno zkušební heslo, je v souboru {s.pwfile}. Zruší ho 5 stisků resetu (smažou i ostatní nastavení) nebo příkaz password reset přes USB.')
    def new_password(s):
        """Změna hesla. Nové je v souboru dřív, než ho deska dostane, takže se neztratí ani při přerušení"""
        pw = secrets.token_urlsafe(12); f = s.pwfile + '.nove'; d = os.open(f, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600); os.write(d, pw.encode()); os.close(d)
        new = 'Basic ' + base64.b64encode(b'admin:' + pw.encode()).decode(); old = s.auth
        with s.reading:   # čtení diagnostiky by se starým heslem zamklo přihlášení
            try: c = s.http('/password', own=True, headers={'X-Old': old[6:], 'X-New': base64.b64encode(pw.encode()).decode()})[0]
            except (OSError, http.client.HTTPException) as e: c = type(e).__name__   # odpověď se mohla ztratit, rozhodne zkouška nového hesla
            for _ in range(8):
                r = s.http('/live', auth=False, headers={'Authorization': new}, tries=4)[0]
                if r != 503: break
                time.sleep(1.5 * s.k)
            if r != 200: raise Problem(f'nové heslo neplatí (změna {c}, přihlášení {r})')
            s.auth = new; os.replace(f, s.pwfile)
        r = s.http('/live', auth=False, headers={'Authorization': old}, tries=4)[0]
        if r != 401: raise Problem(f'staré heslo po změně: odpověď {r} místo 401')
    def off(s):
        for i in range(1, 13): s.cmd(f'ao{i} 0'); time.sleep(.03)
        for i in range(1, 17):
            for c in ('rgb 0', 'dim 0', 'blk 0'): s.cmd(f'led{i} {c}'); time.sleep(.03)
    def back(s, limit):
        t = time.time()
        while time.time() - t < limit * s.k:
            s.check_stop()
            try:
                if s.http('/live', timeout=3)[0] in (200, 503): return time.time() - t
            except (OSError, http.client.HTTPException): pass
            time.sleep(1)
        return None
    def restart(s, how='rst', before=None):
        r0 = s.js('/health')['restarts']; s.expect_restart = time.time()
        if before: before()
        if how == 'rst': s.cmd('rst')
        else: s.change('/reboot')
        t = time.time(); time.sleep(3 * s.k)
        if s.back(90) is None: raise Problem('po restartu se do 90 s neozvala')
        t = time.time() - t; h = s.js('/health'); s.expect_restart = time.time(); s.since = 0
        if h['restarts'] != (r0 + 1) % 65536 or h['last'] != 'requested restart': raise Problem(f'restart zapsaný jinak: {h["last"]}, {r0} → {h["restarts"]}')
        return t

    # ------------------------------------------------------------ měření jedné části
    def pump(s, rate, sec, scene=0):
        """Příkazy pravidelně jako z Miniserveru, vrací počet"""
        n, t = 0, time.time(); nxt = t; rnd = random.Random(int(t))
        while time.time() - t < sec:
            if n % 20 == 0: s.check_stop()
            i = rnd.randrange(3); s.cmd(f'led{rnd.randint(1, 16)} rgb {rnd.randint(0, 20):03d}{rnd.randint(0, 20):03d}{rnd.randint(0, 20):03d}' if i == 0 else f'led{rnd.randint(1, 16)} dim {rnd.randint(0, 40)}' if i == 1 else f'ao{rnd.randint(2, 12)} {rnd.randint(0, 255)}')
            n += 1; d = t + n / rate - time.time()
            if scene and time.time() >= nxt:   # scéna: všechny výstupy naráz, k tomu příkaz pro cizí desku a nesmysl
                nxt = time.time() + scene; v = rnd.randint(0, 40)
                for i in range(1, 17): s.cmd(f'led{i} dim {v}')
                for i in range(2, 13): s.cmd(f'ao{i} {v}')
                for x in (b'rail%d ao2 200' % (29 - s.a.adresa), bytes(range(200))): s.udp.sendto(x, (s.a.ip, s.a.port_prikazu))
            if d > 0: time.sleep(d)
        return n
    def lag(s, n=10):
        """Za jak dlouho je příkaz provedený podle desky (včetně dotazu na web)"""
        r = []
        for i in range(n):
            v = random.randint(1, 255); t = time.time(); s.cmd(f'ao1 {v}')
            while s.js('/live')['ao'][0] != v:
                if time.time() - t > 5 * s.k: raise Problem(f'příkaz ao1 {v} se do 5 s neprovedl')
            r.append((time.time() - t) * 1000); time.sleep(.1)
        return sorted(r)
    def measured(s, work, loss=0.0, loop=LOOP_MAX, web=WEB_MAX):
        """Spustí práci s příkazy a zkontroluje, že se nic neztratilo a program nikde nečekal"""
        s.http('/health', tries=4); s.change('/health?clear=1'); a = s.js('/health'); sent0 = s.sent
        extra = work() or {}; time.sleep(1.5 * s.k)
        h = s.js('/health'); got, sent = (h['commands'] - a['commands']) % 2**32, s.sent - sent0
        r = dict(odeslano=sent, provedeno=got, nejdelsi_pruchod=h['maxLoop'], cast=h['longStage'], web_krok=h['stages']['web'], min_ram=h['minFree'], smycek=h['loops'], ping={k: h['ping'][k] - a['ping'][k] for k in ('ok', 'noArp', 'noReply', 'wrong', 'pointers', 'noSocket', 'cancelled')}, web={k: h['web'][k] - a['web'][k] for k in h['web']}, **extra)
        s.rec('mereni', **r); s.last = r; bad = []
        if h['up'] < a['up'] or h['restarts'] != a['restarts']: bad.append(f'deska se restartovala ({h["last"]})')
        elif sent - got > sent * loss: bad.append(f'ztraceno {sent - got} z {sent} příkazů')
        elif got > sent: bad.append(f'provedeno o {got - sent} víc, než se poslalo (posílá příkazy ještě někdo jiný?)')
        if h['maxLoop'] > loop * s.k: bad.append(f'program čekal {h["maxLoop"]} ms v části {h["longStage"]}')
        if h['stages']['web'] > web * s.k: bad.append(f'web zdržel {h["stages"]["web"]} ms v kuse')
        if h['minFree'] < RAM_MIN and h['minFree'] < a['minFree']: bad.append(f'volná paměť klesla na {h["minFree"]} B')
        if h['flash'][0] == 2: bad.append('firmware v paměti je poškozený')
        if h['vccMin'] < min(a['vccMin'], VCC_MIN): bad.append(f'5 V kleslo na {h["vccMin"]} mV')
        t = f'{got}/{sent} příkazů, nejdelší průchod {h["maxLoop"]} ms ({h["longStage"]}), web {h["stages"]["web"]} ms, min. RAM {h["minFree"]} B' + ''.join(f', {k} {v}' for k, v in extra.items())
        if bad: raise Problem('; '.join(bad) + ' | ' + t)
        return t
    def watch(s):
        """Události z paměti desky a její stav, průběžně celou noc"""
        with s.reading: s.read(True)
    def collect(s):
        """Vlákno: ladicí výpis po 2 s (deska si pamatuje jen posledních pár desítek zpráv), diagnostika po 15 s"""
        n = 0
        while not s.stopping:
            time.sleep(2 * s.k); n += 1
            if s.silent or not s.mac or time.time() - s.expect_restart < 8 * s.k: continue
            with s.reading: s.read(n % 7 == 0)
    def read(s, health):
        try:
            d = s.js(f'/log?since={s.since}', tries=1, timeout=5)
            if d['next'] < s.since: s.since = 0; d = s.js('/log?since=0', tries=1)
            if s.since and d['first'] > s.since: s.missed += d['first'] - s.since
            base = time.time() - d['now'] / 1000
            for r in d['rows']:
                s.dump.write('\t'.join(map(str, (round(base + r[1] / 1000, 2), *r[:1], *r[2:]))) + '\n')
                if r[0] == 6:
                    s.events.append((base + r[1] / 1000, r[4])); s.rec('udalost', text=r[4])
                    if re.search(ALERT, r[4]): s.say('⚠️ Událost desky: ' + r[4])
            s.since = max(d['next'], (d['rows'][-1][5] + 1) if d['rows'] else 0)
            if health: h = s.js('/health', tries=1); s.health.append((time.time(), h)); s.rec('stav', **h)
        except (OSError, http.client.HTTPException, ValueError, Problem) as e: s.lost_contact += 1; s.rec('bez_odpovedi', chyba=str(e) or type(e).__name__)

    # ------------------------------------------------------------ provoz webu
    def browser(s, stop, stat, page=True, every=1.0):
        """Jedna otevřená stránka: načtení, přehled po 5 s, výpis po 1 s"""
        n, since = 0, 0
        while not stop.is_set():
            try:
                t = time.time(); c, d = s.http('/' if page and n % 60 == 0 else '/health' if n % 5 == 2 else '/live' if n % 5 == 0 else f'/log?since={since}', timeout=6)
                stat['ok' if c == 200 else str(c)] = stat.get('ok' if c == 200 else str(c), 0) + 1; stat.setdefault('_ms', []).append((time.time() - t) * 1000)
                if c == 200 and d[:7] == b'{"now":': since = json.loads(d.decode('utf-8', 'replace'))['next']
            except (OSError, http.client.HTTPException, ValueError): stat['bez_odpovedi'] = stat.get('bez_odpovedi', 0) + 1
            n += 1; stop.wait(every)
    def rude(s, stop, stat):
        """Nezdvořilí klienti: prázdná spojení, půlka požadavku, zavření uprostřed stránky, nesmysly"""
        rnd = random.Random(5)
        while not stop.is_set():
            k = rnd.randrange(5); c = None
            try:
                c = socket.create_connection((s.a.ip, s.a.port_web), timeout=3 * s.k)
                if k == 0: stop.wait(3)
                elif k == 1: c.sendall(b'GET /sta'); stop.wait(2)
                elif k == 2: c.sendall(b'GET / HTTP/1.1\r\n' + (f'Authorization: {s.auth}\r\n' if s.auth else '').encode() + b'\r\n'); c.recv(500); c.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, b'\1\0\0\0\0\0\0\0')
                elif k == 3: c.sendall(b'GET /' + b'x' * 3000 + b' HTTP/1.1\r\nX: ' + b'y' * 3000 + b'\r\n\r\n'); c.recv(100)
                else: c.sendall(bytes(rnd.randrange(256) for _ in range(200)) + b'\r\n\r\n'); c.recv(100)
                stat['zlych'] = stat.get('zlych', 0) + 1
            except OSError: stat['zlych_odmitnuto'] = stat.get('zlych_odmitnuto', 0) + 1
            finally:
                if c: c.close()
            stop.wait(.3)
    def with_web(s, clients, rude, rate, sec):
        def work():
            stop, stat, th = threading.Event(), {}, []
            for i in range(clients): th.append(threading.Thread(target=s.browser, args=(stop, stat), daemon=True))
            for i in range(rude): th.append(threading.Thread(target=s.rude, args=(stop, stat), daemon=True))
            for t in th: t.start(); time.sleep(.2)
            try: s.pump(rate, sec)
            finally:
                stop.set()
                for t in th: t.join(15 * s.k)
            ms = sorted(stat.pop('_ms', [])); out = {'web_' + k: v for k, v in stat.items()}
            if ms: out['web_median_ms'] = round(ms[len(ms) // 2]); out['web_max_ms'] = round(ms[-1])
            return out
        return work

    # ------------------------------------------------------------ části
    def alone(s, f):
        s.silent = True
        with s.reading: pass
        try: return f()
        finally: s.silent = False
    def p_closed(s): return s.alone(lambda: s.measured(lambda: s.pump(10, s.sec(180)) and None))
    def p_open(s): return s.measured(s.with_web(1, 0, 10, s.sec(180)))
    def p_two(s): return s.measured(s.with_web(3, 0, 10, s.sec(120)))
    def p_rude(s): return s.measured(s.with_web(1, 3, 10, s.sec(180)))
    def p_lag(s): r = s.lag(10 if s.a.zkouska else 40); return f'příkaz a dotaz: medián {r[len(r) // 2]:.0f} ms, nejvíc {r[-1]:.0f} ms'
    def p_burst(s):
        out = []
        for rate in (50, 100, 200, 400):
            t = s.measured(lambda: s.pump(rate / s.k, s.sec(20)) and None, loss=0 if rate <= 100 else 1); out.append(f'{rate}/s: ' + t.split(',')[0]); s.back(20)
        return '; '.join(out)
    def p_cycle(s):
        """Různý interval čidel: přijde z každého čidla tolik zpráv, kolik má?"""
        out, was = [], s.js('/status')['cycle']; s.cycle = was
        try:
            for c, sec in ((5000, 120), (10000, 120), (60000, 200)):
                s.change(f'/command?oneWireCycle={c}'); s.nap(s.sec(10))
                with s.lock: a = {k: v[1] for k, v in s.msgs.items()}
                t0 = time.time(); t = s.measured(s.with_web(1, 0, 20, s.sec(sec))); took = time.time() - t0
                with s.lock: b = {k: v[1] - a.get(k, 0) for k, v in s.msgs.items()}
                # Jeden krok měření trvá 2 s, s víc čidly je skutečné kolo delší než nastavené
                want = int(took / s.k / max(c / 1000, 4 * len(b) + 2)) - 1
                bad = [f'{k}: {n} zpráv, čekal jsem aspoň {want}' for k, n in b.items() if n < want]
                if bad: raise Problem(f'interval {c // 1000} s: ' + '; '.join(bad))
                out.append(f'{c // 1000} s: zpráv {", ".join(map(str, b.values())) or "žádné, bez čidel"}, průchod {s.last["nejdelsi_pruchod"]} ms')
        finally: s.restore()
        return '; '.join(out)
    def restore(s):
        if getattr(s, 'cycle', None): s.change(f'/command?oneWireCycle={s.cycle}'); s.cycle = None
    def p_max(s):
        """Hledá maximum desky. Ztráta tu není chyba, chyba je restart, zaseknutí nebo když se deska nevrátí do normálu"""
        safe, top, out, clean = 0, 0, [], True
        for rate in (100, 200, 250, 300, 350, 400, 800, 3200):
            t0 = time.time(); s.measured(lambda: s.pump(rate / s.k, s.sec(15)) and None, loss=1, loop=2000); r = s.last; done = r['provedeno'] / max(.1, time.time() - t0 - 1.5 * s.k) * s.k
            top = max(top, done); out.append(f'{rate}/s ztráta {100 * (r["odeslano"] - r["provedeno"]) / r["odeslano"]:.1f} % ({r["nejdelsi_pruchod"]} ms)')
            clean = clean and r['provedeno'] == r['odeslano']; safe = rate if clean else safe
            if s.back(30) is None: raise Problem(f'po {rate}/s se deska do 30 s neozvala')
        s.measured(lambda: s.pump(10 / s.k, s.sec(20)) and None); r = s.lag(10)
        return f'beze ztráty do {safe}/s, nejvíc provedeno asi {top:.0f}/s; {"; ".join(out)}; po zátěži zase v pořádku, příkaz a dotaz {r[len(r) // 2]:.0f} ms'
    def p_storm(s):
        """Všechno naráz: 50 příkazů/s, scéna každé 2 s, čidla po 5 s, tři stránky a dva nezdvořilí klienti"""
        s.cycle = s.js('/status')['cycle']
        try:
            s.change('/command?oneWireCycle=5000')
            def work():
                stop, stat = threading.Event(), {}
                th = [threading.Thread(target=f, args=(stop, stat), daemon=True) for f in (s.browser, s.browser, s.browser, s.rude, s.rude)]
                for t in th: t.start()
                try: s.pump(50 / s.k, s.sec(600), scene=2 * s.k)
                finally:
                    stop.set()
                    for t in th: t.join(15 * s.k)
                stat.pop('_ms', None); return {'web_' + k: v for k, v in stat.items()}
            t = s.measured(work, loss=.01)
        finally: s.restore()
        s.measured(lambda: s.pump(10 / s.k, s.sec(20)) and None); r = s.lag(10)
        return t + f'; potom zase v pořádku, příkaz a dotaz {r[len(r) // 2]:.0f} ms'
    def p_pause(s):
        s.cmd('ao2 10'); time.sleep(.7 * s.k); s.change('/pause?min=5')
        try:
            s.cmd('ao2 99'); time.sleep(.7 * s.k); a = s.js('/live')['ao'][1]
            if a != 10: raise Problem(f'výstup se během pauzy změnil na {a}')
        finally: s.change('/pause?min=0')
        time.sleep(1.5 * s.k); a = s.js('/live')['ao'][1]
        if a != 99: raise Problem(f'příkaz z pauzy se po ní neprovedl (ao2 = {a})')
        return 'příkaz počkal a po pauze se provedl'
    def new82(s):
        """Umí deska novinky z .8.2?"""
        v = re.search(r'LED \S+ (\d+)\.(\d+)(?:\.(\d+))?', s.js('/status')['ver']); return tuple(int(x or 0) for x in v.groups()) >= (22122026, 8, 2)
    def wait_st(s, ok, limit, what):
        """Čeká na stavovou zprávu, která přišla po zavolání a splní podmínku"""
        t = time.time(); n = len(s.st)
        while time.time() - t < limit * s.k:
            for m in s.st[n:]:
                if ok(m): return m
            s.nap(.2)
        raise Problem(f'{what}: zpráva do {limit} s nepřišla, poslední {s.st[-1][1:] if s.st else "žádná"}')
    def p_state(s):
        """Stavová zpráva pro Miniserver: každou minutu i při provozu, sedí s deskou, pozastavení hlásí hned a zase odvolá"""
        if not s.new82(): return 'tahle verze stavovou zprávu nemá'
        seen = []
        def f():
            for _ in range(1 if s.a.zkouska else 3): seen.append(s.wait_st(lambda m: True, 70, 'pravidelná zpráva'))
        r = s.measured(s.side(f, 10, 1)); h = s.js('/health'); m = seen[-1]
        if m[1] or m[2]: raise Problem(f'deska hlásí závadu: bity {m[1]}, vadná čidla {m[2]}')
        if abs(m[3] - h['vcc']) > 150 or m[5] != h['restarts']: raise Problem(f'zpráva {m[1:]} nesedí s deskou: {h["vcc"]} mV, restartů {h["restarts"]}')
        g = [(b[0] - a[0]) / s.k for a, b in zip(seen, seen[1:])]
        if any(not 55 < x < 66 for x in g) or any(b[4] <= a[4] for a, b in zip(seen, seen[1:])): raise Problem(f'zprávy nechodí po minutě: {[round(x) for x in g]} s')
        s.change('/pause?min=5'); t = time.time()
        try: s.wait_st(lambda m: m[1] == 64, 12, 'pozastavení'); a = (time.time() - t) / s.k
        finally: s.change('/pause?min=0')
        t = time.time(); s.wait_st(lambda m: m[1] == 0, 12, 'konec pozastavení'); b = (time.time() - t) / s.k
        return f'po minutě, pozastavení ohlášené za {a:.0f} s a odvolané za {b:.0f} s; ' + r
    def challenge(s, own):
        """Dotaz bez hesla: odpověď a jestli si prohlížeč má otevřít přihlašovací okno"""
        for _ in range(8):
            c = http.client.HTTPConnection(s.a.ip, s.a.port_web, timeout=8 * s.k); c.request('GET', '/live', headers={'X-Railduino': '1'} if own else {}); r = c.getresponse(); r.read(); c.close()
            if r.status != 503: break
            time.sleep(1.5 * s.k)
        return r.status, bool(r.getheader('WWW-Authenticate'))
    def p_restart(s):
        out = []
        for how in ('rst', 'web'):
            s.cmd('ao3 200'); s.cmd('led3 dim 30'); time.sleep(.5 * s.k); t = s.restart(how); v = s.js('/live')
            if any(v['ao']) or any(x[3] and any(x[:3]) for x in v['led']): raise Problem('po restartu zůstal některý výstup zapnutý')
            out.append(f'{how} {t:.0f} s')
        return 'zpět za ' + ', '.join(out)
    def p_find(s):
        s.change('/command?find=1'); a = s.js('/live')['find']; r = s.measured(lambda: s.pump(10, s.sec(20)) and None); s.change('/command?find=0'); b = s.js('/live')['find']
        if not a or b: raise Problem(f'Najít desku: {a} → {b}')
        return r
    def p_sweep(s):
        s.cmd('ao4 9'); time.sleep(.5 * s.k); s.change('/command?sweep=4&from=0&to=255&time=5&min=1')
        try:
            v = []; t = time.time()
            while time.time() - t < 12 * s.k: d = s.js('/live'); v.append(d['ao'][3]); time.sleep(.3)
            if d['sweep'][0] != 4 or max(v) < 150 or min(v) > 100: raise Problem(f'napětí nejezdí: {v}')
            r = s.measured(lambda: s.pump(10, s.sec(20)) and None)
            s.change('/command?sweep=4&from=0&to=255&time=5&min=1'); s.cmd('ao4 33'); time.sleep(1.5 * s.k); d = s.js('/live')
            if d['sweep'] != [0] or d['ao'][3] != 33: raise Problem(f'příkaz rozmítání neukončil: {d["sweep"]}, {d["ao"][3]}')
        finally: s.change('/command?sweep=0')
        return f'od {min(v)} do {max(v)}, příkaz ho ukončil; ' + r
    def p_login(s):
        """Přihlašování k webu nesmí zdržet příkazy: špatná hesla pořád dokola, po pěti zámek na 30 s, přihlášené okno funguje dál"""
        wrong = {'Authorization': 'Basic ' + base64.b64encode(b'admin:spatne-heslo').decode()}; seen = {}
        if s.new82():   # dotaz stránky nesmí otevřít okno (Safari by pak zapomnělo heslo), otevření stránky ano
            a = s.challenge(True), s.challenge(False)
            if a != ((401, False), (401, True)): raise Problem(f'výzva k přihlášení (odpověď, okno): dotaz stránky {a[0]}, otevření {a[1]}')
        def work():
            stop = threading.Event()
            def f():
                while not stop.is_set():
                    try: c = s.http('/live', auth=False, headers=wrong)[0]
                    except (OSError, http.client.HTTPException): c = 'bez_odpovedi'
                    seen[c] = seen.get(c, 0) + 1; stop.wait(1)
            t = threading.Thread(target=f, daemon=True); t.start()
            try: s.pump(10 / s.k, s.sec(120))
            finally: stop.set(); t.join(15 * s.k)
        r = s.measured(work)
        if not seen.get(401) or seen.get(200): raise Problem(f'špatné heslo: odpovědi {seen}')
        if not s.a.zkouska and not seen.get(429): raise Problem(f'po pěti špatných heslech se přihlášení nezamklo: {seen}')
        s.js('/live'); t = time.time()   # přihlášené okno funguje i při zámku, zámek se musí sám uvolnit
        while not s.a.zkouska and s.http('/live', auth=False, tries=3)[0] != 401:
            s.nap(2)
            if time.time() - t > 45 * s.k: raise Problem('přihlášení zůstalo zamčené déle než 45 s')
        return r + f', odpovědi na špatné heslo {seen}'
    def p_scene(s):
        """Scéna z Miniserveru: všech 28 výstupů najednou bez mezer, stav se porovná výstup po výstupu"""
        def work():
            for i in range(4 if s.a.zkouska else 40):
                s.check_stop(); v = 1 + i * 7 % 90
                for n in range(1, 17): s.cmd(f'led{n} dim {v}')
                for n in range(1, 13): s.cmd(f'ao{n} {v + n}')
                time.sleep(1.5 * s.k); d = s.js('/live'); bad = [f'led{n + 1}' for n in range(16) if d['led'][n][3] != v] + [f'ao{n + 1}' for n in range(12) if d['ao'][n] != v + n + 1]
                if bad: raise Problem(f'scéna {i + 1}: neprovedlo se {", ".join(bad)}')
        return s.measured(work)
    def p_restart_load(s):
        """Restart uprostřed provozu: příkazy, tři stránky a nezdvořilý klient, náhodný okamžik"""
        out = []
        for i in range(1 if s.a.zkouska else 4):
            stop, stat = threading.Event(), {}; th = [threading.Thread(target=f, args=(stop, stat), daemon=True) for f in (s.browser, s.browser, s.rude)]
            for t in th: t.start()
            try: s.pump(30 / s.k, s.sec(random.uniform(5, 15))); out.append(s.restart('rst'))
            finally:
                stop.set()
                for t in th: t.join(15 * s.k)
        r = s.measured(lambda: s.pump(10 / s.k, s.sec(20)) and None)
        return f'zpět za {", ".join(f"{t:.0f}" for t in out)} s; potom ' + r
    def p_garbage(s):
        a = s.js('/live')
        for c in ('ao99 1', 'ao0 1', 'ao1', 'led17 dim 5', 'led0 rgb 1', 'led1 xyz 1', '', 'x' * 900, '\0\1\2', 'ao1 -5', 'ao1 99999'): s.cmd(c); time.sleep(.05)
        for x in (b'rail', b'', b'rail999 ao1 5', b'rail%d' % (29 - s.a.adresa) + b' ao1 77', bytes(range(256)) * 5): s.udp.sendto(x, (s.a.ip, s.a.port_prikazu)); time.sleep(.05)
        for q, w in (('/command?led=99&dim=1', 400), ('/command?ao=1&val=300', 400), ('/pause?min=999', 400), ('/neni', 404)):
            c, _ = s.http(q, own=True, tries=3)
            if c != w: raise Problem(f'{q}: odpověď {c} místo {w}')
        c, _ = s.http('/command?ao=1&val=9', tries=3)
        if c != 403: raise Problem(f'změna bez hlavičky: {c} místo 403')
        c, _ = s.http('/live', auth=False, tries=3)
        if c != 401: raise Problem(f'stránka bez hesla: {c} místo 401')
        b = s.js('/live')
        if b['ao'][1:] != a['ao'][1:] or b['led'] != a['led']: raise Problem('nesmyslný příkaz změnil výstup')
        return 'nic z toho desku nerozhodilo'
    def p_modbus(s):
        def ask(c, f, r, v):
            c.sendall(bytes([0, 1, 0, 0, 0, 6, s.a.adresa, f, r >> 8, r & 255, v >> 8, v & 255])); return c.recv(260)
        s.change('/command?modbus=1'); s.restart('web')
        try:
            def work():
                n = bad = 0; t = time.time(); c = socket.create_connection((s.a.ip, s.a.port_modbus), timeout=5 * s.k)
                stop, stat = threading.Event(), {}; w = threading.Thread(target=s.browser, args=(stop, stat), daemon=True); w.start()
                try:
                    while time.time() - t < s.sec(120):
                        s.check_stop(); v = n % 256; a, b = ask(c, 6, s.a.reg_ao, v), ask(c, 3, s.a.reg_ao, 1); n += 1; bad += a[7:8] != b'\6' or b[-1:] != bytes([v]); s.cmd('ao2 1'); time.sleep(.1)
                    s.change('/pause?min=5'); p = ask(c, 6, s.a.reg_ao, 3); q = ask(c, 3, s.a.reg_ao, 1); s.change('/pause?min=0')
                    if p[7:9] != b'\x86\6' or q[7:8] != b'\3': raise Problem('Modbus v pauze se nechová podle návrhu')
                finally: stop.set(); c.close(); w.join(15 * s.k)
                if bad: raise Problem(f'Modbus: {bad} chyb z {n}')
                return dict(modbus=n, **{'web_' + k: v for k, v in stat.items() if k != '_ms'})
            return s.measured(work)
        finally: s.change('/command?modbus=0'); s.restart('web')
    def p_quiet(s):
        """Nic se neděje: kontrola routeru a čidla musí běžet samy, web nikdo nečte"""
        return s.alone(lambda: s.nap(s.sec(600)) or s.measured(lambda: s.nap(s.sec(60))))
    def p_self(s):
        """Co deska ví sama o sobě: kontrolní součet firmwaru a napětí 5 V"""
        t = time.time(); h = s.js('/health')
        while h['flash'][0] == 0 and time.time() - t < 120 * s.k: s.nap(2 * s.k); h = s.js('/health')   # po startu se teprve počítá
        if h['flash'][0] != 1: raise Problem(f'kontrola firmwaru: {h["flash"]}')
        if h['vccMin'] < VCC_MIN: raise Problem(f'5 V kleslo na {h["vccMin"]} mV')
        return f'firmware {h["flash"][1]} v pořádku, 5 V: {h["vcc"]} mV, nejméně {h["vccMin"]} mV'
    def side(s, f, rate, sec):
        """Příkazy běží a vedle nich se dělá něco jiného, chyba odtamtud se neztratí"""
        def work():
            err = []
            def g():
                try: f()
                except (Problem, OSError, http.client.HTTPException, ValueError, KeyError) as e: err.append(str(e) or type(e).__name__)
            t = threading.Thread(target=g, daemon=True); t.start(); s.pump(rate / s.k, sec)
            while t.is_alive(): s.pump(rate / s.k, 1)
            if err: raise Problem(err[0])
        return work
    def p_store(s):
        """Ukládání nastavení a hesla za provozu, po restartu musí všechno platit"""
        st = s.js('/status'); old, s.cycle = st['desc'], st['cycle']; last = {}
        def save():
            for i in range(2 if s.a.zkouska else 6):
                last.update(desc=f'Nocni zkouska {secrets.token_hex(8)}', cycle=random.randrange(20, 50) * 1000)
                s.change('/command?desc=' + urllib.parse.quote(last['desc'])); time.sleep(.5 * s.k); s.change(f'/command?oneWireCycle={last["cycle"]}'); time.sleep(.5 * s.k)
        try:
            r = s.measured(s.side(save, 10, s.sec(30)))
            s.measured(s.side(s.new_password, 10, s.sec(15)), loop=700, web=700)   # výpočet nového hesla a dvě přihlášení chvíli trvají
            hold = s.last['web_krok']; s.restart('rst'); st = s.js('/status'); bad = [f'{k}: {st[k]!r} místo {v!r}' for k, v in last.items() if st[k] != v]
            if not st['passwordSet']: bad.append('heslo je pryč')
            if bad: raise Problem('po restartu neplatí ' + ', '.join(bad))
        finally: s.change('/command?desc=' + urllib.parse.quote(old)); s.restore()
        return f'nastavení i nové heslo platí i po restartu, změna hesla zdržela {hold} ms; ' + r
    def p_scan(s):
        """Hledání čidel za provozu: nic se neztratí, seznam i pořadí zůstane"""
        def ids(): return [x['sn'] for x in s.js('/status')['sensors']]
        a = ids(); ev = len(s.events)
        def scan():
            for i in range(2 if s.a.zkouska else 6): s.change('/command?scan=1'); time.sleep(5 * s.k)
        r = s.measured(s.side(scan, 20, s.sec(40))); s.watch(); b = ids(); new = [e for _, e in s.events[ev:] if '1-Wire' in e]
        if a != b or new: raise Problem(f'seznam čidel se změnil: {a} → {b} {new}')
        return f'{len(b)} čidel beze změny; ' + r
    def p_outputs(s):
        """Každý výstup, každý druh příkazu, i krajní a příliš velké hodnoty"""
        top = lambda v, m: max(0, min(m, v)); n = 0
        try:
            for v in (0, 1, 127, 128, 254, 255, 256, 99999, -5):
                for i in range(1, 13): s.cmd(f'ao{i} {v if v in (0, 99999, -5) else v - i % 2}'); time.sleep(.03 * s.k)
                for i in range(1, 17):
                    c = [(v + i * x) % 256 for x in (1, 5, 9)]; s.cmd(f'led{i} rgb {c[2]:03d}{c[1]:03d}{c[0]:03d}'); time.sleep(.03 * s.k); s.cmd(f'led{i} dim {v}'); time.sleep(.03 * s.k); s.cmd(f'led{i} blk {v * 40}'); time.sleep(.03 * s.k)
                time.sleep(.5 * s.k); d = s.js('/live'); n += 60
                bad = [f'ao{i}: {d["ao"][i - 1]}' for i in range(1, 13) if d['ao'][i - 1] != top(v if v in (0, 99999, -5) else v - i % 2, 255)]
                bad += [f'led{i}: {d["led"][i - 1]}' for i in range(1, 17) if d['led'][i - 1] != [(v + i * x) % 256 for x in (1, 5, 9)] + [top(v, 255), top(v * 40, 9999)]]
                if bad: raise Problem(f'hodnota {v}: ' + ', '.join(bad[:6]))
        finally: s.off()
        return f'{n} příkazů, všech 28 výstupů má správnou hodnotu'
    def p_web(s):
        """Totéž z webu: tlačítka, zkušební příkaz, celá stránka a její uložená kopie"""
        try:
            for i in range(1, 17): s.change(f'/command?led={i}&rgb={i:02x}{i * 2:02x}{i * 3:02x}&dim={i + 40}&blk={i * 500}')
            for i in range(1, 13): s.change(f'/command?ao={i}&val={i * 20}')
            d = s.js('/live')
            if d['led'] != [[i, i * 2, i * 3, i + 40, i * 500] for i in range(1, 17)] or d['ao'] != [i * 20 for i in range(1, 13)]: raise Problem(f'příkaz z webu se neprovedl: {d["led"]} {d["ao"]}')
            s.change('/test?c=ao3%2044'); time.sleep(s.k); a = s.js('/live')['ao'][2]
            if a != 44: raise Problem(f'zkušební příkaz: ao3 = {a}')
            s.change('/command?test=5'); a = s.js('/live')['testLed']
            if a != 5: raise Problem(f'zkouška LED 5: {a}')
            first = None
            for i in range(3 if s.a.zkouska else 20):
                c, x = s.http('/', tries=3); x = gzip.decompress(x)
                if c != 200 or b'</html>' not in x.lower() or first not in (None, x): raise Problem(f'stránka není celá nebo je pokaždé jiná ({c}, {len(x)} B)')
                first = x
            c = http.client.HTTPConnection(s.a.ip, s.a.port_web, timeout=8 * s.k); c.request('GET', '/', headers={'Authorization': s.auth}); q = c.getresponse(); q.read(); tag = q.getheader('ETag'); c.close()
            c, x = s.http('/', tries=3, headers={'If-None-Match': tag})
            if c != 304 or x: raise Problem(f'uložená stránka se poslala znovu ({c}, {len(x)} B)')
        finally: s.off()
        return f'všech 28 výstupů, zkušební příkaz, stránka {len(first)} B vždy stejná'
    def p_filter(s):
        """Povolená adresa Miniserveru: cizí příkazy deska odmítne a zapíše"""
        s.cmd('ao5 11'); time.sleep(s.k); st = s.js('/status'); old, me = st['masterIP'], st['lastCommandIP']
        try:
            s.change('/security?masterIP=192.0.2.77'); s.cmd('ao5 99'); time.sleep(s.k); d = s.js('/status')
            if d['ao'][4] != 11 or d['rejected'] <= st['rejected']: raise Problem(f'cizí adresa: ao5 = {d["ao"][4]}, odmítnuto {d["rejected"] - st["rejected"]}')
            s.change('/security?masterIP=' + me); s.cmd('ao5 22'); time.sleep(s.k); a = s.js('/live')['ao'][4]
            if a != 22: raise Problem(f'povolená adresa neprošla: ao5 = {a}')
            c = s.http('/security?masterIP=nesmysl', own=True, tries=3)[0]
            if c != 400: raise Problem(f'nesmyslná adresa: odpověď {c} místo 400')
        finally: s.change('/security?masterIP=' + ('' if old == '0.0.0.0' else old))
        return 'cizí adresa neprošla, povolená ano'
    def p_log(s):
        """Ladicí výpis: každý příkaz jednou, ve správném pořadí a se správným druhem"""
        n = s.js('/log?since=0')['next']; want = [(0, f'ao6 {i + 1}') for i in range(8)] + [(4, 'ao77 1')]
        for _, c in want: s.cmd(c); time.sleep(.05 * s.k)
        time.sleep(.5 * s.k); got = [(r[0], r[4]) for r in s.js(f'/log?since={n}')['rows'] if r[0] in (0, 4)]
        if got != want: raise Problem(f've výpisu je {got}')
        return f'{len(want)} příkazů ve správném pořadí'
    def p_junk(s):
        """Pokažené příkazy: náhodně změněné znaky, správná adresa desky"""
        a = s.js('/health'); rnd = random.Random(); n = 0
        while n < (60 if s.a.zkouska else 3000):
            s.check_stop(); c = bytearray(rnd.choice((b'led%d rgb %d', b'led%d dim %d', b'led%d blk %d', b'ao%d %d')) % (rnd.randint(0, 20), rnd.choice((0, 5, 255, 256, 65536, 2147483648, 255255255))))
            for _ in range(rnd.randint(1, 4)):
                i = rnd.randrange(len(c) + 1); k = rnd.randrange(3)
                if k == 0: c[i:i] = bytes([rnd.randrange(256)])
                elif k == 1: c[i:i + 1] = b''
                else: c[i:i + 1] = bytes([rnd.randrange(256)]) * rnd.choice((1, 1, 60))
            if b'rst' in c: continue
            s.udp.sendto(b'rail%d ' % s.a.adresa + bytes(c), (s.a.ip, s.a.port_prikazu)); n += 1; time.sleep(.02 * s.k)
        h = s.js('/health')
        if h['restarts'] != a['restarts'] or h['up'] < a['up']: raise Problem(f'deska se restartovala ({h["last"]})')
        s.off(); time.sleep(s.k); d = s.js('/live')
        if any(d['ao']) or any(x[:3] != [0, 0, 0] or x[3] or x[4] for x in d['led']): raise Problem('po pokažených příkazech výstupy nejdou vypnout')
        return f'{n} pokažených příkazů; ' + s.measured(lambda: s.pump(10 / s.k, s.sec(20)) and None)
    def p_sockets(s):
        """Víc spojení, než deska umí (4), všechna mlčí. Příkazy musí jít dál a web se potom vrátí"""
        def f():
            for _ in range(1 if s.a.zkouska else 5):
                cs = []
                for _ in range(30):
                    c = socket.socket(); c.setblocking(False); c.connect_ex((s.a.ip, s.a.port_web)); cs.append(c)
                time.sleep(10 * s.k)
                for c in cs: c.close()
                t = time.time()
                if s.back(60) is None: raise Problem('web se po 30 spojeních do minuty nevrátil')
                late.append((time.time() - t) / s.k)
        late = []; return s.alone(lambda: s.measured(s.side(f, 20, s.sec(60)))) + f', web zpět nejpozději za {max(late):.0f} s'
    def p_restart_save(s):
        """Restart uprostřed ukládání: heslo, interval a firmware musí zůstat, popis smí být starý, nový nebo rozepsaný"""
        st = s.js('/status'); old, s.cycle = st['desc'], st['cycle']; k = {'starý': 0, 'nový': 0, 'rozepsaný': 0}; was = old
        try:
            for i in range(2 if s.a.zkouska else 10):
                new = f'Preruseni {secrets.token_hex(12)}'; c = random.randrange(20, 50) * 1000; c0 = s.js('/status')['cycle']
                def before(): s.change(f'/command?oneWireCycle={c}'); s.change('/command?desc=' + urllib.parse.quote(new)); time.sleep(random.uniform(0, .2) * s.k)
                s.restart('rst', before); d = s.js('/status'); k['nový' if d['desc'] == new else 'starý' if d['desc'] == was else 'rozepsaný'] += 1; was = d['desc']
                if not d['passwordSet'] or d['cycle'] not in (c, c0): raise Problem(f'po restartu: heslo {d["passwordSet"]}, interval {d["cycle"]} místo {c}')
        finally: s.change('/command?desc=' + urllib.parse.quote(old)); s.restore()
        s.p_self(); return 'heslo, interval i firmware v pořádku, popis ' + ', '.join(f'{v}× {n}' for n, v in k.items())
    def p_calib(s):
        """Kalibrace 5 V, od .8.1. Skutečnou kalibraci multimetrem nepřepíše"""
        h = s.js('/health')
        if 'vccRef' not in h: return 'tahle verze kalibraci nemá'
        if h['vccRef'] != 1100: return 'deska je zkalibrovaná multimetrem, nechávám ji být'
        try:
            want = h['vcc'] - 100; s.change(f'/command?vcc={want}'); time.sleep(s.k); a = s.js('/health'); s.restart('rst'); time.sleep(s.k); b = s.js('/health')
            if abs(a['vcc'] - want) > 60 or a['vccRef'] == 1100 or b['vccRef'] != a['vccRef'] or abs(b['vcc'] - want) > 60: raise Problem(f'chtěl jsem {want} mV, deska má {a["vcc"]}, po restartu {b["vcc"]} mV')
            c = s.http('/command?vcc=3000', own=True, tries=3)[0]
            if c != 400: raise Problem(f'nesmyslná kalibrace: odpověď {c} místo 400')
        finally: s.change('/command?vcc=0')
        if s.js('/health')['vccRef'] != 1100: raise Problem('kalibrace nejde zrušit')
        return f'{h["vcc"]} → {b["vcc"]} mV, platí i po restartu, jde zrušit'
    def p_random(s):
        """Náhodný provoz: program si pamatuje, co má být na všech 28 výstupech, a pořád to porovnává s deskou"""
        seed = secrets.randbits(32); rnd = random.Random(seed); s.rec('nahoda', seed=seed); s.off(); time.sleep(s.k)
        ao, led, st = [0] * 12, [[0] * 5 for _ in range(16)], {'kontrol': 0, 'z webu': 0, 'pauz': 0, 'hledání': 0, 'intervalů': 0}
        s.cycle = s.js('/status')['cycle']
        def one():
            i, v = rnd.randrange(16), rnd.randrange(256); k = rnd.randrange(4)
            if k == 0: ao[i % 12] = v; s.cmd(f'ao{i % 12 + 1} {v}')
            elif k == 1: led[i][3] = v; s.cmd(f'led{i + 1} dim {v}')
            elif k == 2: led[i][4] = v * 20; s.cmd(f'led{i + 1} blk {v * 20}')
            else: c = [rnd.randrange(256) for _ in range(3)]; led[i][:3] = c; s.cmd(f'led{i + 1} rgb {c[2]:03d}{c[1]:03d}{c[0]:03d}')
        def same():
            for n in range(3):   # poslední příkazy mohou být ještě na cestě
                time.sleep(.5 * s.k); d = s.js('/live')
                if d['ao'] == ao and d['led'] == led: st['kontrol'] += 1; return
            raise Problem(f'výstupy nesedí (náhoda {seed}): ' + ', '.join([f'ao{i + 1} {x} místo {y}' for i, (x, y) in enumerate(zip(d['ao'], ao)) if x != y] + [f'led{i + 1} {x} místo {y}' for i, (x, y) in enumerate(zip(d['led'], led)) if x != y]))
        def work():
            stop, stat = threading.Event(), {}; th = [threading.Thread(target=f, args=(stop, stat), daemon=True) for f in [s.browser] * rnd.randint(0, 2) + [s.rude] * rnd.randint(0, 1)]
            for t in th: t.start()
            try:
                end = time.time() + (60 * s.k if s.a.zkouska else 1200)
                while time.time() < end:
                    rate, till = rnd.choice((1, 5, 20, 45)) / s.k, time.time() + rnd.uniform(5, 20) * s.k
                    while time.time() < till: s.check_stop(); one(); time.sleep(1 / rate)
                    same(); k = rnd.randrange(6)
                    if k == 0: i, v = rnd.randrange(12), rnd.randrange(256); ao[i] = v; s.change(f'/command?ao={i + 1}&val={v}'); st['z webu'] += 1
                    elif k == 1:
                        was = s.js('/live'); s.change('/pause?min=5')
                        try:
                            for _ in range(15): one(); time.sleep(.05 * s.k)
                            time.sleep(.5 * s.k); d = s.js('/live')
                            if (d['ao'], d['led']) != (was['ao'], was['led']): raise Problem('výstup se během pauzy změnil')
                        finally: s.change('/pause?min=0')
                        st['pauz'] += 1
                    elif k == 2: s.change('/command?scan=1'); st['hledání'] += 1
                    elif k == 3: s.change(f'/command?oneWireCycle={rnd.choice((5, 10, 30, 60)) * 1000}'); st['intervalů'] += 1
                    elif k == 4: s.change(f'/command?find={rnd.randrange(2)}')
                    same()
            finally:
                stop.set()
                for t in th: t.join(15 * s.k)
            return st
        try: return s.measured(work)
        finally: s.change('/command?find=0'); s.restore(); s.off()
    def tool(s):
        """Pomocné funkce pro aktualizaci jsou v railduino_test.py"""
        try: import railduino_test as T
        except ImportError: raise Problem('vedle programu chybí railduino_test.py')
        class B(T.Board):   # v simulátoru jde čas pomaleji
            def http(b, *a, timeout=12, **k): return super().http(*a, timeout=timeout * s.k, **k)
        return T, B('led', s.a.adresa, s.a.ip, open(s.pwfile).read().strip(), s.a.port_web, s.a.port_prikazu)
    def p_update(s):
        T, b = s.tool()
        try: return s.alone(lambda: s.update(T, b))
        except T.Fail as e: raise Problem(str(e))
    def p_cancel(s):
        """Přerušený přenos firmwaru: zrušení, utržené spojení a restart. Původní firmware se nesmí změnit"""
        T, b = s.tool()
        def f():
            fw = s.files(T, b)[0]; cur = b.info()['fw']; rnd = random.Random()
            new = s.new82()
            for how in ('zrušení', 'utržené spojení', 'restart'):
                part = rnd.uniform(.05, .3)
                def bar(p):
                    if p >= part: raise Abort()
                try: raise Problem(f'přenos se neměl dokončit ({T.update(b, fw, bar)})')
                except Abort: pass
                if new and s.js('/live')['light'] != 6: raise Problem(f'{how}: při přenosu kontrolka nehlásí aktualizaci')
                if how == 'utržené spojení':
                    c = socket.create_connection((s.a.ip, s.a.port_web), timeout=8 * s.k); c.sendall(f'POST /update?part={b.info()["received"]} HTTP/1.1\r\nAuthorization: {s.auth}\r\nX-Railduino: 1\r\nContent-Length: 2048\r\n\r\n'.encode() + fw[:700]); time.sleep(.3 * s.k); c.close(); time.sleep(3 * s.k)
                if how == 'restart': s.restart('rst')
                elif b.http('POST', '/update?cancel=1', b'', tries=3)[0] != 200: raise Problem(f'{how}: přenos nejde zrušit')
                i = b.info()
                if new and s.js('/live')['light'] == 6: raise Problem(f'{how}: kontrolka pořád hlásí aktualizaci')
                if i['fw'] != cur or i['size']: raise Problem(f'{how}: zůstal rozepsaný přenos {i}')
                s.measured(lambda: s.pump(10 / s.k, s.sec(15)) and None)
            s.p_self(); return 'zrušení, utržené spojení i restart: firmware zůstal, příkazy jdou dál'
        try: return s.alone(f)
        except T.Fail as e: raise Problem(str(e))
    def crc(s, fw): m = re.search(rb'RAILDUINO-CRC:(.{4})', fw, re.S); return f'{int.from_bytes(m[1], "little"):X}' if m else None
    def files(s, T, b):
        """Firmware ze složky. LED.hex musí být přesně ten, který na desce běží"""
        try: orig, test, alien = (T.load_hex(os.path.join(s.a.aktualizace, n + '.hex')) for n in ('LED', 'LED_zkusebni', 'rele'))
        except FileNotFoundError as e: raise Problem(f'nic se nenahrálo, chybí soubor {e.filename}')
        s.p_self(); i, h = b.info(), s.js('/health'); cur = T.marker(i['fw'])[1]
        ver = lambda m: re.sub(r' \w{3} +\d+ \d{4} [\d:]+$', '', m)   # bez data sestavení, to má zkušební firmware jiné
        if s.crc(orig) != h['flash'][1] or T.marker(orig) != ('led', cur) or (T.marker(test) or ('', ''))[0] != 'led' or ver(T.marker(test)[1]) != ver(cur) + ' TEST': raise Problem(f'nic se nenahrálo, soubory nejsou k firmwaru na desce ({cur}, {h["flash"][1]})')
        if i['web'] != 1: raise Problem('nic se nenahrálo, tahle deska aktualizaci přes web neumí')
        return orig, test, alien
    def update(s, T, b):
        """Aktualizace přes web: cizí a poškozený soubor deska odmítne, potom zkušební firmware a zpátky ten původní"""
        orig, test, alien = s.files(T, b); st = s.js('/status')
        e = T.update(b, alien[:65536])
        if not e or 'another module' not in e: raise Problem(f'deska neodmítla firmware pro jinou desku ({e})')
        e = T.update(b, orig[:20480], crc=1)
        if not e or 'checksum' not in e: raise Problem(f'deska neodmítla poškozený firmware ({e})')
        out = []
        for fw in (test, orig):
            want = T.marker(fw)[1]; n = [0]; before = s.js('/health')['commands']
            def bar(p):
                for _ in range(5): b.cmd(f'ao1 {n[0] % 50}'); n[0] += 1
                if p >= 1:
                    time.sleep(1.5 * s.k); got = s.js('/health')['commands'] - before
                    if got != n[0]: raise Problem(f'během přenosu prošlo {got} příkazů z {n[0]}, firmware se nepřepsal')
            s.say(f'   nahrávám {want}'); s.expect_restart = time.time(); e = T.update(b, fw, bar); t = s.expect_restart = time.time(); s.since = 0
            if e: raise Problem(f'{want}: {e}')
            time.sleep(3 * s.k)
            while True:
                try:
                    if T.marker(b.info()['fw'])[1] == want: break
                except (OSError, ValueError, http.client.HTTPException, T.Fail): pass
                if time.time() - t > 180 * s.k: raise Problem(f'{want} se do 3 minut neozval, zkus desku vypnout a zapnout, jinak nahrát přes USB')
                time.sleep(2)
            s.expect_restart = time.time(); out.append(f'{(time.time() - t) / s.k:.0f} s'); s.p_self(); x = s.js('/status')
            if s.js('/health')['flash'][1] != s.crc(fw): raise Problem('na desce je jiný firmware, než se nahrál')
            if any(x[k] != st[k] for k in ('desc', 'cycle', 'passwordSet', 'modbus')): raise Problem('po aktualizaci se změnilo nastavení')
            if any(s.js('/live')['ao']): raise Problem('po aktualizaci zůstal zapnutý výstup')
        r = s.measured(lambda: s.pump(10 / s.k, s.sec(20)) and None)
        return f'cizí i poškozený soubor odmítla, tam a zpět za {", ".join(out)}, nastavení zůstalo; ' + r
    def sec(s, n): return min(n, 12) if s.a.zkouska else n

    LAST = [('Aktualizace přes web', 'p_update')]   # jen jednou, úplně nakonec
    PARTS = [('Web zavřený, 10 příkazů/s', 'p_closed'), ('Web otevřený, 10 příkazů/s', 'p_open'), ('Tři otevřené stránky', 'p_two'), ('Prázdná a rozbitá spojení', 'p_rude'), ('Rychlost provedení', 'p_lag'),
             ('Nárazy 50 až 400 příkazů/s', 'p_burst'), ('Různý interval čidel', 'p_cycle'), ('Maximum desky', 'p_max'), ('Všechno naráz', 'p_storm'), ('Pozastavení Miniserveru', 'p_pause'), ('Stavová zpráva', 'p_state'), ('Najít desku', 'p_find'), ('Rozmítání napětí', 'p_sweep'), ('Scéna všech výstupů', 'p_scene'), ('Nesmyslné příkazy', 'p_garbage'), ('Přihlašování', 'p_login'), ('Ukládání nastavení a hesla', 'p_store'), ('Hledání čidel', 'p_scan'), ('Klid', 'p_quiet'), ('Kontrola firmwaru a napětí', 'p_self'), ('Každý výstup zvlášť', 'p_outputs'), ('Ovládání z webu', 'p_web'), ('Povolená adresa', 'p_filter'), ('Ladicí výpis', 'p_log'), ('Pokažené příkazy', 'p_junk'), ('Moc spojení najednou', 'p_sockets'), ('Náhodný provoz', 'p_random'), ('Restart při ukládání', 'p_restart_save'), ('Kalibrace 5 V', 'p_calib'), ('Přerušená aktualizace', 'p_cancel'), ('Restart po síti', 'p_restart'), ('Restart v provozu', 'p_restart_load'), ('Modbus TCP', 'p_modbus')]

    def part(s, name, f):
        s.check_stop(); s.say(f'── {name}'); t = time.time(); ev = len(s.events)
        try:
            odd = len(s.odd); s.guard(); note = getattr(s, f)(); ok = True; s.watch(); new = ['nesmyslná teplota ' + x for x in s.odd[odd:]] + [e for _, e in s.events[ev:] if re.search(ALERT, e)]
            if new: ok = False; note += ' | událost: ' + ', '.join(new)
        except (Problem, OSError, http.client.HTTPException, ValueError, KeyError, IndexError) as e:
            ok, note = False, str(e) or type(e).__name__
            if s.back(180) is None: s.say('⚠️ Deska se 3 minuty neozvala, čekám dál.'); s.back(3600)
            s.watch()
        s.results.append((name, ok, note, t, time.time() - t)); s.rec('cast', nazev=name, ok=ok, text=note); s.say(('✅ ' if ok else '❌ ') + note); s.summary()

    def summary(s, done=''):
        L = ['# Noční zkouška LED desky', '', f'Začátek {time.strftime("%d.%m.%Y %H:%M", time.localtime(s.t0))}, běží {(time.time() - s.t0) / 3600:.1f} h. ' + (done or 'Zkouška ještě běží.'), '', '| Část | V pořádku | Poslední výsledek |', '| :--- | :--- | :--- |']
        for n, _ in s.PARTS + s.LAST:
            r = [x for x in s.results if x[0] == n]
            if r: L.append(f'| {n} | {sum(x[1] for x in r)}/{len(r)} | {r[-1][2].replace("|", "/")} |')
        bad = [x for x in s.results if not x[1]]; L += ['', f'## Chyby: {len(bad)}', ''] + [f'- {time.strftime("%H:%M:%S", time.localtime(x[3]))} {x[0]}: {x[2]}' for x in bad[-50:]]
        ev = {}
        for _, e in s.events: ev[e] = ev.get(e, 0) + 1
        L += ['', '## Události desky', ''] + [f'- {v}× {k}' for k, v in sorted(ev.items())]
        if s.health:
            H = [h for _, h in s.health]; L += ['', '## Paměť a čidla', '', f'- volná RAM nejméně {min(h["minFree"] for h in H)} B, volné úseky v haldě {H[0]["heapFree"]} → {H[-1]["heapFree"]} B']
            if H[-1].get('vcc'): L.append(f'- 5 V procesoru podle desky {min(h["vccMin"] for h in H)} až {max(h["vcc"] for h in H)} mV (přesnost 10 %)')
        with s.lock: L += [f'- čidlo {k}: {v[1]} zpráv' for k, v in s.msgs.items()] + [f'- mezera {g[2]:.0f} s u čidla {g[1]} v {time.strftime("%H:%M:%S", time.localtime(g[0]))}' for g in s.gaps[-30:]] + ([f'- stavová zpráva: {len(s.st)}'] if s.st else []) + [f'- mezera {g[1]:.0f} s ve stavových zprávách v {time.strftime("%H:%M:%S", time.localtime(g[0]))}' for g in s.st_gaps[-30:]]
        L += [f'- čtení diagnostiky bez odpovědi: {s.lost_contact}×, zmeškaných řádků výpisu: {s.missed}', '', 'Surová data: zaznam.jsonl, vypis.tsv, zpravy.tsv']
        f = os.path.join(s.a.slozka, 'souhrn.md'); open(f + '.tmp', 'w', encoding='utf-8').write('\n'.join(L) + '\n'); os.replace(f + '.tmp', f)

    def main(s):
        why = 'Zkouška doběhla.'
        try:
            d = s.guard(); s.say(f'Deska rail{d["addr"]}, {d["ver"]}, {d["ip"]}'); s.password(); s.off(); threading.Thread(target=s.collect, daemon=True).start(); n = 0
            while True:
                parts = list(s.PARTS)
                if n: random.shuffle(parts)   # první kolo v pevném pořadí, další náhodně
                for name, f in parts:
                    if f == 'p_cancel' and not s.a.aktualizace: continue
                    if s.a.jen and not re.search(s.a.jen, name): continue
                    if f == 'p_modbus' and (s.a.bez_modbus or n % 2): continue
                    if time.time() > s.end and not s.a.zkouska: break
                    s.part(name, f)
                n += 1
                if s.a.zkouska or time.time() > s.end: break
            for _ in range((1 if s.a.zkouska else s.a.kolikrat) if s.a.aktualizace else 0):
                s.part(*s.LAST[0])
                if not s.results[-1][1]: break   # po nepovedené aktualizaci už nic nezkoušet
        except Stop as e: why = str(e) or 'Zkouška byla zastavená předem.'; s.say(why)
        except (Problem, OSError, http.client.HTTPException, ValueError) as e: why = f'Zkouška skončila chybou: {e}'; s.say(why)
        finally:
            if s.mac:
                for _ in range(2): s.off()
                try: s.restore()
                except (Problem, OSError, http.client.HTTPException): s.say('⚠️ Nepodařilo se vrátit původní interval čidel, zkontroluj ho na webu v Nastavení.')
                s.say('Výstupy vypnuté.')
            s.summary(why); s.say(f'Hotovo: {sum(x[1] for x in s.results)}/{len(s.results)} částí v pořádku.')
        return 0 if s.results and all(x[1] for x in s.results) else 1


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('--ip', required=True); p.add_argument('--adresa', type=int, default=15); p.add_argument('--hodiny', type=float, default=8); p.add_argument('--slozka', default='vysledky')
    p.add_argument('--zkouska', action='store_true'); p.add_argument('--bez-modbus', action='store_true', help='nezapínat Modbus TCP')
    p.add_argument('--aktualizace', metavar='SLOŽKA', help='nakonec aktualizace přes web, složka se soubory .hex'); p.add_argument('--kolikrat', type=int, default=3, help='kolikrát aktualizaci zopakovat'); p.add_argument('--jen', metavar='VÝRAZ', help='jen části, jejichž název odpovídá')
    for n, d in (('web', 80), ('prikazu', 44444), ('zprav', 55555), ('modbus', 502)): p.add_argument(f'--port-{n}', type=int, default=d)
    p.add_argument('--reg-ao', type=int, default=90, help=argparse.SUPPRESS); p.add_argument('--pomalu', type=float, default=1, help=argparse.SUPPRESS); p.add_argument('--simulator', action='store_true', help=argparse.SUPPRESS)
    a = p.parse_args()
    if a.simulator: ALLOWED.add(a.adresa)
    if a.adresa not in ALLOWED: sys.exit('Povolené jsou jen adresy 14 a 15.')
    n = Night(a)
    def stop(*_): n.stopping = True
    signal.signal(signal.SIGTERM, stop); signal.signal(signal.SIGINT, stop); signal.signal(signal.SIGHUP, signal.SIG_IGN)
    sys.exit(n.main())
