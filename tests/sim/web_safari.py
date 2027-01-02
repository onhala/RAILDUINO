#!/usr/bin/env python3
"""Web LED desky v jádru Safari (WebKit), jen na Macu. Asi 3 minuty, deska ani Docker nejsou potřeba, Safari se nemusí nijak povolovat.

  python3 web_safari.py                    všechno proti ukázkovým datům
  python3 web_safari.py prihlaseni URL heslo   jen čtení skutečné nebo simulované desky: přihlášení a přecházení mezi stránkami

Spustí zkoušky z web_click.py, potom přihlašování (kolikrát se otevře přihlašovací okno) a výběr souboru .hex z disku.
Běží v tomtéž jádru jako Safari, ale není to celý iPhone: nabídku souborů v iOS a jeho přihlašovací okno ověří jen telefon.
"""
import base64, http.server, json, os, runpy, subprocess, sys, tempfile, threading, time
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE); import web_click as W
SRC, EXE = os.path.join(HERE, 'safari.swift'), os.path.join(HERE, 'out', 'safari')
RES = []
def check(n, ok, x=''): RES.append(bool(ok)); print(('OK    ' if ok else 'CHYBA ') + n + ('' if ok else f'   {x}'), flush=True)


class Safari:
    def __init__(s, url, w=375, h=900, password='', delay=0, file=''):
        s.p = subprocess.Popen([EXE, url, str(w), str(h), password, str(delay), file], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
        s.timer = threading.Timer(180, s.p.kill); s.timer.start(); s.read()
    def read(s):
        l = s.p.stdout.readline()
        return json.loads(l)['r'] if l else {'error': 'prohlížeč skončil'}
    def do(s, c, x=''): s.p.stdin.write(f'{c} {x}\n'); s.p.stdin.flush(); return s.read()
    def js(s, x): return s.do('js', x)
    def until(s, x, sec=20):
        t = time.time()
        while time.time() - t < sec:
            if s.js(x) is True: return True
            time.sleep(.2)
        return False
    def prompts(s): return s.do('asked')['prompts']
    def close(s): s.timer.cancel(); s.p.kill(); s.p.wait()


class Board:
    """Ukázková deska s heslem. ask_page=True je pravidlo do .8.1: výzvu dostaly i dotazy stránky na pozadí"""
    def __init__(s, ask_page=False):
        s.password = 'Prvni-Heslo1'; sys.argv = ['preview', '0']; g = runpy.run_path(os.path.join(W.WEB, 'preview.py'), run_name='x')
        class H(g['H']):
            def do_GET(h):
                if h.headers.get('Authorization') == 'Basic ' + base64.b64encode(f'admin:{s.password}'.encode()).decode(): return super().do_GET()
                h.out(401, 'Log in as admin.', 'text/plain', **({} if h.headers.get('X-Railduino') and not ask_page else {'WWW_Authenticate': 'Basic realm="Railduino"'}))
        s.s = http.server.ThreadingHTTPServer(('127.0.0.1', 0), H); threading.Thread(target=s.s.serve_forever, daemon=True).start(); s.url = f'http://127.0.0.1:{s.s.server_port}'


LIVE = "document.getElementById('msl').className!=''&&!document.getElementById('wait').offsetParent"
CARD = "!!document.getElementById('wait').offsetParent&&!!document.getElementById('again').offsetParent"

def walk(b, url):
    """Přecházení mezi stránkami i záložkami: okno se po přihlášení už neotevře"""
    check('po přihlášení se načtou hodnoty', b.until(LIVE, 60)); check('přihlašovací okno se otevřelo jednou', b.prompts() == 1, b.prompts())
    for p in ('/update', '/debug', '/', '/update', '/'):
        b.do('go', url + p); check(f'{p}: hodnoty se načtou', b.until(LIVE, 60))
    for p in ('dbg', 'upd', 'set', 'home') * 2: b.js(f"document.querySelector('nav [data-p={p}]').click()"); time.sleep(1.2)
    check('přecházení mezi stránkami a záložkami okno neotevřelo', b.prompts() == 1, b.prompts())

def login():
    d = Board(); b = Safari(d.url + '/', password=d.password, delay=7000); walk(b, d.url)
    d.password = 'Druhe-Heslo2'; b.do('password', d.password)
    check('po změně hesla jinde: karta s tlačítkem', b.until(CARD)); time.sleep(8); check('samo se žádné okno neotevřelo', b.prompts() == 1, b.prompts())
    b.js("document.getElementById('again').click()"); time.sleep(8); check('po tlačítku a zadání nového hesla stránka jede', b.until(LIVE)); check('nové heslo stačilo zadat jednou', b.prompts() == 2, b.prompts())
    time.sleep(8); check('okno se už nevrátí', b.prompts() == 2, b.prompts()); b.close()

def old_bug():
    """Kontrola samotné zkoušky: se starým pravidlem z .8.1 musí dotaz na pozadí otevřít okno sám.
    Opakování okna se tu nenapodobí: to dělá až okno aplikace Safari, které zahodí zadané heslo. Bez okna na pozadí k němu ale nedojde"""
    d = Board(ask_page=True); b = Safari(d.url + '/', password=d.password, delay=7000); b.until(LIVE, 30); n = b.prompts()
    d.password = 'Druhe-Heslo2'; b.do('password', d.password); time.sleep(12); n = b.prompts() - n; b.close()
    check('zkouška pozná starou chybu: okno se otevře samo', n >= 1, n)

def files():
    def fw(k): return f'....RAILDUINO-FW:1:{k}:LED 9.9 zkouska;....'.encode()
    def hexf(d):
        o = ''
        for i in range(0, len(d), 16): c = d[i:i + 16]; v = bytes([len(c), i >> 8, i & 255, 0]) + c; o += ':' + (v + bytes([-sum(v) & 255])).hex().upper() + '\r\n'
        return (o + ':00000001FF\r\n').encode()
    d = Board()
    with tempfile.TemporaryDirectory() as t:
        for n, x in (('Railduino.hex', hexf(fw('led'))), ('Railduino.bin', fw('led'))):
            f = os.path.join(t, n); open(f, 'wb').write(x); b = Safari(d.url + '/', password=d.password, file=f); b.until(LIVE)
            b.js("document.querySelector('nav [data-p=upd]').click()"); time.sleep(1); b.js("(()=>{D.webUpdate=1;view()})()"); b.js("document.getElementById('uf').click()") # ukázková deska aktualizaci přes web neumí a výběr by zamkla
            check(f'{n} jde vybrat z disku a načte se', b.until("document.getElementById('un').textContent.includes('LED 9.9 zkouska')", 8), (b.do('asked'), b.js("document.getElementById('um').textContent"))); b.close()

def clicks(lang, w):
    W.CHROME = 'Safari (WebKit)'; W.browser = lambda url, w, h, d: subprocess.Popen([EXE, url, str(w), str(h)], stdin=subprocess.PIPE, stdout=subprocess.DEVNULL)
    return W.one(lang, w, 1000)


if __name__ == '__main__':
    if sys.platform != 'darwin': sys.exit('Jádro Safari je jen na Macu.')
    if sys.argv[1:2] == ['clicks']: print(json.dumps(clicks(sys.argv[2], int(sys.argv[3])))); sys.exit()
    if not os.path.exists(EXE) or os.path.getmtime(EXE) < os.path.getmtime(SRC): os.makedirs(os.path.dirname(EXE), exist_ok=True); subprocess.run(['swiftc', '-O', '-o', EXE, SRC], check=True)
    if sys.argv[1:2] == ['prihlaseni']:
        u, p = sys.argv[2].rstrip('/'), sys.argv[3]; b = Safari(u + '/', password=p, delay=5000); walk(b, u); b.close()
    else:
        runs = [(l, w) for l in ('cs', 'en') for w in (375, 1280)]; ps = [subprocess.Popen([sys.executable, __file__, 'clicks', l, str(w)], stdout=subprocess.PIPE, text=True) for l, w in runs]
        for (l, w), p in zip(runs, ps): r = json.loads(p.communicate()[0]); e = [x for x in r if not x[1]]; check(f'proklikání {l}, šířka {w}: {len(r) - len(e)} z {len(r)}', not e, e)
        login(); old_bug(); files()
    print(f'{sum(RES)} z {len(RES)} v pořádku'); sys.exit(not all(RES))
