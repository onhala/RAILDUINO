# Copyright (C) 2026-2027  Ondřej Hala
# SPDX-License-Identifier: GPL-3.0-or-later
import sys,time,json,re
from playwright.sync_api import sync_playwright
kind,port=sys.argv[1],sys.argv[2]; U=f'http://127.0.0.1:{port}'
P='Tajne-Heslo 1'; msgs=[]; ok=[]
def check(n,c): ok.append((n,bool(c))); print(('OK   ' if c else 'FAIL ')+n,flush=True)
with sync_playwright() as p:
    b=p.chromium.launch(args=['--no-proxy-server']); T=150000
    def page(ctx):
        pg=ctx.new_page(); pg.set_default_timeout(T)
        pg.on('dialog',lambda d:(msgs.append(d.message),d.accept())); pg.on('pageerror',lambda e:(msgs.append('JSERR '+str(e)),print('JSERR',e)))
        return pg
    c=b.new_context(viewport={'width':1100,'height':900}); g=page(c); g.goto(U+'/')
    g.wait_for_function("document.getElementById('secLast').textContent!=''"); 
    check('warning without password visible',g.is_visible('#secWarn')); check('old password hidden',not g.is_visible('#oldPass'))
    if kind=='r': g.check('#relay3',no_wait_after=True) if False else g.evaluate("sendCommand('relay3',1)")
    else: g.evaluate("cmd('ao=1&val=5')")
    g.wait_for_timeout(3000); check('control refused before password',any('Read only' in m for m in msgs))
    g.fill('#newPass','kratke'); g.click('text=Save password'); g.wait_for_timeout(300); check('short password refused',any('8-30' in m for m in msgs))
    g.fill('#newPass',P); g.fill('#newPass2','jine heslo'); g.click('text=Save password'); g.wait_for_timeout(300); check('mismatch refused',any('do not match' in m for m in msgs))
    g.fill('#newPass2',P); 
    with g.expect_event('dialog'): g.click('text=Save password')
    check('password saved',any('Password saved' in m for m in msgs)); g.close(); c.close()
    c=b.new_context(); g=page(c)
    try: r=g.goto(U+'/'); check('401 without login',r.status==401)
    except Exception as e: check('401 without login','INVALID_AUTH' in str(e))
    c.close()
    c=b.new_context(viewport={'width':1100,'height':1300},http_credentials={'username':'admin','password':P},accept_downloads=True); g=page(c); msgs.clear()
    r=g.goto(U+'/'); check('page with login',r.status==200); g.wait_for_function("document.getElementById('secLast').textContent=='192.168.50.10'"); check('last command address shown',True)
    if kind=='r':
        g.wait_for_function("document.getElementById('di_status2').textContent=='1'"); check('input state shown',True)
        g.click('#relay3'); g.wait_for_function("fetch('/status').then(r=>r.json()).then(d=>d.relays[2]==1)"); check('relay switched from web',True)
        g.fill('#description','Rozvadec 1NP'); g.press('#description','Tab'); g.wait_for_timeout(4000)
        check('description saved','Rozvadec' in g.evaluate("fetch('/status').then(r=>r.json()).then(d=>d.description)"))
        n=g.evaluate("sendCommand.toString().length"); g.fill('#alias_relay_3','Čerpadlo'); g.press('#alias_relay_3','Tab'); g.wait_for_timeout(4000)
        print(g.evaluate("fetch('/status').then(r=>r.json()).then(d=>d.alias_relays[2])"))
    else:
        g.wait_for_selector('#leds tr:nth-child(16)'); check('16 LED and 12 AO rows',g.locator('#leds tr').count()==16 and g.locator('#aos tr').count()==12)
        g.evaluate("(()=>{let e=document.getElementById('c5');e.value='#ff8000';e.onchange({target:e});})()"); g.wait_for_function("fetch('/status').then(r=>r.json()).then(d=>d.led[4].slice(0,3).join()=='255,128,0')"); check('color set from web',True)
        g.fill('#b5','700'); g.press('#b5','Tab'); g.wait_for_function("fetch('/status').then(r=>r.json()).then(d=>d.led[4][4]==700)"); check('breathing set',True)
        g.fill('#leds tr:nth-child(5) .name','Světlo <b> žluťoučký "kůň" 1'); g.press('#leds tr:nth-child(5) .name','Tab'); g.wait_for_timeout(4000)
        nm=g.evaluate("fetch('/status').then(r=>r.json()).then(d=>d.ledNames[4])"); print(nm); check('name with diacritics, no HTML characters',nm=='Světlo b žluťoučký kůň 1')
        g.click('#leds tr:nth-child(2) input[value=Test]'); g.wait_for_timeout(1500); g.check('#modbus') if False else None
    g.click('text=Use last'); check('miniserver filled',g.input_value('#masterIP')=='192.168.50.10')
    with g.expect_event('dialog'): g.click("input[onclick='saveIP()']")
    check('IP saved',any('Master IP saved' in m for m in msgs)); g.wait_for_timeout(2500); g.screenshot(path=f'e2e_{kind}_main.png',full_page=True)
    g.click("input[value=Debug]"); g.wait_for_selector('#log tr:nth-child(4)'); g.wait_for_function("document.getElementById('health').textContent.includes('loops/s')")
    msgs.clear(); g.click('text=Pause Miniserver'); g.wait_for_selector('#pause.on'); check('pause on, warning shown',any('alarms' in m for m in msgs))
    g.fill('#tc','ro5 on' if kind=='r' else 'ao2 77'); g.click('text=Run'); g.wait_for_selector('#log tr.t7'); check('test command in log',True)
    g.wait_for_selector('#log tr.t1'); check('held commands in log',True); g.wait_for_selector('#log tr.t4'); check('unknown command in log',True)
    d=g.evaluate("fetch('/status').then(r=>r.json())"); check('test command executed during pause',(d['relays'][4]==1) if kind=='r' else d['ao'][1]==77); check('pause in status',d['pause']>200)
    g.wait_for_timeout(1500); g.screenshot(path=f'e2e_{kind}_debug.png')
    g.select_option('#kind','p'); check('filter problems',g.locator('#log tr').count()>0 and g.locator('#log tr.t5').count()==0)
    with g.expect_download() as dl: g.click('text=Save CSV')
    csv=open(dl.value.path(),encoding='utf-8-sig').read(); check('CSV export',csv.startswith('No.;Time') and 'UNKNOWN' in csv)
    g.select_option('#kind',''); g.click("input[value=Resume]"); g.wait_for_selector('#pause:not(.on)'); check('resume',True)
    print(g.text_content('#health')); check('no JS errors',not any('JSERR' in m for m in msgs)); b.close()
print(sum(o for _,o in ok),'/',len(ok))
