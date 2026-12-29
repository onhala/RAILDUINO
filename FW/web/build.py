#!/usr/bin/env python3
"""Builds the page of the LED module: index.html + app.js + view.js + lang/*.json -> ../LIBS/RailduinoPanel/panel_page.h

  python3 build.py            all languages
  python3 build.py en cs      only these languages (English is always included)
  python3 build.py --check    only checks that panel_page.h is up to date

New language: copy lang/en.json to lang/xx.json and translate the texts on the right. It appears in the page by itself.
"""
import glob, gzip, hashlib, json, os, re, shutil, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__)); OUT = os.path.join(HERE, '../LIBS/RailduinoPanel/panel_page.h')


def read(n): return open(os.path.join(HERE, n), encoding='utf-8').read()


def page(want):
    names = sorted(os.path.basename(f)[:-5] for f in glob.glob(os.path.join(HERE, 'lang/*.json')))
    langs = {n: json.loads(read(f'lang/{n}.json')) for n in names if not want or n in want or n == 'en'}
    script, html = read('app.js') + read('view.js'), read('index.html')
    used = set(re.findall(r'data-t="(\w+)"', html)) | set(re.findall(r"\bt\('(\w+)'", script))
    for k in sorted(used - set(langs['en'])): sys.exit(f'lang/en.json: missing text "{k}"')
    for n, d in langs.items():
        for k in langs['en']:
            if k not in d: print(f'lang/{n}.json: missing "{k}", English is used')
            elif sorted(re.findall(r"\{\w+\}", d[k])) != sorted(re.findall(r"\{\w+\}", langs["en"][k])): sys.exit(f'lang/{n}.json: different {{}} in "{k}"')
        for k in d:
            if k not in langs['en']: print(f'lang/{n}.json: "{k}" is not in English, not used')
    # No minifier, only comments and indentation are removed
    script = '\n'.join(l for l in (x.strip() for x in script.splitlines()) if l and not l.startswith('//'))
    # Keys are often put together from parts, so an unused text is only reported
    # The keys are stored only once, it saves about 700 bytes of flash. English events are shown as the module sends them
    js = lambda x: json.dumps(x, ensure_ascii=False, separators=(',', ':')).replace('</', '<\\/')
    keys = list(langs['en'])
    data = js({n: [0 if n == 'en' and k == 'ev:' + d.get(k, '') else d.get(k, langs['en'][k]) for k in keys] for n, d in langs.items()})
    data += ",KEYS='" + '|'.join(keys) + "'.split('|');\nfor(const l in LANGS)LANGS[l]=Object.fromEntries(KEYS.map((k,i)=>[k,LANGS[l][i]]).filter(x=>x[1]))"
    return html.replace('<script src="app.js"></script>', '<script>{const LANGS=' + data + ';\n' + script + '}</script>'), list(langs)


def compress(raw):
    """7-Zip makes the page about 1 kB smaller than zlib, it is used if it is installed"""
    best = gzip.compress(raw, 9, mtime=0); tool = shutil.which('7z') or shutil.which('7zz')
    if not tool: print('7z is not installed, the page will be about 1 kB bigger'); return best
    z = subprocess.run([tool, 'a', '-tgzip', '-mx=9', '-mfb=258', '-mpass=15', '-si', '-so', 'x'], input=raw, capture_output=True, check=True).stdout
    # Only the data is taken: header without name and time
    d = z[10 + (z.index(0, 10) - 9 if z[3] & 8 else 0):]; z = best[:10] + d
    assert gzip.decompress(z) == raw
    return min(best, z, key=len)


def main():
    args = [a for a in sys.argv[1:] if a != '--check']
    html, langs = page(args)
    raw = html.encode(); tag = hashlib.sha256(raw).hexdigest()[:12]
    old = open(OUT, encoding='utf-8').read() if os.path.exists(OUT) else ''
    if '--check' in sys.argv:
        # The compressed bytes depend on the version of zlib, so the content is compared by its tag
        if f'panelTag[] PROGMEM = "led-{tag}"' not in old: sys.exit('panel_page.h is old, run FW/web/build.py')
        print('panel_page.h is up to date'); return
    z = compress(raw)
    with open(OUT, 'w', encoding='utf-8') as f:
        f.write(f'// Created by FW/web/build.py, do not edit. Languages: {", ".join(langs)}. {len(raw)} bytes before compression.\n')
        f.write(f'#ifndef RAILDUINO_PANEL_PAGE_H\n#define RAILDUINO_PANEL_PAGE_H\nconst char panelTag[] PROGMEM = "led-{tag}";\nconst uint8_t panelPage[] PROGMEM = {{\n')
        for i in range(0, len(z), 32): f.write(','.join(map(str, z[i:i + 32])) + ',\n')
        f.write('};\n#endif\n')
    print(f'{len(raw)} bytes, compressed {len(z)}, languages {", ".join(langs)}')


if __name__ == "__main__": main()
