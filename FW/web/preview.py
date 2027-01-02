#!/usr/bin/env python3
# Copyright (C) 2026-2027  Ondřej Hala
# SPDX-License-Identifier: GPL-3.0-or-later
"""Page of the LED module without a module: python3 preview.py [port], then http://127.0.0.1:8099
State of the pretended module: http://127.0.0.1:8099/mode?ok | off | busy | login | restart | many (20 sensors) | usb (without 24 V) | wire (faults of 1-Wire) | open (nobody on 1-Wire) | quiet (no command yet) | nopw (no password) | lost (password was not saved) | damaged (firmware) | lowv (5 V too low) | dip (switch changed) | no5v (sensors without 5 V)"""
import http.server, json, os, runpy, sys, time
HERE = os.path.dirname(os.path.abspath(__file__)); port = int(sys.argv[1]) if len(sys.argv) > 1 else 8099
mode, start, find, pause, sweep, asked, vcc = 'ok', time.time() - 4000, 0, 0, None, 0, 0
LED = [[0, 0, 0, 0, 0] for _ in range(16)]; LED[0] = [255, 0, 0, 200, 0]; LED[1] = [0, 80, 255, 255, 1000]; LED[4] = [255, 150, 40, 90, 0]; LED[9] = [0, 200, 60, 255, 0]
AO = [20, 0, 0, 0, 0, 120, 0, 0, 0, 0, 0, 240]
BUS = {'ok': [[0, 4990], [0, 4980]], 'wire': [[1, 40], [0, 4960, '3aaa00000001']], 'open': [[2, 4990], [2, 4990]], 'no5v': [[0, 4010], [0, 4990]]}
WIRE = [dict(bus=1, sn='26aaaa000001', ok=1, err=12, age=700, n=140, none=12, temp=23.44, vad=2.31, vsens=0.021), dict(bus=2, sn='28bbbb000002', ok=1, err=0, age=20, n=140, bad=9, temp=21.5), dict(bus=2, sn='28bbbb000003', ok=1, err=0, age=22, n=140, hot=3, temp=85.0), dict(bus=2, sn='28bbbb000004', ok=1, err=0, age=24, n=140, bad=1, temp=20.94)]
S = dict(addr=15, ip='192.0.2.15', gw='192.0.2.1', mac='02:00:00:00:00:0F', ver='LED 1.1 preview', modbus=0, modbusOn=0, dip=31, cycle=60000, more=[0, 0], webUpdate=0, lock=207, oldNames=0, desc='')


def live():
    n = time.time(); a = int(n % 60)
    many = [dict(bus=1 + i // 15, sn=('26' if i % 3 else '28') + f'{i * 7919 + 4096:010x}', ok=int(i != 9), err=2 if i == 4 else 0, age=(a + i * 3) % 60, temp=round(19 + i * .73 % 7, 2), **(dict(vad=2.0 + i * .05, vsens=i * .004) if i % 3 else {})) for i in range(20)] if mode == 'many' else None
    ao, sw = AO[:], [0]
    if sweep and n < sweep[5]:
        i, f, t, way, t0, end = sweep; pos = (n - t0) % (2 * way); ao[i - 1] = round(f + (t - f) * (pos if pos <= way else 2 * way - pos) / way); sw = [i, f, t, int(end - n)]
    return dict(led=LED, ao=ao, sweep=sw, sensors=many or (WIRE if mode == 'wire' else None) or [dict(bus=1, sn='26aaaa000001', ok=1, err=0, age=a, n=140, temp=23.44, vad=2.31, vsens=0.021), dict(bus=2, sn='28bbbb000002', ok=1, err=0, age=a, n=140, temp=21.5)],
                bus=BUS.get(mode, BUS['ok']), cmdAge=-1 if mode == 'quiet' else int(n % 40), up=int(n - start), supply=0 if mode == 'usb' else 1, dipNow=63 if mode == 'dip' else 31, light=int(mode[5:]) if mode.startswith('light') else 0 if pause > n else 1, find=max(0, int(find - n)), testLed=0, passwordSet=int(mode not in ('nopw', 'lost')), **({'passLost': 1} if mode == 'lost' else {'fwBad': 1} if mode == 'damaged' else {'lowV': 1} if mode == 'lowv' else {}), masterIP='0.0.0.0', lastCommandIP='192.0.2.10', lastRejectedIP='0.0.0.0', rejected=0, pause=max(0, int(pause - n)))


class H(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def out(self, code, body='', kind='application/json', **h):
        b = body.encode() if isinstance(body, str) else body
        self.send_response(code); self.send_header('Content-Type', kind); self.send_header('Content-Length', str(len(b)))
        for k, v in h.items(): self.send_header(k.replace('_', '-'), v)
        self.end_headers()
        for i in range(0, len(b), 512 if mode == 'slow' else len(b) or 1): self.wfile.write(b[i:i + 512 if mode == 'slow' else None]); time.sleep(.05 if mode == 'slow' else 0)
    def do_GET(self):
        global mode, start, find, pause, sweep, asked, vcc
        p, _, q = self.path.partition('?')
        if p == '/mode': mode = q; self.out(200, mode); return
        if p in ('/', '/debug', '/update'):
            g = runpy.run_path(os.path.join(HERE, 'build.py'), run_name='x'); self.out(200, g['page']([])[0].replace('<script>{', '<script>').replace('}</script>', '</script>'), 'text/html; charset=utf-8')  # variables are reachable from the console; return
        if mode == 'off': time.sleep(8); self.close_connection = True; return
        if mode == 'restart': mode = 'ok'; start = time.time()
        if mode == 'busy' and p == '/live': self.out(503, '', X_Code='busy'); return
        if p == '/asked': self.out(200, str(asked)); return
        asked += 1
        if mode == 'login': self.out(401); return
        if mode == 'lim': self.out(429, '', X_Code='pwLocked'); return
        if p == '/live': self.out(200, json.dumps(live()))
        elif p == '/status': self.out(200, json.dumps({**S, **live()}))
        elif p == '/log': self.out(200, json.dumps(dict(now=9000, first=0, next=3, rows=[] if q != 'since=0' else [[0, 1000, '192.0.2.10', 24, 'rail15 led1 rgb 255', 0], [5, 2000, '', 40, 'rail15 1w1 26aaaa000001 23.44 2.31 0.021', 1], [6, 3000, '', 0, 'gateway does not answer ping', 2]])))
        elif p == '/health': self.out(200, json.dumps(dict(flash=[2 if mode == 'damaged' else 1, '7DCD69EA'], up=4000, last='power on', restarts=0, loops=1992, maxLoop=93, longStage='onewire', longStageMs=90, free=1900, minFree=1500, heapFree=40, heapBlocks=2, stages=dict(web=4), commands=1200, commandsPerSecond=1, vcc=vcc or 5140, vccMin=vcc or 5090, vccRef=1066 if vcc else 1100, ping=dict(ok=40, ms=1, noArp=0, noReply=1))))
        elif p == '/update/info': self.out(200, json.dumps(dict(fw='RAILDUINO-FW:1:led:LED 1.1 preview;', max=121856, size=0, received=0)))
        elif p == '/command':
            k = dict(x.split('=') for x in q.split('&'))
            if 'ao' in k: AO[int(k['ao']) - 1] = int(k['val'])
            if 'sweep' in k: sweep = (int(k['sweep']), int(k['from']), int(k['to']), int(k['time']), time.time(), time.time() + 60 * int(k['min'])) if k['sweep'] != '0' else None
            if 'vcc' in k: vcc = int(k['vcc'])
            if 'find' in k: find = time.time() + 30 * int(k['find'])
            if 'led' in k:
                x = LED[int(k['led']) - 1]
                if 'rgb' in k: x[:3] = bytes.fromhex(k['rgb'])
                if 'dim' in k: x[3] = int(k['dim'])
                if 'blk' in k: x[4] = int(k['blk'])
            self.out(200, 'OK', 'text/plain')
        elif p == '/password' and q == 'reset=1' and self.headers.get('X-Old') != 'YWRtaW46c3ByYXZuZTE=': self.out(403, 'wrong', 'text/plain', X_Code='pwWrong')  # spravne1
        elif p == '/pause': pause = time.time() + 60 * int(q.split('=')[1]); self.out(200, 'OK')
        else: self.out(200, 'OK', 'text/plain')


if __name__ == '__main__': http.server.ThreadingHTTPServer(('127.0.0.1', port), H).serve_forever()
