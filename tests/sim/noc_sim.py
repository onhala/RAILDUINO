# Copyright (C) 2026-2027  Ondřej Hala
# SPDX-License-Identifier: GPL-3.0-or-later
"""Zkrácený průchod noční sady ../bench/noc_led.py proti simulované LED desce.  Volá se přes run.py noc"""
import os, subprocess, sys, time
HERE = os.path.dirname(os.path.abspath(__file__)); K = os.environ.get('K', '6'); d = os.path.join(HERE, 'out/run/noc'); os.makedirs(d, exist_ok=True); os.chdir(d)
for f in os.listdir(d):
    if os.path.isfile(f): os.remove(f)
env = dict(os.environ, W5100='1', TXLAG='0.4', PINGLAG='0.6', OWD='led', UDPIN='8720', UDPOUT='8730', BOOT=os.path.join(HERE, 'boot2013.bin'), LOCK='0xCF')   # zavaděč jako na továrních deskách
p = subprocess.Popen([os.path.join(HERE, 'out/board'), os.path.join(HERE, 'out/led/led.ino.elf'), '3', '90000000', '-', '0', '/dev/null', '0', '8700'], stdout=open('log', 'w'), stderr=subprocess.STDOUT, env=env)
time.sleep(4 * float(K))
try: r = subprocess.run([sys.executable, '-u', os.path.join(HERE, '../bench/noc_led.py'), '--ip', '127.0.0.1', '--adresa', '3', '--port-web', '8700', '--port-prikazu', '8720', '--port-zprav', '8730', '--slozka', d, '--zkouska', '--bez-modbus', '--simulator', '--aktualizace', os.path.join(HERE, '../bench/firmware'), '--pomalu', K, *sys.argv[1:]]).returncode
finally: p.terminate()
sys.exit(r)
