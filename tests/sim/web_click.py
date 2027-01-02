#!/usr/bin/env python3
"""Proklikání webu LED desky ve skutečném prohlížeči proti ukázkovým datům (FW/web/preview.py). Asi půl minuty, deska ani Docker nejsou potřeba.

  python3 web_click.py            telefon i počítač, česky i anglicky. Prohlížeč najde sám, jinou cestu dej do proměnné CHROME

Kontroluje chyby v JavaScriptu, šířku stránky, chybějící texty a hlavní cesty: LED, AO, zkouška rozsahu, čidla, ladění, nastavení.
"""
import glob, http.server, json, os, runpy, shutil, subprocess, sys, tempfile, threading
HERE = os.path.dirname(os.path.abspath(__file__)); WEB = os.path.join(HERE, '../../FW/web')
FOUND = [f for d in ('~/Library/Caches', '~/.cache') for f in sorted(glob.glob(os.path.expanduser(d + '/ms-playwright/chromium_headless_shell-*/*/*')), reverse=True) if os.path.basename(f) in ('headless_shell', 'chrome-headless-shell') and os.access(f, os.X_OK)]
CHROME = os.environ.get('CHROME') or next(iter(FOUND), None) or shutil.which('chromium') or shutil.which('google-chrome') or '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome'

TEST = r'''<script>(()=>{const R=[],errs=[];addEventListener('error',e=>errs.push(e.message));addEventListener('unhandledrejection',e=>errs.push(String(e.reason)));
const q=i=>document.getElementById(i),w=ms=>new Promise(r=>setTimeout(r,ms)),vis=e=>!!e&&!!e.offsetParent,ok=(n,c,x)=>R.push([n,!!c,c?'':String(x??'')]);
const until=async(f,ms=9000)=>{const t=Date.now();while(Date.now()-t<ms){try{if(f())return true}catch(e){}await w(60)}return false};
const tab=p=>document.querySelector('nav [data-p='+p+']').click(),mode=async m=>{await fetch('/mode?'+m);await until(()=>false,1);next=0;await w(1200)},cmd1=u=>fetch(u);
const put=(i,v,ev='input')=>{q(i).value=v;q(i).dispatchEvent(new Event(ev,{bubbles:true}))};
const wide=n=>ok('šířka '+n,document.documentElement.scrollWidth<=innerWidth,document.documentElement.scrollWidth+' > '+innerWidth);
const raw=n=>{const m=document.body.innerText.match(/\{\w+\}|undefined|NaN|\bnull\b/g);ok('texty '+n,!m,m)};
addEventListener('load',async()=>{try{
ok('stránka se načte',await until(()=>q('msl').textContent),'');q('lang').value=LANGQ;q('lang').onchange();
ok('Miniserver je slyšet',q('msl').className=='ok');wide('Přehled');raw('Přehled');
const small=innerWidth<900;ok('LED: '+(small?'dlaždice':'nákres'),small?vis(q('leds')):vis(q('board'))&&!vis(q('leds')));
scrollTo(0,0);for(const[g,h]of[['g9','ledh'],['v5','aoh']]){q('board').scrollIntoView({block:'center'});await w(100);q(g).dispatchEvent(new MouseEvent('click',{bubbles:true}));await w(900);const a=q(h).getBoundingClientRect(),b=q(h).nextElementSibling.getBoundingClientRect();const c=q('aos').getBoundingClientRect();ok('kresba: po klepnutí na '+g+' je vidět ovládání',g=='v5'&&innerWidth<=640?c.top>=100&&c.bottom<innerHeight:a.top>=60&&a.bottom<innerHeight&&b.top<innerHeight-60,a.top+' '+b.bottom+' '+c.top)}
{const r=q('g0').getBoundingClientRect();ok('kresba: cíl LED i se svorkami',small?r.width>=24&&r.height>=44:r.height>90,r.width+'x'+r.height)}scrollTo(0,0);
document.querySelector('#leds [data-i="4"]').click();ok('LED 5 vybraná',q('ledh').textContent=='LED 5');
put('ec','#ff8000','change');ok('barva',await until(()=>D.led[4].slice(0,3).join()=='255,128,0'),D.led[4]);
put('ejn','77','change');ok('jas číslem i posuvníkem',await until(()=>D.led[4][3]==77&&q('ej').value=='77'),D.led[4]);
put('en','<b>Kůň</b>','change');ok('poznámka se nevykoná jako HTML',q('leds').children[4].innerHTML.includes('&lt;b&gt;'));
document.querySelector('[data-o="6"]').click();ok('AO 7 vybraný',q('aoh').textContent=='AO 7');
put('an','Ventil','change');ok('číslo výstupu zůstane i s poznámkou',q('aoh').textContent=='AO 7 · Ventil'&&document.querySelector('[data-o="6"]').textContent.startsWith('AO 7'));
put('ax','5');ok('napětí čeká na potvrzení',vis(q('ac'))&&D.ao[6]==0,D.ao[6]);
document.querySelector('[data-o="7"]').click();ok('jiný výstup zruší čekající napětí',!vis(q('ac')));document.querySelector('[data-o="6"]').click();
put('ax','11');ok('11 V nejde potvrdit',!vis(q('ac')));put('ax','5');q('acy').click();ok('napětí nastavené',await until(()=>D.ao[6]==128),D.ao[6]);
q('swc').click();ok('nastavení zkoušky vidět',vis(q('swf')));put('swf','8');put('swt','8');q('swb').click();ok('stejná napětí zkouška odmítne',q('swe').textContent&&!q('dlg').open);
put('swf','2');ok('tlačítko ukazuje napětí',/2.*8/.test(q('swb').textContent),q('swb').textContent);q('swb').click();ok('zkouška se ptá',q('dlg').open);q('dy').click();
ok('při zkoušce je místo spuštění zastavení',await until(()=>vis(q('swr'))&&!vis(q('swi'))));wide('při zkoušce');tab('set');ok('zkouška je vidět i jinde',vis(q('swn')));tab('home');
document.querySelector('#swr [data-a=swoff]').click();ok('zkouška jde zastavit',await until(()=>vis(q('swi'))));
const s=document.querySelector('#sens select');ok('typ čidla nevybraný',s.value==''&&!/ lx/.test(document.querySelector('#sens .s').lastChild.parentNode.children[4].textContent));s.value='hl';s.dispatchEvent(new Event('change'));ok('typ čidla ukáže světlo i vzorec',/84\u00a0lx/.test(q('sens').innerText)&&/4000/.test(q('sens').innerText));
ok('bez závady čidel není varování',!vis(q('sbad')));
await mode('wire');ok('zkrat',await until(()=>q('sens').innerText.includes(t('bus1'))));ok('neznámý čip',q('sens').innerText.includes('DS2413'));ok('mlčící čidlo',q('sens').innerText.includes(t('dNone',12)));ok('rušení',q('sens').innerText.includes(t('dNoise')));ok('85 °C',q('sens').innerText.includes(t('dHot',3)));ok('jedna chyba neplaší',document.querySelectorAll('#sens .er').length==4,document.querySelectorAll('#sens .er').length);
ok('závada čidla: varování jen pro zkrat a čidla mimo něj',q('sbp').textContent==[t('sbC',1),...D.sensors.filter(s=>s.bus==2&&s.err>1).map(s=>t('sbS',2,s.sn)),D.sensors.some(s=>s.bus==2&&s.err>1)?t('sbN'):''].filter(Boolean).join(' '),q('sbp').textContent);
for(const p of['dbg','upd','set']){tab(p);ok('závada čidla je vidět i na stránce '+p,vis(q('sbad')))}
await w(1000);/* dojede plynulý posun po předchozím klepnutí, v Safari ho další posun nezastaví */window.SL=[];addEventListener('scroll',()=>SL.push(Math.round(scrollY)));q('sbad').querySelector('button').click();await w(100);{const r=q('sens').getBoundingClientRect();ok('závada čidla: tlačítko ukáže čidla',page=='home'&&r.top>90&&r.top<innerHeight,[r.top,scrollY,innerHeight,document.body.scrollHeight,SL])}
{const S=D.sensors,B=D.bus,one=(e,b=0)=>{D.bus=[[b,4990],[0,4990]];D.sensors=[{...S[1],bus:1,sn:'28x',err:e}];sensors();return vis(q('sbad'))};
ok('jedno nepovedené čtení není závada, dvě ano',!one(1)&&one(2));ok('zkrat se hlásí jednou',one(5,1)&&q('sbp').textContent==t('sbC',1));D.supply=0;ok('bez 24 V se hlásí jen napájení',!one(5,1));D.supply=1;
D.bus=B;D.sensors=Array.from({length:5},(_,i)=>({...S[1],bus:2,sn:'28y'+i,err:9}));sensors();ok('víc závad: tři jmenovitě a počet',q('sbp').textContent.includes('28y2')&&!q('sbp').textContent.includes('28y3')&&q('sbp').textContent.includes(t('sbM',2)));D.sensors=S;sensors()}
await mode('dip');for(const p of['home','dbg','upd','set']){tab(p);ok('změněný DIP je nahoře na stránce '+p,await until(()=>vis(q('dipn'))&&q('dipc').textContent==t('dipCh',6,'OFF','ON')),q('dipc').textContent)}ok('a je vidět i u samotného přepínače, jen u něj',[...document.querySelectorAll('#dip .er')].map(e=>e.textContent).join()==t('dipNw','ON')&&!!q('dip').children[5].querySelector('.er'));tab('home');wide('závady');raw('závady');
await mode('open');ok('nikdo neodpovídá',await until(()=>q('sens').innerText.includes(t('bus2'))));
await mode('quiet');ok('bez příkazu',await until(()=>q('msl').className=='er'));
await mode('many');ok('20 čidel',await until(()=>document.querySelectorAll('#sens .s').length==20));
{const X=()=>[...document.querySelectorAll('#sens details')],bad=D.sensors.find(s=>s.err>1)||D.sensors.find(s=>s.err),i=D.sensors.findIndex(s=>!s.err&&s.ok),el=()=>document.querySelector('#sens summary[data-sn="'+D.sensors[i].sn+'"]');
ok('20 čidel: na telefonu jen teploty, na počítači vše',X()[i].open==!small,X()[i].open);ok('20 čidel: vadné je otevřené',document.querySelector('#sens summary[data-sn="'+bad.sn+'"]').parentNode.open);
if(small)ok('20 čidel: krátký seznam',q('sens').offsetHeight<1700,q('sens').offsetHeight);
el().click();el().focus();await w(50);sensors();ok('20 čidel: otevření i fokus přežijí obnovení',el().parentNode.open==small&&document.activeElement==el());el().click();await w(50);ok('20 čidel: cíl pro prst',el().offsetHeight>=44,el().offsetHeight)}wide('20 čidel');raw('20 čidel');
await mode('usb');ok('bez 24 V',await until(()=>vis(q('noPwr'))));
await mode('nopw');ok('bez hesla zamčené',await until(()=>vis(q('noPass'))&&q('acy').disabled&&q('ax').disabled&&q('swb').disabled));
ok('obecný text bez hesla',q('nph').textContent==t('npH'));
await mode('lost');ok('neuložené heslo',await until(()=>vis(q('noPass'))&&q('nph').textContent==t('nlH')&&q('npp').textContent==t('nlP')));wide('neuložené heslo');raw('neuložené heslo');
document.querySelector('#noPass [data-a=setPw]').click();ok('tlačítko vede na nastavení hesla',await until(()=>vis(q('p1'))));tab('home');
await mode('damaged');ok('poškozený firmware',await until(()=>vis(q('fwBad'))&&!vis(q('noPass'))));wide('poškozený firmware');raw('poškozený firmware');
await mode('lowv');ok('podpětí',await until(()=>vis(q('lowV'))&&!vis(q('fwBad'))));wide('podpětí');
await mode('dip');ok('změněný přepínač nahoře',await until(()=>vis(q('dipn'))&&q('dipc').textContent==t('dipCh',6,'OFF','ON')),q('dipc').textContent);wide('přepínač');raw('přepínač');
await mode('no5v');ok('čidla bez 5 V',await until(()=>q('sens').innerText.includes(t('bus4'))&&!vis(q('dipn'))));raw('čidla bez 5 V');
await mode('ok');ok('varování po odeznění zmizí',await until(()=>!vis(q('lowV'))&&!vis(q('fwBad'))&&!vis(q('noPass'))));
await mode('ok');await until(()=>!q('ax').disabled);
tab('dbg');{const[a,b,c]=['fk','ft','stop'].map(i=>q(i).getBoundingClientRect());ok('záznam: výběr, pole a tlačítko jsou na jednom řádku',Math.abs(a.top-b.top)<3&&Math.abs(b.top-c.top)<3&&b.width>=75,[a.top,b.top,c.top,b.width])}{const bad=Object.keys(LANGS[l]).filter(k=>/\d (s|ms|min|h|V|%|°C)(?![\wá-ž])/.test(t(k,1,2,3,4,5)));ok('číslo se neláme od jednotky v žádném textu',!bad.length&&/15\u00a0s/.test(t('lt9'))&&/\u00a0V$/.test(volt(9)),bad)}ok('ladění: první je záznam zpráv',document.querySelector('#dbg h2').textContent==t('log'));ok('záznam se načte',await until(()=>q('lb').children.length>1));ok('konec pauzy jen při pauze',!vis(q('pzr')));ok('popis jen v Přehledu',!vis(q('noDesc')));wide('Ladění');raw('Ladění');
document.querySelector('[data-a=pause]').click();q('dy').click();ok('pauza',await until(()=>vis(q('pzr'))));q('pzr').click();ok('konec pauzy',await until(()=>!vis(q('pzr'))));
tab('upd');ok('deska bez aktualizace přes web soubor ani nepřijme a řekne proč',q('uf').disabled&&q('um').textContent==t('uNo'));D.webUpdate=1;um('');view();ok('výběr souboru není omezený příponou (iPhone .hex nezná)',!q('uf').hasAttribute('accept')&&!q('uf').disabled);
const pick=async(n,d)=>{const x=new DataTransfer();x.items.add(new File([d],n));q('uf').files=x.files;q('un').textContent=q('um').textContent='';await load()},fwt=k=>new TextEncoder().encode('....RAILDUINO-FW:1:'+k+':LED 9.9 zkouska;....');
const hexf=(d,bad)=>{let o='';for(let i=0;i<d.length;i+=16){const c=[...d.slice(i,i+16)],v=[c.length,i>>8,i&255,0,...c];v.push(-v.reduce((p,y)=>p+y,0)-(bad?1:0)&255);o+=':'+v.map(y=>y.toString(16).padStart(2,'0')).join('').toUpperCase()+'\r\n'}return o+':00000001FF\r\n'};
for(const[n,d]of[['f.hex',hexf(fwt('led'))],['f.bin',fwt('led')],['bez pripony',fwt('led')]]){await pick(n,d);ok('soubor '+n+' jde načíst',q('un').textContent.includes('LED 9.9 zkouska')&&!q('um').textContent,q('un').textContent+'|'+q('um').textContent)}
for(const[n,d,k]of[['cizí deska',fwt('relay'),'uOther'],['poškozený hex',hexf(fwt('led'),1),'uBad'],['neúplný hex',hexf(fwt('led')).replace(':00000001FF',''),'uBad'],['obrázek',new Uint8Array([137,80,78,71,1,2,3]),'uBad']]){await pick('x',d);ok(n+' se odmítne',!q('un').textContent&&q('ug').disabled&&q('um').textContent==t(k,'relay'),q('um').textContent)}
wide('Aktualizace');raw('Aktualizace');tab('set');ok('základní nastavení ve třech částech',document.querySelectorAll('.fc dd').length==3);wide('Nastavení');raw('Nastavení');ok('kalibrace 5 V není mezi běžným nastavením',!q('set').contains(q('va')));tab('dbg');ok('měření 5 V: co deska měří',await until(()=>q('vs').textContent.includes(num(5.14,2)))&&!q('vc').open);q('vc').open=true;ok('nezkalibrovaná deska nenabízí zrušení',vis(q('vb'))&&!vis(q('vx')));wide('měření 5 V');raw('měření 5 V');q('va').value='6';q('vb').click();ok('napětí mimo rozsah vysvětlí',q('vm').textContent==t('calE'));q('va').value='4.98';q('vb').click();ok('měření 5 V se zpřesní',await until(()=>q('vs').textContent==t('calS1',num(4.98,2))&&vis(q('vx'))&&!q('va').value),q('vs').textContent);q('vx').click();ok('zpřesnění jde zrušit',await until(()=>q('vs').textContent==t('calS0',num(5.14,2))&&!vis(q('vx'))),q('vs').textContent);q('vc').open=false;tab('set');
tab('set');
{const lit=()=>[...document.querySelectorAll('#lights [aria-current]')].map(e=>e.querySelector('span').textContent).join('|'),is=async(n,k,ms)=>ok('kontrolky: '+n,await until(()=>lit()==(k?t(k):'')&&document.querySelectorAll('#lights em').length==(k?1:0),ms),lit());
for(const i of[1,2,3,4,5])if(await mode('light'+i),1)await is('stav '+i,'lt'+i);
await mode('light4');document.querySelector('[data-a=find]').click();await is('Najít desku má přednost','ltf');const el=document.querySelector('#lights [aria-current]');next=0;await w(1500);ok('kontrolky: načtení stavu blikání nepřeruší',el.isConnected);
await mode('light6');await is('nahrává někdo jiný','ltu');ok('kontrolky: při nahrávání zmizí lišta hledání',!vis(q('finding')));await mode('light4');await is('hledání trvá','ltf');
document.querySelector('[data-a=found]').click();await is('po hledání zase běžný stav','lt4');
D.find=1;D.at=Date.now();next=Date.now()+9e3;view();ok('kontrolky: hledání vidět hned',lit()==t('ltf'));await w(1700);ok('kontrolky: po vypršení hledání hned běžný stav',lit()==t('lt4'),lit());
await mode('ok');await fetch('/pause?min=1');next=0;await is('pozastavený Miniserver','lt0');D.pause=1;D.at=Date.now();next=Date.now()+9e3;await w(1700);ok('kontrolky: po vypršení pauzy se stav netvrdí',lit()=='',lit());await fetch('/pause?min=0');next=0;await is('po pauze','lt1');
updating=true;view();ok('kontrolky: nahrávání z tohoto prohlížeče',lit()==t('ltu'),lit());ok('nahrávání: ovládání zamčené a hodnoty označené jako staré',old&&q('acy').disabled&&q('ar').disabled&&q('ec').disabled&&!vis(q('wait'))&&q('lt').textContent==t('stUpd'),q('lt').textContent);updating=false;view();await until(()=>!q('ar').disabled);ok('kontrolky: po nahrávání',lit()==t('lt1'),lit());
q('lang').value=LANGQ=='cs'?'en':'cs';q('lang').onchange();ok('kontrolky: změna jazyka',lit()==t('lt1')&&document.querySelectorAll('#lights .lt').length==12,lit());q('lang').value=LANGQ;q('lang').onchange()}
await mode('off');ok('výpadek: karta a zamčené ovládání',await until(()=>vis(q('wait'))&&q('de').disabled,2e4));ok('kontrolky: bez spojení se nic netvrdí',await until(()=>!document.querySelector('#lights [aria-current]')));await mode('ok');ok('po výpadku se odemkne',await until(()=>!q('de').disabled,4e4));
tab('home');await mode('ok');await until(()=>!q('ax').disabled);
{const H=i=>[document.querySelector('[data-o="'+i+'"] .fill'),document.querySelector('#v'+i+' .fill')].map(e=>[+e.getAttribute('height'),+e.getAttribute('y')+ +e.getAttribute('height')-e.dataset.y]),s=D.ao.slice();D.ao[1]=255;D.ao[2]=0;D.ao[3]=51;aos();board();
ok('sloupec napětí: plný, prázdný a 2 V, v dlaždici i kresbě stejně',JSON.stringify([H(1),H(2),H(3)])=='[[[32,0],[26,0]],[[0,0],[0,0]],[[6.4,0],[5.2,0]]]',JSON.stringify([H(1),H(2),H(3)]));ok('sloupec napětí: dlaždice má číslo i napětí',document.querySelector('[data-o="1"]').textContent.startsWith('AO 2'+volt(255)),document.querySelector('[data-o="1"]').textContent);ok('sloupec napětí: číslo je výrazné, ne zašedlé',!old&&getComputedStyle(document.querySelector('[data-o="1"] b')).color==getComputedStyle(document.querySelector('[data-o="1"]')).color);if(innerWidth>1000){const[b,n,m]=['.tube','.le','.nm'].map(k=>document.querySelector('#v1 '+k).getBBox());ok('sloupec v kresbě se nedotýká čísel',b.y-78>=5&&m.y+m.height*.2-(b.y+b.height)>=0,[b.y,b.height,n.y,m.y,m.height])}D.ao=s;aos();board();wide('sloupce napětí')}
{const sent=[],F=window.fetch;window.fetch=(u,...a)=>{if(/ao=|\/test/.test(u))sent.push(String(u));return F(u,...a)};
const A=q('ar'),sl=async(v,how='finger')=>{if(how=='finger')A.dispatchEvent(new Event('pointerdown'));A.value=v;A.dispatchEvent(new Event('input',{bubbles:true}));await w(60);const during=sent.length;if(how=='scroll')A.dispatchEvent(new Event('pointercancel'));A.dispatchEvent(new Event('change',{bubbles:true}));await w(250);return during},
key=(e,k)=>e.dispatchEvent(new KeyboardEvent('keydown',{key:k,bubbles:true})),n=()=>sent.length,out=i=>document.querySelector('[data-o="'+i+'"]').click();
out(2);await sl(100);ok('neptat se: bez volby posuvník jen připraví',n()==0&&vis(q('ac'))&&vis(q('acq'))&&vis(q('acw')));wide('dotaz s volbami');raw('dotaz s volbami');
q('acq').click();await w(300);ok('neptat se: volba nastaví i tuto hodnotu',n()==1&&/ao=3&val=100/.test(sent[0])&&vis(q('fr'))&&!vis(q('ac'))&&!vis(q('frn')),sent);
const d=await sl(150);ok('neptat se: při tažení nic, po puštění jednou',d==1&&n()==2&&/val=150/.test(sent[1]),sent);
A.dispatchEvent(new Event('pointerdown'));await sl(200,'scroll');ok('neptat se: rolování prstem nic nepošle',n()==2&&want==null,sent);
key(A,'End');await sl(255,'key');ok('neptat se: klávesy jen připraví',n()==2&&vis(q('ac'))&&!vis(q('acq')),sent);key(A,'Enter');await w(200);ok('neptat se: Enter odešle',n()==3&&/val=255/.test(sent[2]),sent);
put('ax','1');await w(80);put('ax','10');await w(80);ok('neptat se: rozepsané číslo se neposílá',n()==3);put('ax','11');ok('neptat se: 11 V nejde poslat',!vis(q('ac')));put('ax','5');ok('neptat se: číslo má tlačítko Nastavit',q('acy').textContent==t('frS'));q('acy').click();await w(200);ok('neptat se: tlačítko odešle číslo',n()==4&&/val=128/.test(sent[3]),sent);wide('bez ptaní');raw('bez ptaní');
ok('neptat se: platí pro klíč výstupu a dotaz ho jmenuje',free=='a2'&&q('frt').textContent.startsWith('AO 3'),free);free='s2';till=Date.now()+6e5;aos();await sl(140);ok('neptat se: povolení pro jiný druh výstupu na AO neplatí',n()==4&&vis(q('ac'))&&vis(q('acq'))&&!vis(q('fr')),sent);q('acn').click();free='a2';aos();out(3);ok('neptat se: jiný výstup se zase ptá',!free&&!vis(q('fr')));await sl(50);ok('neptat se: jiný výstup nic neposlal',n()==4&&vis(q('ac')),sent);
q('acq').click();await w(200);tab('set');ok('neptat se: jiná stránka volbu u výstupu ukončí',!free);tab('home');
await sl(60);q('acw').click();ok('bez ptaní u všech: nejdřív varuje',q('dlg').open&&q('dp').textContent==t('frP')&&n()==5,sent);wide('varování');q('dn').click();ok('bez ptaní u všech: zrušení nic nezapne',!free&&n()==5);
q('acw').click();q('dy').click();await w(200);ok('bez ptaní u všech: zapnuto a hodnota nastavená',free=='*'&&n()==6&&vis(q('frn')),sent);wide('bez ptaní u všech');raw('bez ptaní u všech');
out(5);await sl(70);ok('bez ptaní u všech: platí i pro jiný výstup',n()==7&&/ao=6&val=70/.test(sent[6]),sent);
tab('dbg');ok('bez ptaní u všech: pruh je i na jiné stránce',vis(q('frn')));
for(const[c,v]of[['ao3 255',255],['ao3  255',255],['ao3',0],['ao12 999',255],['AO3 7',7]]){q('tcv').value=c;document.querySelector('[data-a=tc]').click();ok('zkušební příkaz „'+c+'“ se vždy ptá',q('dlg').open&&q('dp').textContent.includes('('+v+')')&&n()==7,q('dp').textContent);q('dn').click()}
tab('home');q('swf').value='0';q('swt').value='10';q('swb').click();ok('bez ptaní u všech: zkouška rozsahu se ptá',q('dlg').open);q('dn').click();
document.querySelector('#frn [data-a=ask]').click();ok('bez ptaní u všech: jde ukončit',!free&&!vis(q('frn'))&&!vis(q('fr')));
await sl(80);q('acw').click();q('dy').click();await w(200);till=Date.now()-1;view();ok('bez ptaní: čas vyprší',!free);
await sl(90);q('acq').click();await w(200);const k=n();await sl(95);ok('bez ptaní: čas se změnou prodlouží',n()==k+1&&till-Date.now()>598000);
Object.defineProperty(document,'hidden',{configurable:true,get:()=>true});document.dispatchEvent(new Event('visibilitychange'));ok('bez ptaní: skrytá stránka volbu ukončí',!free);delete document.hidden;
await sl(97);q('acw').click();q('dy').click();await w(200);ok('bez ptaní: znovu zapnuto',free=='*');await mode('off');ok('bez ptaní: výpadek volbu ukončí',await until(()=>old&&!free,2e4));await mode('ok');await until(()=>!q('de').disabled,4e4);ok('bez ptaní: po výpadku se sama nevrátí',!free&&want==null);window.fetch=F}
tab('home');await until(()=>!q('ax').disabled);
{const F=window.fetch;let bad=true,hold=false;window.fetch=(u,...a)=>/ao=/.test(u)&&bad?Promise.reject(new Error('x')):hold&&/live|status/.test(u)?Promise.reject(new Error('x')):F(u,...a);
document.querySelector('[data-o="4"]').click();const was=D.ao[4],v=was==200?100:200,mine=()=>q('ar').dispatchEvent(new Event('input',{bubbles:true}));hold=true;q('ar').value=v;mine();q('acy').click();await w(300);ok('nepotvrzené napětí se nevydává za skutečné',D.ao[4]===was&&q('av').textContent.includes('('+was+')'),[was,D.ao[4],q('av').textContent]);
bad=hold=false;next=0;await until(()=>!q('ar').disabled,2e4);q('ar').value=v;mine();q('acy').click();await w(300);ok('potvrzené napětí zůstane',D.ao[4]===v,D.ao[4]);
q('ar').value=50;mine();await F('/command?ao=5&val=77',{headers:{'X-Railduino':'1'}});next=0;ok('novější příkaz zruší připravené napětí a web to řekne',await until(()=>want==null&&q('acx').textContent==t('aoNew',aoN(),volt(77))),[want,q('acx').textContent]);wide('zrušené napětí');
q('ar').value=60;mine();ok('nová příprava hlášku smaže',want==60&&!q('acx').textContent);next=0;await w(900);ok('beze změny připravené napětí zůstane',want==60);q('acn').click();
ok('stáří se neláme a otázka se ohlásí čtečce',t('agoS',51).includes('51\u00a0s')&&q('acs').getAttribute('role')=='status');
ok('posuvník bez okraje, zaškrtávátko se nesmrští',getComputedStyle(q('ar')).marginLeft=='0px'&&getComputedStyle(q('mb')).flexShrink=='0');window.fetch=F}
// Nálezy UX z 2. 1. 2027: stejná věc se má chovat všude stejně
{const F=window.fetch;let out=[];window.fetch=(u,...a)=>{if(!/live|status|log|health/.test(u))out.push(u);return F(u,...a)};const key=(i,k='Enter')=>{const e=new KeyboardEvent('keydown',{key:k,bubbles:true,cancelable:true});q(i).dispatchEvent(e);return e.defaultPrevented},E=(v,a,b,u='')=>v==t('numE',num(a,a%1?1:0),num(b,b%1?1:0)+u);
if(q('dlg').open)q('dlg').close();tab('home');const was=D.led[sel][3];for(const v of['','999','-5']){put('ejn',v,'change');ok('jas „'+v+'“ se neodešle a web řekne proč',!out.length&&q('ejn').value==was&&E(q('le').textContent,0,255),out+' '+q('le').textContent)}
put('ejn','66','change');await w(300);ok('platný jas hlášku smaže',out.length==1&&!q('le').textContent,out);out=[];
q('ej').focus();q('ej').value=70;q('ej').dispatchEvent(new Event('input',{bubbles:true}));q('ej').dispatchEvent(new Event('change',{bubbles:true}));ok('posuvník jasu si nechá fokus',document.activeElement==q('ej'));await until(()=>D.led[sel][3]==70);await fetch('/command?led='+(sel+1)+'&dim=90',{headers:{'X-Railduino':'1'}});next=0;ok('a přesto ukáže novější hodnotu',await until(()=>q('ej').value=='90'),q('ej').value);out=[];
q('ax').focus();q('ax').value='99';q('ax').dispatchEvent(new Event('input',{bubbles:true}));q('ax').blur();ok('napětí mimo rozsah: web řekne proč',E(q('acx').textContent,0,255/25.5,' V')||q('acx').textContent==t('numE',0,volt(255)),q('acx').textContent);
put('swf','0');put('swt','10');put('sws','600');put('swm','1');q('swb').click();ok('zkouška rozsahu, která se nestihne, neprojde',!q('dlg').open&&q('swe').textContent==t('swE2'));put('sws','20');put('swm','5');
{const P=(e,x)=>e.dispatchEvent(new PointerEvent(x,{bubbles:true})),r=q('ej');r.blur();P(r,'pointerdown');r.value=33;next=0;await w(900);ok('jas držený prstem obnovení nevrátí',r.value=='33',r.value);P(r,'pointerup');await w(50);next=0;ok('puštěný se zase obnovuje',await until(()=>r.value==D.led[sel][3]),r.value)}
{const e=q('swb'),y=()=>Math.round(e.getBoundingClientRect().top);e.scrollIntoView({block:'center'});await w(50);let a=y();free='*';till=Date.now()+6e5;aos();const up=q('frn').offsetHeight;free='';aos();ok('pruh nahoře neposune ovládání pod prstem',up>0&&Math.abs(y()-a)<3,a+' '+y());
a=y();kind0='';const O=kind;tries=3;why='none';view();const card=vis(q('wait')),b=y();tries=0;why='';view();ok('karta výpadku ani její zmizení stránku neposune',card&&Math.abs(b-a)<3&&Math.abs(y()-a)<3,[a,b,y()])}
document.querySelector('[data-o="2"]').click();const V=D.ao[2]==128?100:128;q('ar').value=V;q('ar').dispatchEvent(new Event('input',{bubbles:true}));q('ar').dispatchEvent(new Event('change',{bubbles:true}));await w(50);{const b=q('ac').getBoundingClientRect();ok('dotaz na napětí je celý na obrazovce a popisek říká, co je připravené',b.top>60&&b.bottom<=innerHeight&&q('av').textContent.includes('→ '+volt(V)),b.top+' '+b.bottom+' '+q('av').textContent)}q('acn').click();
q('p3').value='';A.factory();ok('prázdné heslo: vyplň ho, ne „nesouhlasí“',q('fcm').textContent==t('pwNo')&&!q('dlg').open);
tab('dbg');{const n=rows.length;q('fk').value='6';log();const k=rows.filter(shown).length;A.clear();ok('Vymazat zobrazené nechá ostatní zprávy',k>0&&rows.length==n-k,n+' '+k+' '+rows.length);ok('prázdný filtr to řekne',q('lc').textContent.includes(t('fNone')));q('fk').value='';log()}
D.pause=90;D.at=Date.now();view();ok('pauza: zbývající čas a ukončení jsou i na její kartě',vis(q('pzt'))&&q('pzt').textContent==q('pt').textContent&&vis(q('pzr'))&&!vis(q('pzs')));D.pause=0;view();
D.find=20;D.at=Date.now();view();ok('Najít desku: odpočet a konec jsou v hlavičce',q('find').textContent.startsWith(t('found'))&&q('find').dataset.a=='found'&&/20|19/.test(q('find').textContent));D.find=0;view();ok('a pak zase Najít desku',q('find').textContent==t('find')&&q('find').dataset.a=='find');
tab('dbg');q('tcv').value='ao3 200';ok('Enter u zkušebního příkazu okno hned nezavře',key('tcv')&&q('dlg').open);q('dn').click();
q('tcv').value='led1 dim 9';key('tcv');ok('zkušební příkaz řekne, kde je výsledek',await until(()=>q('tcm').textContent==t('tcS')));tried='led1 dim 9';
tab('set');const ca=D.cycle;put('cy','200','change');ok('interval mimo rozsah se neodešle',E(q('dm').textContent,5,60,' s')&&q('cy').value==ca/1000,q('dm').textContent);
q('mi').focus();put('mi','10.0.0.5');q('mi').blur();D.stale=true;next=0;await w(1500);ok('rozepsaná IP adresa nezmizí',q('mi').value=='10.0.0.5',q('mi').value);ok('Enter u IP adresy uloží',key('mi')&&q('dlg').open&&q('dh').textContent.startsWith(t('askIp')));q('dn').click();ipNew=false;D.stale=true;next=0;
const ms=D.modbusOn;D.modbusOn=1-D.modbus;values(true);q('dm').textContent=t('saved');ok('Modbus po restartu: zpráva vydrží i po jiném uložení',vis(q('mbm')));D.modbusOn=ms;
for(const b of['reboot','pause','factory']){if(b=='factory')q('p3').value='x';A[b]();ok('nevratný krok má červené potvrzení: '+b,q('dy').className=='p x');q('dn').click()}q('p3').value='';tab('home');q('swb').click();ok('běžné potvrzení zůstává zelené',q('dy').className=='p');q('dn').click();
q('noDesc').querySelector('button').click();ok('Doplnit popis skočí do pole',page=='set'&&document.activeElement==q('de'));tab('home');
q('rs').dispatchEvent(new MouseEvent('click',{bubbles:true}));ok('RS485 v kresbě vede na přepínače',page=='set'&&q('dipS').getBoundingClientRect().top<innerHeight/2);tab('home');
document.querySelector('[data-o="6"]').click();ok('vybraný AO je označený i v kresbě',q('v6').classList.contains('sel')&&q('v6').getAttribute('aria-pressed')=='true'&&!q('v5').classList.contains('sel'));
ok('záznam vysvětlí stav desky i dýchání',mean([5,0,'',0,'rail15 st 0 0 5000 1 0',1]).includes(t('mSt'))&&mean([0,0,'',0,'rail15 led2 blk 1500',1]).includes(t('mBlk',num(3,1),1500)));window.fetch=F}
tab('dbg');await mode('damaged');healthAt=0;ok('poškozený firmware: souhrn zdraví neříká „v pořádku“',await until(()=>H&&H.flash[0]==2&&q('hs').textContent==t('hBad')),q('hs').textContent);await mode('ok');
tab('set');await mode('off');await until(()=>old,2e4);{const was=[D.dip,D.dipNow];D.dip=17;D.dipNow=25;dips();const k=[...q('dip').children].map(e=>[e.classList.contains('on'),e.innerText.replace(/\s+/g,' ')]);ok('přepínač 4 je adresa +1, přepínač 1 je +8, jako na desce',k[3][0]&&!k[0][0]&&k[3][1].includes(t('dipA',1))&&k[0][1].includes(t('dipA',8))&&k[0][1].includes(t('dipNw','ON'))&&q('dipc').textContent==t('dipCh',1,'OFF','ON'),JSON.stringify(k)+q('dipc').textContent);[D.dip,D.dipNow]=was;dips()}
{const L=i=>getComputedStyle(q(i).closest('section').querySelector('h2'),'::after').content;ok('výpadek: čtené údaje mají čas, ovládání „zamčeno“, legenda nic',L('dip').includes(t('asOf',tm(last)))&&L('inf').includes(t('asOf',tm(last)))&&L('de').includes(t('locked'))&&L('lights')=='none',[L('dip'),L('de'),L('lights')])}await mode('ok');await until(()=>!old,2e4);
await mode('nopw');await until(()=>!D.passwordSet);for(const a of['scan','reboot'])ok('bez hesla: tlačítko k heslu je i u '+a,!document.querySelector('section [data-a='+a+']').closest('section').querySelector('.lk').hidden);await mode('ok');await until(()=>D.passwordSet);
for(const e of document.querySelectorAll('select'))if(parseFloat(getComputedStyle(e).paddingRight)<26)ok('šipka výběru neleží přes text: '+e.id,false,getComputedStyle(e).paddingRight);
// Text se musí vejít do tlačítek a dlaždic na každé šířce, ne jen na telefonu a velkém okně
if(innerWidth>1000){const f=document.createElement('iframe');f.style.cssText='position:fixed;left:-3000px;top:0;height:900px';f.src='/?sirka';document.body.append(f);await new Promise(s=>f.onload=s);await w(1500);const d=f.contentDocument,o=[];d.head.insertAdjacentHTML('beforeend','<style>*{font-family:Arial,"Liberation Sans",sans-serif!important}</style>');await w(200);
for(const x of[320,360,375,414,480,560,640,641,700,768,820,900,999,1001,1100,1280]){f.style.width=x+'px';await w(150);for(const p of['home','dbg','upd','set']){d.querySelector('nav [data-p='+p+']').click();
for(const e of d.querySelectorAll('nav button,.tl button,.r button,#find,#live'))if(e.offsetParent&&e.scrollWidth>e.clientWidth+1)o.push(x+' '+p+' '+e.textContent.trim().slice(0,14)+' +'+(e.scrollWidth-e.clientWidth));if(d.documentElement.scrollWidth>x)o.push(x+' '+p+' stránka '+d.documentElement.scrollWidth)}
if(d.querySelector('#lang').getBoundingClientRect().top>d.querySelector('#live').getBoundingClientRect().bottom+30)o.push(x+' jazyk na vlastním řádku')}
f.remove();ok('na žádné šířce nic nepřetéká',d.querySelectorAll('#aos button').length==12&&!o.length,o.length+': '+o.slice(0,8))}
tab('home');await mode('login');ok('nepřijaté heslo: karta s tlačítkem',await until(()=>vis(q('wait'))&&q('wh').textContent==t('authH')&&q('again').textContent==t('authB')&&q('de').disabled));
{const n=()=>fetch('/asked').then(r=>r.text());const a=await n();await w(7000);const b=await n();ok('stránka se do přihlášení přestane ptát',a==b,a+' > '+b)}wide('přihlášení');raw('přihlášení');
}catch(e){ok('test doběhl',false,e.stack)}
ok('bez chyb v JavaScriptu',!errs.length,errs);await fetch('/result',{method:'POST',body:JSON.stringify(R)})})})()</script>'''


def browser(url, w, h, d):   # web_safari.py ho nahradí jádrem Safari
    return subprocess.Popen([CHROME, '--headless', '--disable-gpu', '--no-first-run', '--hide-scrollbars', f'--user-data-dir={d}', f'--window-size={w},{h}', '--remote-debugging-port=0', url], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def one(lang, w, h):
    sys.argv = ['preview', '0']; g = runpy.run_path(os.path.join(WEB, 'preview.py'), run_name='x'); done = threading.Event(); res = []
    class S(g['H']):
        def do_GET(self):
            if self.path == '/?sirka': self.path = '/'; return super().do_GET() # stejná stránka bez zkoušek
            if self.path != '/': return super().do_GET()
            page = runpy.run_path(os.path.join(WEB, 'build.py'), run_name='x')['page']([])[0].replace('<script>{', '<script>').replace('}</script>', '</script>')
            self.out(200, page.replace('</head>', TEST.replace('LANGQ', repr(lang)) + '</head>', 1), 'text/html; charset=utf-8')
        def do_POST(self):
            b = self.rfile.read(int(self.headers.get('Content-Length', 0)))
            self.out(200, 'OK')
            if self.path == '/result': res.extend(json.loads(b)); done.set()
    s = http.server.ThreadingHTTPServer(('127.0.0.1', 0), S); threading.Thread(target=s.serve_forever, daemon=True).start()
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as d:
        p = browser(f'http://127.0.0.1:{s.server_port}/', w, h, d)
        done.wait(260); p.terminate(); p.wait(); s.shutdown()
    return res or [['prohlížeč odpověděl', False, CHROME]]


if __name__ == '__main__':
    if len(sys.argv) > 2: print(json.dumps(one(sys.argv[1], int(sys.argv[2]), 1000))); sys.exit()
    runs = [(l, w) for l in ('cs', 'en') for w in (375, 1280)]
    ps = [subprocess.Popen([sys.executable, __file__, l, str(w)], stdout=subprocess.PIPE, text=True) for l, w in runs]; bad = 0
    for (l, w), p in zip(runs, ps):
        r = json.loads(p.communicate()[0]); e = [x for x in r if not x[1]]; bad += len(e)
        print(f'{"CHYBA" if e else "OK   "} {l}, šířka {w}: {len(r) - len(e)} z {len(r)} kontrol'); [print('      ', n, x[:400]) for n, _, x in e]
    sys.exit(bool(bad))
