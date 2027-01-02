# Copyright (C) 2026-2027  Ondřej Hala
# SPDX-License-Identifier: GPL-3.0-or-later
"""Spustí testy ze složky ../bench proti simulované desce, člověka nahrazuje třída Op.  Volá se přes run.py bench"""
import sys,os,time as T,types,threading,socket,subprocess,http.client,re
HERE=os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0,os.path.join(HERE,'../bench')); import railduino_test as R
# Simulátor je pomalejší než skutečný čas, program pro testy proto počítá čas K-krát pomaleji
K=float(os.environ.get('K','8')); led=sys.argv[1]=='led'; ARGS=sys.argv[2:]+(['--led'] if led else [])
base=8400+(100 if led else 0)+int(os.environ.get('OFF','0')); HT,UL,UI=base,base+10,base+20
ft=types.SimpleNamespace(time=lambda:T.time()/K,sleep=lambda s:T.sleep(s*K),strftime=T.strftime,monotonic=lambda:T.monotonic()/K); R.time=ft
class C:
    def __init__(s): s.c=threading.Condition()
    def __enter__(s): return s.c.__enter__()
    def __exit__(s,*a): return s.c.__exit__(*a)
    def wait(s,t): return s.c.wait(t*K)
    def notify_all(s): s.c.notify_all()
R.threading=types.SimpleNamespace(Thread=threading.Thread,Condition=C)
O=http.client.HTTPConnection
R.http=types.SimpleNamespace(client=types.SimpleNamespace(HTTPConnection=lambda h,p,timeout=10:O(h,p,timeout=timeout*K),HTTPException=http.client.HTTPException))
cs=socket.socket(socket.AF_INET,socket.SOCK_DGRAM); cs.settimeout(20)
def ctl(m):
    for _ in range(5):
        cs.sendto(m.encode(),('127.0.0.1',UI+1))
        try: cs.recvfrom(100); return
        except socket.timeout: pass
    print('CONTROL LOST',m)
wrong=os.environ.get('WRONG','')
class Op(R.Operator):
    def say(s,t): print(t,flush=True)
    def later(s,d,f): threading.Thread(target=lambda:(ft.sleep(d),f()),daemon=True).start()
    def do(s,t,key=None):
        print('👉',t,'|',key,flush=True)
        if key=='power' : ctl('power')
        if key=='lan0': ctl('lan 0')
        if key=='lan1': ctl('lan 1')
        if key=='ow0': [ctl(f'ow {i} 0') for i in range(3)]
        if key=='ow1': [ctl(f'ow {i} 1') for i in range(3)]
    hw=None
    def hint(s,t,key=None):
        print('👉',t,'|',key,flush=True)
        if key=='touch':
            def f():
                for i in range(1,25):
                    if wrong=='di7' and i==7: continue
                    ctl(f'di {i} 1'); ft.sleep(.4); ctl(f'di {i} 0'); ft.sleep(.2)
            s.later(1,f)
        if key=='warm': s.later(5,lambda:ctl('temp 0 29.5'))
        if key=='cut': s.later(4,lambda:ctl('power'))
        if key and re.match(r'h\d',key): ctl('loop 1')
    def yes(s,t,key=None): print('❓',t,'-> ano',flush=True); return True
    def number(s,t,key=None):
        v={'pwm':12.1,'vcc':24.0}.get(key,5.02 if key.startswith('lao') else 24.0); print('❓',t,'->',v,flush=True); return v
if __name__=='__main__':
    n='led' if led else 'relay'; d=os.path.join(HERE,'out','run','bench_'+n); os.makedirs(d,exist_ok=True); os.chdir(d)
    env=dict(os.environ,OWD=n,UDPIN=str(UI),UDPOUT=str(UL),BOOT=os.environ.get('BOOT') or os.path.join(HERE,'out','boot.bin'))
    if 'rychly' not in ARGS: env['LOOP']='1'
    log=open('log','w'); p=subprocess.Popen([os.path.join(HERE,'out','board'),os.path.join(HERE,'out',n,n+'.ino.elf'),'3' if led else '15','90000000','-','0','/dev/null','0',str(HT)],stdout=log,stderr=subprocess.STDOUT,env=env)
    T.sleep(4*K)
    try: r=R.main(Op(),ARGS+['--ip','127.0.0.1','--http-port',str(HT),'--udp-port',str(UI),'--listen-port',str(UL),'--heslo','Tajne-Heslo1','--adresa','3' if led else '15','--opravdu'])
    finally: p.terminate()
    sys.exit(1 if r else 0)
