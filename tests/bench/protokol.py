#!/usr/bin/env python3
"""Zkušební protokol desky ze záznamu noční zkoušky (noc_led.py).

  python3 protokol.py SLOŽKA_S_VÝSLEDKY [--commit abc1234] [--hex LED.hex]   založí tests/protokoly/<verze>.md
  python3 protokol.py SLOŽKA_S_VÝSLEDKY --prepsat                            obnoví jen naměřenou část, ruční nechá být
  python3 protokol.py --kontrola origin/master                              pro GitHub: má změněný firmware vyhovující protokol?

Do protokolu nejdou adresy sítě ani čísla čidel, repozitář je veřejný. Potřebuje jen Python 3.8.
"""
import argparse, collections, hashlib, json, os, re, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(os.path.dirname(HERE)); OUT = os.path.join(ROOT, 'tests', 'protokoly')
sys.path.insert(0, HERE)
from noc_led import ALERT, LOOP_MAX, RAM_MIN, VCC_MIN, WEB_MAX
START, END = '<!-- naměřeno: přepisuje protokol.py -->', '<!-- konec naměřené části -->'
HOURS = 7.5   # kratší běh není celá zkouška
FIRMWARES = {'FW/Railduino_LED.ino': r'#define fwVer "([^"]+)"', 'FW/Railduino_2_1/Railduino_2_1.ino': r'#define FW_VERSION "([^"]+)"'}


def name(ver): return ('LED_' if 'LED' in ver else 'rele_') + re.findall(r'\d{8}[\d.]*', ver)[-1] + '.md'
def num(x, d=0): return f'{x:,.{d}f}'.replace(',', ' ').replace('.', ',')
def stamp(t): return f'{time.localtime(t).tm_mday}. {time.localtime(t).tm_mon}. {time.strftime("%Y %H:%M", time.localtime(t))}'


def measured(folder, commit, hexfile):
    R = collections.defaultdict(list)
    for line in open(os.path.join(folder, 'zaznam.jsonl'), encoding='utf-8'):
        try: r = json.loads(line)
        except ValueError: continue   # nedopsaný poslední řádek
        R[r['kind']].append(r)
    parts, runs, states = R['cast'], R['mereni'], R['stav']; ver = R['status'][-1]['ver']
    if not parts: sys.exit('V záznamu není žádná dokončená část.')
    bad = [p for p in parts if not p['ok']]; t0 = min(R['status'][0]['t'], parts[0]['t']); hours = (parts[-1]['t'] - t0) / 3600
    log = os.path.join(folder, 'prubeh.log'); done = os.path.exists(log) and 'Hotovo:' in open(log, encoding='utf-8').read()
    events = collections.Counter(e['text'] for e in R['udalost']); wrong = {k: v for k, v in events.items() if re.search(ALERT, k)}
    full = [r for r in runs if r['odeslano'] and r['odeslano'] == r['provedeno']]; board = R['status'][-1]
    worst = lambda key, src: max((r[key] for r in src), default=None)
    ram = min([s['minFree'] for s in states] + [r['min_ram'] for r in runs]); web = worst('web_krok', runs); loop = worst('nejdelsi_pruchod', runs); vcc = min((s['vccMin'] for s in states if s.get('vccMin')), default=None)
    flash = next((s['flash'] for s in reversed(states) if s.get('flash')), None); mark = lambda ok: '✅' if ok else '❌'
    L = [START, '', '## Firmware a deska', '', '| Údaj | Hodnota |', '| :--- | :--- |', f'| Verze podle desky | `{ver}` |', f'| Commit | {"`" + commit + "`" if commit else "nezaznamenáno"} |']
    L.append(f'| Soubor `.hex`, SHA-256 | {"`" + hashlib.sha256(open(hexfile, "rb").read()).hexdigest() + "`" if hexfile else "nezaznamenáno"} |')
    L.append(f'| Součet firmwaru na desce | {"`" + flash[1] + "`, " + {0: "deska ho ještě nedopočítala", 1: "v pořádku", 2: "POŠKOZENÝ"}[flash[0]] if flash else "tahle verze ho nehlásí"} |')
    L += [f'| Adresa, Modbus TCP po startu | {board["addr"]}, {"zapnutý" if R["status"][0]["modbus"] else "vypnutý"} |', f'| Začátek a délka | {stamp(t0)}, {num(hours, 1)} h{"" if done else ", zkouška ještě běží"} |', '']
    L += ['## Meze', '', '| Co se hlídá | Mez | Naměřeno | |', '| :--- | :--- | :--- | :-: |', f'| Dokončené části | všechny | {len(parts) - len(bad)}/{len(parts)} | {mark(not bad)} |', f'| Délka | aspoň {num(HOURS, 1)} h | {num(hours, 1)} h | {mark(hours >= HOURS)} |',
          f'| Nejdelší průchod programem | {LOOP_MAX} ms | {loop} ms | {mark(loop <= LOOP_MAX)} |', f'| Web v kuse | {WEB_MAX} ms | {web} ms | {mark(web <= WEB_MAX)} |', f'| Nejméně volné RAM | {RAM_MIN} B | {num(ram)} B | {mark(ram >= RAM_MIN)} |']
    L += [f'| Nejnižší 5 V podle desky | {num(VCC_MIN)} mV | {num(vcc)} mV | {mark(vcc >= VCC_MIN)} |' if vcc else '| Nejnižší 5 V podle desky | | neměřeno | |', f'| Události, které nemají nastat | 0 | {sum(wrong.values())} | {mark(not wrong)} |', '',
          f'Příkazy: {num(sum(r["odeslano"] for r in runs))} odeslaných v měřených částech, beze ztráty {len(full)} z {sum(1 for r in runs if r["odeslano"])} měření. Nárazy a Maximum desky schválně posílají víc, než deska stíhá.', '']
    L += ['## Části zkoušky', '', '| Část | V pořádku | Poslední výsledek |', '| :--- | :-: | :--- |']
    for n in dict.fromkeys(p['nazev'] for p in parts):
        x = [p for p in parts if p['nazev'] == n]; L.append(f'| {n} | {sum(p["ok"] for p in x)}/{len(x)} | {clean(x[-1]["text"])} |')
    L += ['', f'## Chyby: {len(bad)}', '']
    for (n, why), c in collections.Counter((p['nazev'], re.sub(r'\d+', 'N', p['text'].split(' | ')[0])) for p in bad).items():
        x = [p for p in bad if p['nazev'] == n and re.sub(r'\d+', 'N', p['text'].split(' | ')[0]) == why]; L.append(f'- {c}× {n}: {clean(x[0]["text"].split(" | ")[0])}' + (' (první případ)' if c > 1 else ''))
    L += (['Žádné.'] if not bad else []) + ['', '## Události desky', ''] + ([f'- {"⚠️ " if k in wrong else ""}{v}× `{clean(k)}`' for k, v in sorted(events.items())] or ['Žádné.']) + ['', END]
    return ver, '\n'.join(L), not bad and not wrong, done and hours >= HOURS


def clean(s):
    """Bez adres sítě a čísel čidel"""
    return re.sub(r'\b(?:10|22|26|28|3b|42)[0-9a-f]{9,14}\b', 'čidlo', re.sub(r'\b\d{1,3}(?:\.\d{1,3}){3}\b', 'adresa', s)).replace('|', '/')


def check(base):
    """Každá deska se změněnou verzí potřebuje protokol se závěrem vyhovuje"""
    bad = 0
    for path, rx in FIRMWARES.items():
        new = re.search(rx, open(os.path.join(ROOT, path), encoding='utf-8', errors='replace').read())
        old = re.search(rx, subprocess.run(['git', 'show', f'{base}:{path}'], cwd=ROOT, capture_output=True, text=True, errors='replace').stdout)
        if not new: bad = 1; print(f'❌ {path}: verze nenalezena'); continue
        if old and old[1] == new[1]: print(f'– {new[1]}: verze se nemění'); continue
        f = os.path.join(OUT, name(new[1])); verdict = os.path.exists(f) and re.search(r'^\*\*Závěr:\*\* (.+)$', open(f, encoding='utf-8').read(), re.M)
        ok = bool(verdict and verdict[1].startswith('vyhovuje')); bad |= not ok
        print(f'{"✅" if ok else "❌"} {new[1]}: ' + (f'závěr „{verdict[1]}“' if verdict else f'chybí protokol tests/protokoly/{name(new[1])}'))
    return bad


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('slozka', nargs='?'); p.add_argument('--commit'); p.add_argument('--hex'); p.add_argument('--prepsat', action='store_true'); p.add_argument('--kontrola', metavar='VĚTEV'); a = p.parse_args()
    if a.kontrola: sys.exit(check(a.kontrola))
    if not a.slozka: p.error('chybí složka s výsledky')
    ver, text, good, whole = measured(a.slozka, a.commit, a.hex); f = os.path.join(OUT, name(ver))
    if a.prepsat:
        s = open(f, encoding='utf-8').read(); i, j = s.index(START), s.index(END) + len(END); s = s[:i] + text + s[j:]
    else:
        if os.path.exists(f): sys.exit(f'{f} už existuje. Naměřenou část obnoví --prepsat.')
        s = open(os.path.join(OUT, 'sablona.md'), encoding='utf-8').read().replace('{verze}', ver).replace('{naměřeno}', text)
    open(f, 'w', encoding='utf-8').write(s)
    print(os.path.relpath(f, ROOT)); print('Automatická část:', ('bez chyby' if good else 'S CHYBAMI') + ('' if whole else ', NEÚPLNÁ') + '. Závěr doplň ručně.')
