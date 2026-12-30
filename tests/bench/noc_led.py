#!/usr/bin/env python3
"""Noční zkouška LED desky bez obsluhy. Stačí Python 3.8+, nic se neinstaluje.

  python3 noc_led.py --ip ADRESA_DESKY --hodiny 8 --slozka vysledky
  python3 noc_led.py --ip ADRESA_DESKY --zkouska          zkrácený průchod všech částí, asi 6 minut

Pouští se jen na desku na stole: adresa 14 nebo 15 a LED firmware od 22122026.7. Před každou částí se to znovu ověří.
Konec předem: Ctrl+C, SIGTERM nebo soubor STOP ve složce s výsledky. Na konci vždy vypne výstupy.
Výsledky ve složce: souhrn.md (průběžně) a prubeh.log pro čtení, surová data pro další vývoj:
  zaznam.jsonl   měření částí, stav desky /status před každou částí a diagnostika /health po 15 s
  vypis.tsv      ladicí výpis z paměti desky: čas, druh, odesílatel, délka, text, číslo
  zpravy.tsv     všechno, co deska rozeslala po síti
Při částech „Web zavřený“ a „Klid“ se deska schválně nečte, jinak by neměřily to, co mají.
"""
import argparse, base64, http.client, json, os, random, re, secrets, signal, socket, sys, threading, time

ALLOWED = {14, 15}
MIN_VER = 22122026.7
LOOP_MAX, WEB_MAX, RAM_MIN = 250, 12, 350      # ms, ms, B


class Problem(Exception): pass
class Stop(BaseException): pass


class Night:
    def __init__(s, a):
        s.a = a; s.k = a.pomalu; os.makedirs(a.slozka, exist_ok=True)
        s.t0 = time.time(); s.end = s.t0 + a.hodiny * 3600
        s.udp = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.lock = threading.Lock(); s.results = []; s.events = []; s.msgs = {}; s.gaps = []; s.since = 0; s.auth = None; s.mac = None
        s.expect_restart = 0; s.health = []; s.lost_contact = 0; s.silent = False; s.reading = threading.Lock(); s.missed = 0; s.sent = 0; s.stopping = False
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
            d, a = u.recvfrom(1500); m = re.match(rf'rail{s.a.adresa} 1w(\d) (\S+)', d.decode('latin1'))
            if a[0] == s.a.ip or s.a.simulator: s.net.write(f'{time.time():.2f}\t{d.decode("latin1").strip()!r}\n')
            if not m or (a[0] != s.a.ip and not s.a.simulator): continue
            now = time.time(); k = m[1] + ' ' + m[2]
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
    def restart(s, how='rst'):
        r0 = s.js('/health')['restarts']; s.expect_restart = time.time()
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
    def measured(s, work, loss=0.0, loop=LOOP_MAX):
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
        if h['stages']['web'] > WEB_MAX * s.k: bad.append(f'web zdržel {h["stages"]["web"]} ms v kuse')
        if h['minFree'] < RAM_MIN and h['minFree'] < a['minFree']: bad.append(f'volná paměť klesla na {h["minFree"]} B')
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
                    if re.search('gateway|re-init|unexpected|failed', r[4]): s.say('⚠️ Událost desky: ' + r[4])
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
    def sec(s, n): return min(n, 12) if s.a.zkouska else n

    PARTS = [('Web zavřený, 10 příkazů/s', 'p_closed'), ('Web otevřený, 10 příkazů/s', 'p_open'), ('Tři otevřené stránky', 'p_two'), ('Prázdná a rozbitá spojení', 'p_rude'), ('Rychlost provedení', 'p_lag'),
             ('Nárazy 50 až 400 příkazů/s', 'p_burst'), ('Různý interval čidel', 'p_cycle'), ('Maximum desky', 'p_max'), ('Všechno naráz', 'p_storm'), ('Pozastavení Miniserveru', 'p_pause'), ('Najít desku', 'p_find'), ('Rozmítání napětí', 'p_sweep'), ('Scéna všech výstupů', 'p_scene'), ('Nesmyslné příkazy', 'p_garbage'), ('Přihlašování', 'p_login'), ('Klid', 'p_quiet'), ('Restart po síti', 'p_restart'), ('Restart v provozu', 'p_restart_load'), ('Modbus TCP', 'p_modbus')]

    def part(s, name, f):
        s.check_stop(); s.say(f'── {name}'); t = time.time(); ev = len(s.events)
        try:
            s.guard(); note = getattr(s, f)(); ok = True; s.watch(); new = [e for _, e in s.events[ev:] if re.search('gateway|re-init|unexpected|failed', e)]
            if new: ok = False; note += ' | událost: ' + ', '.join(new)
        except (Problem, OSError, http.client.HTTPException, ValueError, KeyError, IndexError) as e:
            ok, note = False, str(e) or type(e).__name__
            if s.back(180) is None: s.say('⚠️ Deska se 3 minuty neozvala, čekám dál.'); s.back(3600)
            s.watch()
        s.results.append((name, ok, note, t, time.time() - t)); s.rec('cast', nazev=name, ok=ok, text=note); s.say(('✅ ' if ok else '❌ ') + note); s.summary()

    def summary(s, done=''):
        L = ['# Noční zkouška LED desky', '', f'Začátek {time.strftime("%d.%m.%Y %H:%M", time.localtime(s.t0))}, běží {(time.time() - s.t0) / 3600:.1f} h. ' + (done or 'Zkouška ještě běží.'), '', '| Část | V pořádku | Poslední výsledek |', '| :--- | :--- | :--- |']
        for n, _ in s.PARTS:
            r = [x for x in s.results if x[0] == n]
            if r: L.append(f'| {n} | {sum(x[1] for x in r)}/{len(r)} | {r[-1][2].replace("|", "/")} |')
        bad = [x for x in s.results if not x[1]]; L += ['', f'## Chyby: {len(bad)}', ''] + [f'- {time.strftime("%H:%M:%S", time.localtime(x[3]))} {x[0]}: {x[2]}' for x in bad[-50:]]
        ev = {}
        for _, e in s.events: ev[e] = ev.get(e, 0) + 1
        L += ['', '## Události desky', ''] + [f'- {v}× {k}' for k, v in sorted(ev.items())]
        if s.health:
            H = [h for _, h in s.health]; L += ['', '## Paměť a čidla', '', f'- volná RAM nejméně {min(h["minFree"] for h in H)} B, volné úseky v haldě {H[0]["heapFree"]} → {H[-1]["heapFree"]} B']
            if H[-1].get('vcc'): L.append(f'- 5 V procesoru podle desky {min(h["vccMin"] for h in H)} až {max(h["vcc"] for h in H)} mV (přesnost 10 %)')
        with s.lock: L += [f'- čidlo {k}: {v[1]} zpráv' for k, v in s.msgs.items()] + [f'- mezera {g[2]:.0f} s u čidla {g[1]} v {time.strftime("%H:%M:%S", time.localtime(g[0]))}' for g in s.gaps[-30:]]
        L += [f'- čtení diagnostiky bez odpovědi: {s.lost_contact}×, zmeškaných řádků výpisu: {s.missed}', '', 'Surová data: zaznam.jsonl, vypis.tsv, zpravy.tsv']
        f = os.path.join(s.a.slozka, 'souhrn.md'); open(f + '.tmp', 'w', encoding='utf-8').write('\n'.join(L) + '\n'); os.replace(f + '.tmp', f)

    def main(s):
        why = 'Zkouška doběhla.'
        try:
            d = s.guard(); s.say(f'Deska rail{d["addr"]}, {d["ver"]}, {d["ip"]}'); s.password(); s.off(); threading.Thread(target=s.collect, daemon=True).start(); n = 0
            while True:
                for name, f in s.PARTS:
                    if f == 'p_modbus' and (s.a.bez_modbus or n % 4): continue
                    if time.time() > s.end and not s.a.zkouska: break
                    s.part(name, f)
                n += 1
                if s.a.zkouska or time.time() > s.end: break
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
    for n, d in (('web', 80), ('prikazu', 44444), ('zprav', 55555), ('modbus', 502)): p.add_argument(f'--port-{n}', type=int, default=d)
    p.add_argument('--reg-ao', type=int, default=90, help=argparse.SUPPRESS); p.add_argument('--pomalu', type=float, default=1, help=argparse.SUPPRESS); p.add_argument('--simulator', action='store_true', help=argparse.SUPPRESS)
    a = p.parse_args()
    if a.simulator: ALLOWED.add(a.adresa)
    if a.adresa not in ALLOWED: sys.exit('Povolené jsou jen adresy 14 a 15.')
    n = Night(a)
    def stop(*_): n.stopping = True
    signal.signal(signal.SIGTERM, stop); signal.signal(signal.SIGINT, stop); signal.signal(signal.SIGHUP, signal.SIG_IGN)
    sys.exit(n.main())
