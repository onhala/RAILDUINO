// Copyright (C) 2026-2027  Ondřej Hala
// SPDX-License-Identifier: GPL-3.0-or-later
// Page of the LED module. Texts are in lang/*.json, build.py puts everything into one compressed file.
// LANGS = {cs:{key:text},en:{...}} is added by build.py
const $=i=>document.getElementById(i),R=document.documentElement,Q=s=>document.querySelectorAll(s);
let l='en';
try{l=localStorage.lang||''}catch(e){l=''}
if(!LANGS[l])l=(navigator.languages||[navigator.language]).map(x=>x.slice(0,2)).map(x=>x=='sk'&&!LANGS.sk?'cs':x).find(x=>LANGS[x])||'en';
// Text by its key, {0} {1} are replaced by the arguments, {addr} by the address of the module
const has=k=>LANGS[l][k]??LANGS.en[k];
// A number stays on one line with its unit, so the texts can be written with a common space
const nb=s=>s.replace(/(\d) (?=(?:s|ms|min|h|d|V|B|lx|%|°C)(?![\wá-ž]))/g,'$1\u00a0');
const t=(k,...a)=>nb((has(k)??k).replace(/\{(\w+)\}/g,(m,n)=>n=='addr'?D.addr??'':a[n]??m));
const loc=()=>t('_locale'),num=(v,d=0)=>v.toLocaleString(loc(),{minimumFractionDigits:d,maximumFractionDigits:d});
const tm=(d,ms)=>new Date(d).toLocaleTimeString(loc())+(ms?'.'+String(d%1000).padStart(3,'0'):'');
const ago=s=>s<60?t('agoS',Math.round(s)):s<5400?t('agoM',Math.round(s/60)):t('agoH',Math.round(s/3600));
const E=(p,g,x,c)=>{const e=document.createElement(g);if(x!=null)e.textContent=x;if(c)e.className=c;p.appendChild(e);return e};
const wait=ms=>new Promise(r=>setTimeout(r,ms));

// D = last known state of the module
let D={led:[],ao:[],sensors:[]},H=null,page='home',sel=0,built=false;
let last=0,bad=0,why='',next=0,tries=0,touched=Date.now(),rebootAt=0,updating=false,dead=false,said='';
let rows=[],since=0,lost=0,run=true,fw=null,testTill=0;

// ---------------------------------------------------------------- requests, always one at a time
let line=Promise.resolve();
function send(path,opt={},limit=5000){
  const job=line.then(async()=>{
    const stop=new AbortController(),timer=setTimeout(()=>stop.abort(),limit);
    try{
      const r=await fetch(path,{...opt,headers:{'X-Railduino':'1',...opt.headers},signal:stop.signal,cache:'no-store'}),text=await r.text();
      return{ok:r.ok,status:r.status,code:r.headers.get('X-Code')||'',text};
    }catch(e){return{ok:false,status:0,code:'fail',text:''}}
    finally{clearTimeout(timer)}
  });
  line=job;
  return job;
}
const says=r=>has('c_'+r.code)?t(`c_${r.code}`):r.code=='fail'||!r.text?t('c_fail'):r.text;
// Request of the user: shows the reason of a failure and reads the new state
async function act(path,where,opt){
  touched=Date.now();
  const r=await send(path,opt);
  if(where){$(where).textContent=r.ok?t('saved'):says(r);$(where).className=r.ok?'ok':'er'}
  else if(!r.ok)tell(says(r));
  next=0;
  return r.ok;
}
const cmd=(q,where)=>act('/command?'+q,where);

function fail(r){
  if(dead)return;
  const w=r.status==503?'busy':r.status==401?'login':r.status==429?'lim':navigator.onLine===false?'pc':r.status?'http':'none';
  if(w!=why)tries=0;
  if(!bad)bad=Date.now();
  tries++;
  why=w;
  // Every other question would count as a wrong password. The button loads the page again and the browser then asks for the password
  if(w=='login')dead=true;
}
function good(d){
  const back=bad>0;
  Object.assign(D,{lowV:0,passLost:0,fwBad:0},d); // the module sends these only while they are true
  connected();
  D.at=Date.now();
  last=Date.now();bad=tries=0;why='';rebootAt=0;
  if(back)since&&page=='dbg'&&pollLog();
}
async function poll(){
  // Settings are read once and after a change, only values are read regularly
  const full=!built||D.stale,up=D.up||0,r=await send(full?'/status':'/live',{},full?5000:3000);
  if(r.ok){
    try{good(JSON.parse(r.text))}catch(e){fail({status:0});return}
    if(full)D.stale=false;
    else if(D.up<up)D.stale=true;
    if(!built){built=true;lang();if(!D.led.some((x,i)=>i==sel))sel=0}
    values(full);
  }else fail(r);
}
let polling=false,asked=0,logAt=0,healthAt=0;
async function tick(){
  const now=Date.now();
  if(!polling&&!updating&&!dead&&!document.hidden&&now>=next){
    polling=true;asked=now;
    await poll();
    polling=false;asked=0;
    next=Date.now()+(tries?Math.min(3e4,2e3*2**Math.min(tries-1,4)):D.stale?0:rebootAt||(D.sweep||[])[0]?2e3:Date.now()-touched>12e4?15e3:5e3);
  }
  // The log is read in a hidden tab as well: the technician works in Loxone Config and the module remembers only 30-45 messages
  if(page=='dbg'&&run&&(!bad||why=='busy')&&!dead&&!updating&&now>=logAt){logAt=now+1000;pollLog()}
  if(page=='dbg'&&!bad&&!dead&&!updating&&!document.hidden&&now>=healthAt){healthAt=now+5000;pollHealth()}
  if(!document.hidden)view();
}

// ---------------------------------------------------------------- overview
const hex=x=>'#'+x.slice(0,3).map(v=>(v&255).toString(16).padStart(2,'0')).join('');
const udp=x=>[x[2],x[1],x[0]].map(v=>String(v).padStart(3,'0')).join('');
const N=(()=>{try{return JSON.parse(sessionStorage.notes||'{}')}catch(e){return{}}})();
const note=(k,v)=>{N[k]=v.trim();try{sessionStorage.notes=JSON.stringify(N)}catch(e){}};
// A field is not overwritten while the user works with it. A slider, a list and a colour keep the focus after a change (done), the next touch ends that
let held=null; // the slider under a finger, on a phone it has no focus
const set=(i,v)=>{const e=$(i);if(held!==e&&(document.activeElement!==e||e.dataset.done)&&e.value!==String(v))e.value=v};
document.addEventListener('pointerdown',e=>{held=e.target.type=='range'?e.target:null},true);
['pointerup','pointercancel'].forEach(x=>document.addEventListener(x,()=>setTimeout(()=>{held=null}),true));
const done=e=>{e.dataset.done=1};
['input','pointerdown'].forEach(x=>document.addEventListener(x,e=>{if(e.target.dataset)delete e.target.dataset.done},true));
// A number out of the range is never sent or changed silently. The field returns to the last value and the reason is written under it
const numE=(e,where,a,b,old,unit='')=>{const ok=e.value!==''&&+e.value>=a&&+e.value<=b;$(where).textContent=ok?'':t('numE',num(a,a%1?1:0),num(b,b%1?1:0)+unit);$(where).className='er';if(!ok)e.value=old;return ok};
function leds(){
  const g=$('leds');
  if(!g.children.length)D.led.forEach((x,i)=>{const b=E(g,'button');b.dataset.i=i;['i','span','small','small'].forEach(k=>E(b,k))});
  D.led.forEach((x,i)=>{
    const b=g.children[i],[dot,name,state,nt]=b.children,on=x[3]&&(x[0]||x[1]||x[2]),white=D.testLed==i+1;
    b.setAttribute('aria-pressed',i==sel);
    dot.className=on&&x[4]&&!white&&!old?'br':'';
    dot.style.background=white?'#fff':on?`color-mix(in srgb,${hex(x)} ${30+x[3]/3.65}%,transparent)`:'none';
    dot.style.setProperty('--t',x[4]*2+'ms');
    name.textContent='LED '+(i+1);
    state.textContent=t((old?'ledWas':'ledState')+(on?x[4]?2:1:0));
    nt.textContent=nt.title=N['l'+i]||'';
  });
  board();
  // The module computes all LEDs from one clock, so the picture has to start them together as well
  document.getAnimations().forEach(a=>{if(a.effect.target.style.getPropertyValue('--t'))a.startTime=0});
}
// The module takes a half of the breath in ms (command blk), a person chooses the whole breath in seconds
const BR=[0,3000,1500,500];let own=-1;
function breath(v){
  const s=$('ebs'),k=own!=sel&&BR.indexOf(v)>=0?v:'x';
  if(!s.options.length)[...BR,'x'].forEach((b,i)=>E(s,'option').value=b);
  [...s.options].forEach((o,i)=>{o.textContent=i==4?t('brX'):t('br'+i,num(BR[i]/500,0))});
  set('ebs',k);$('ebl').hidden=k!='x';
  set('eb',Math.round(v/50)/10);
}
// LEDs which breathe with a different time than the chosen one, so they drift apart
const others=()=>{const v=(D.led[sel]||[])[4];return v?D.led.map((x,i)=>i).filter(i=>D.led[i][4]&&D.led[i][4]!=v&&D.led[i][3]):[]};
function editor(){
  const x=D.led[sel],p='rail'+D.addr+' led'+(sel+1);
  if(!x)return;
  $('ledh').textContent='LED '+(sel+1);$('ejn').setAttribute('aria-label',t('dimL'));
  set('en',N['l'+sel]||'');set('ec',hex(x));set('ej',x[3]);set('ejn',x[3]);breath(x[4]);
  $('ejv').textContent=Math.round(x[3]/2.55)+' % ('+x[3]+')';
  $('dark').hidden=x[3]>0;
  const o=others(),d=o.map(i=>'LED '+(i+1)+': '+num(D.led[i][4]/500,1)+'\u00a0s').join(', ');
  $('bs').hidden=!o.length;
  $('bst').textContent=t('bsT',num(x[4]/500,1),d);$('bsb').textContent=t('bsB',num(x[4]/500,1));
  $('tested').hidden=Date.now()>testTill;
  $('eu').textContent=[p+' rgb '+udp(x),p+' dim '+x[3],p+' blk '+x[4]].join('  |  ');
}
// A wrong voltage may damage the connected device, so a value is only prepared and sent after a confirmation.
// A person may turn the question off for the selected output (free = its key, 'a0' is AO 1) or for all of them (free='*'). It is kept only in this page and ends by itself
// After a tap on an output: shows its controls. h = their heading, near = moves the page only as much as needed
const reveal=(h,near)=>{const a=h.getBoundingClientRect(),g=h.nextElementSibling;if(a.top<100||g.getBoundingClientRect().bottom>innerHeight)(near?g:h).scrollIntoView({behavior:'smooth',block:near?'nearest':'start'})};
let ao=0,want=null,from=0,sure={},free='',till=0,hand=false; // hand = the slider is held by a finger or a mouse, its keys only prepare the value
const FREE=6e5,aoN=()=>'AO '+(ao+1)+(N['a'+ao]?' · '+N['a'+ao]:'');
const isFree=(k='a'+ao)=>free=='*'||free==k; // the key says which output, so another kind of outputs can share this
const askAgain=()=>{if(free){free='';want=null;$('say').textContent=t('frE');aos()}};
const put=()=>{
  const v=want;
  if(v==null)return;
  // The new value is shown at once. When the module does not confirm it, the last confirmed one returns
  const i=ao;
  if(!(i in sure))sure[i]=D.ao[i];
  want=null;D.ao[i]=v;$('acx').textContent='';
  if(isFree())till=Date.now()+FREE;
  aos();cmd('ao='+(i+1)+'&val='+v).then(ok=>{
    if(ok&&i in sure)sure[i]=v;
    if(D.ao[i]!==v)return;
    if(!ok&&i in sure)D.ao[i]=sure[i];
    delete sure[i];aos();board();
  });
};
// Somebody else changed the voltage since the value was prepared, so a confirmation would overwrite a newer command
const newer=()=>{
  if(want==null||hand||D.ao[ao]==from)return;
  if((D.sweep||[])[0]==ao+1){from=D.ao[ao];return}
  want=null;$('acx').textContent=t('aoNew',aoN(),volt(D.ao[ao]));
};
const pick=i=>{if(free=='a'+ao&&i!=ao)askAgain();ao=i;want=null;$('swe').textContent=$('acx').textContent='';aos();board()};
const volt=v=>num(v/25.5,1)+'\u00a0V';
const aos=()=>steady(aosNow);
function aosNow(){
  const g=$('aos'),v=D.ao[ao],w=D.sweep||[0],left=w[0]?w[3]-(Date.now()-D.at)/1e3:0,run=left>0;
  if(v==null)return;
  if(!g.children.length)D.ao.forEach((x,i)=>{const b=E(g,'button');b.dataset.o=i;b.innerHTML='<svg viewBox="0 0 36 34" aria-hidden="true">'+tubeOf(18,17)+'</svg>';['span','b','small'].forEach(k=>E(b,k))});
  D.ao.forEach((x,i)=>{
    const b=g.children[i],[p,n,u,nt]=b.children;
    level(p.lastChild,x);
    b.setAttribute('aria-pressed',i==ao);
    n.textContent='AO '+(i+1);u.textContent=volt(x);nt.textContent=nt.title=run&&w[0]==i+1?t('swU'):N['a'+i]||'';
  });
  $('aoh').textContent=aoN();
  set('an',N['a'+ao]||'');
  $('av').textContent=(old?t('aoWas')+' ':'')+volt(v)+' ('+v+')'+(want==null?'':' → '+volt(want));
  $('ar').value=want??v;$('ax').setAttribute('aria-label',t('aoV'));$('ar').setAttribute('aria-label','AO '+(ao+1));
  if(document.activeElement!=$('ax'))$('ax').value=Math.round((want??v)/2.55)/10;
  // Without the question a released slider sends the voltage at once, a typed number waits for Enter or the button
  $('ac').hidden=want==null||isFree()&&hand;
  $('acq').hidden=$('acw').hidden=isFree();$('acy').textContent=t(isFree()?'frS':'aoYes');
  const q=want==null?'':t(isFree()?'frV':'aoAsk',aoN(),volt(want),want);
  if(q&&$('acs').textContent!=q)$('acs').textContent=q; // a screen reader says every change
  freeLeft();
  // The running test replaces the button which started it
  $('swr').hidden=!run;$('swi').hidden=run;
  if(run)$('swl').textContent=t('swX',w[0],num(D.ao[w[0]-1]/25.5,1),Math.floor(left/60),String(Math.floor(left%60)).padStart(2,0));
  const [a,b,s,m]=['swf','swt','sws','swm'].map(i=>+$(i).value);
  $('swb').textContent=t('swB',num(a),num(b));
  $('sww').textContent=t('swW',ao+1,num(a),num(b),s,m);
}
function freeLeft(){
  const m=Math.ceil((till-Date.now())/6e4);
  $('fr').hidden=!isFree();$('frn').hidden=free!='*';
  if(free){$('frt').textContent=free=='*'?t('frA',m):t('frO',aoN(),m);$('frh').textContent=t('frA',m)}
}
const prep=v=>{want=v==D.ao[ao]?null:v;from=D.ao[ao];$('acx').textContent='';aos()};
// What the voltages of DS2438 mean. The module cannot tell the type, a person chooses it. A new type is one line here
const hum=s=>num(Math.min(100,Math.max(0,Math.round(25*s.vad-12.5))))+' %',HF=()=>'25 × VAD − '+num(12.5,1);
const TYPES={
  '':()=>'',
  hl:s=>t('tyHum',hum(s),HF())+' · '+t('tyLux',num(Math.max(0,Math.round(s.vsens*4000))),'VSENS × 4000'),
  h:s=>t('tyHum',hum(s),HF()),
  a:()=>t('tyRaw')
};
const CHIPS={'3a':'DS2413','29':'DS2408','12':'DS2406','01':'DS1990','20':'DS2450','1d':'DS2423','05':'DS2405'};
// A fault of 1-Wire is shown above every page. The rule is the same as for the light and the status message (moduleFault), one bad reading is not a fault yet
function faulty(){
  const c=D.supply===0?[]:(D.bus||[]).map((x,i)=>x[0]==1?i+1:0).filter(Boolean),a=D.supply===0?[]:D.sensors.filter(s=>s.err>1&&!c.includes(s.bus));
  $('sbad').hidden=!(c.length+a.length);
  $('sbp').textContent=[...c.map(b=>t('sbC',b)),...a.slice(0,3).map(s=>t('sbS',s.bus,s.sn)),a.length>3?t('sbM',a.length-3):'',a.length?t('sbN'):''].filter(Boolean).join(' ');
}
const opened={}; // sensors of a long list opened or closed by a person
function sensors(){
  faulty();
  const g=$('sens'),f=document.activeElement,many=D.sensors.length>4,sf=f&&f.tagName=='SUMMARY'&&g.contains(f)?f.dataset.sn:'';
  if(f&&f.tagName=='SELECT'&&g.contains(f))return; // somebody is just choosing the type
  g.textContent='';
  const box=[0,1].map(b=>{
    const n=D.sensors.filter(s=>s.bus==b+1).length,[st,mv,...un]=(D.bus||[])[b]||[];
    E(g,'h3','1-Wire '+(b+1)+' · '+t('sensCount',n));
    if(st!=null&&D.supply!==0){
      const k=st==2&&!n?'bus3':st==0&&n&&mv<4500?'bus4':'bus'+st; // a real module: 5,0 V with the supply of sensors, 4,0 V without it
      E(g,'p',t(k)+(st==1||k=='bus3'?'':' '+t('busV',num(mv/1e3,1))),'dg '+(k=='bus0'?'ok':k=='bus3'?'':'er'));
      un.forEach(a=>E(g,'p',t('chip',a,CHIPS[a.slice(0,2)]||'?'),'dg'));
    }
    return E(g,'div',null,'sl'+(many?' many':''));
  });
  D.sensors.forEach(s=>{
    const known=s.ok&&s.age!=null,a=known?s.age+(Date.now()-D.at)/1000:0,old=s.err>0||(known&&a>D.cycle/400+D.sensors.length*5);
    const d=E(box[s.bus-1],many?'details':'div',null,'s'+(old?' old':'')),bad=s.bad||0,none=s.none||0,pc=x=>num(100*x/s.n,x*20<s.n?1:0)+' %';
    // A long list shows only the temperatures on a phone, a faulty sensor is open
    const h=many?E(d,'summary'):d,id=(s.vad!=null?'DS2438':s.sn.slice(0,2)=='10'?'DS18S20':'DS18B20')+' · '+s.sn;
    if(many){h.dataset.sn=s.sn;d.open=opened[s.sn]??(old||innerWidth>640);h.onclick=()=>{opened[s.sn]=!d.open}}
    E(h,many?'span':'small',id);
    if(old&&s.ok)E(d,'div',t('sensLast'));
    E(h,'strong',s.ok?num(s.temp,2)+' °C':t('sensNone'));
    if(sf==s.sn)h.focus({preventScroll:true});
    if(s.ok&&s.vad!=null){
      const k=N['t'+s.sn]||'',e=E(d,'select');
      e.setAttribute('aria-label',t('ty')+' '+s.sn);
      Object.keys(TYPES).forEach(x=>E(e,'option',t('ty_'+x)).value=x);
      e.value=k;e.onchange=()=>{note('t'+s.sn,e.value);e.blur();sensors()};
      if(k)E(d,'div',TYPES[k](s));
      E(d,'div',nb('VAD '+num(s.vad,2)+' V · VSENS '+num(s.vsens,3)+' V'),'m d');
    }
    if(s.ok)E(d,'div',known?t('measured',ago(a),tm(Date.now()-a*1000)):t('measuredLong'),'age');
    if(s.err)E(d,'div',t(none>bad?'dNone':'dBad',s.err>254?'255+':s.err),'er');
    else if(bad>2&&bad*50>s.n)E(d,'div',t('dNoise'),'er');
    if(s.hot>1||s.hot&&s.temp==85)E(d,'div',t('dHot',s.hot),'er');
    if(s.n)E(d,'div',t('dSum',num(s.n),bad?num(bad)+' ('+pc(bad)+')':0,none?num(none)+' ('+pc(none)+')':0),'d');
  });
  $('sd').textContent=!built?'':D.sensors.length?t('sensCyc',num(D.cycle/1000)):t('sensNo');
  const m=(D.more||[]).map((x,i)=>x?t('sensMore',i+1):'').join(' ').trim();
  $('smore').hidden=!m;$('smore').textContent=m;
}
// The first question on the building site: does the module hear the Miniserver?
function heard(){
  const n=D.cmdAge;
  if(n==null)return;
  const a=n+(Date.now()-D.at)/1e3,c=D.lastCommandIP,yes=n>=0;
  $('msl').textContent=yes?t('msY',ago(a),c=='0.0.0.0'?'RS485 / Modbus':c):t('msX');$('msl').className=yes?'ok':'er';
  $('msn').textContent=(yes?t('msYd'):t('msXd'))+(D.rejected?' '+t('msR',D.rejected,D.lastRejectedIP):'');
}
let ipNew=false; // the address is written in the field but not saved
const values=full=>steady(()=>valuesNow(full));
function valuesNow(full){
  sure={};newer();leds();editor();aos();sensors();heard();
  $('noPwr').hidden=D.supply!==0;$('lowV').hidden=!D.lowV;$('fwBad').hidden=!D.fwBad;$('nph').textContent=t(D.passLost?'nlH':'npH');$('npp').textContent=t(D.passLost?'nlP':'npP');
  if(full){
    set('de',D.desc);set('cy',D.cycle/1000);$('mb').checked=D.modbus==1;if(!ipNew)set('mi',D.masterIP=='0.0.0.0'?'':D.masterIP);
    title();about();oldNames();
  }
  dips();
  $('mbm').hidden=D.modbus==D.modbusOn;
  $('lf').textContent=D.lastCommandIP=='0.0.0.0'?t('none'):D.lastCommandIP;
  $('rj').textContent=D.rejected?t('rej',D.rejected,D.lastRejectedIP):'0';
}
const me=()=>D.addr==null?'Railduino LED':'rail'+D.addr+' · '+(D.desc||t('noDesc'));
function title(){
  $('dsc').textContent=me();
  $('top2').textContent='Railduino LED'+(D.ip?' · '+D.ip:'');
  $('uv').textContent=D.ver||'';
  $('noDesc').hidden=!built||!D.passwordSet||!!D.desc||page!='home';
}
function dl(e,a){e.textContent='';a.forEach(([k,v,warn])=>{const d=E(e,'div');E(d,'dt',k);E(d,'dd',v,warn?'er':'')})}
const dur=s=>t('upTime',Math.floor(s/86400),Math.floor(s%86400/3600),Math.floor(s%3600/60));
function about(){
  dl($('inf'),[[t('iAddr'),'rail'+D.addr],['IP',D.ip],[t('iGw'),D.gw],['MAC',D.mac],['Firmware',D.ver],[t('iBoot'),t(D.webUpdate?'bootYes':'bootNo')+' (0x'+(D.lock||0).toString(16).toUpperCase()+')']]);
}
// Switches are read by the module at start. The 8th one is not connected to the processor.
// The address is written from the left as on the module: switch 1 = 8, switch 4 = 1. Bit 0 of the state is switch 4, bits 4 to 6 are switches 5 to 7 (checked on the module)
const swBit=i=>i<4?3-i:i;
function dips(){
  const g=$('dip');
  g.textContent='';
  if(D.dip==null)return;
  for(let i=0;i<8;i++){
    const n=swBit(i),un=i>6||D.supply===0,on=!un&&D.dip>>n&1,d=E(g,'div',null,'dip'+(on?' on':''));
    E(d,'b',i+1);E(d,'i');E(d,'span',un?'?':on?'ON':'OFF');
    if(!un&&(D.dip^D.dipNow)>>n&1)E(d,'small',t('dipNw',D.dipNow>>n&1?'ON':'OFF'),'er'); // the drawing shows the state at start, this one waits for a restart
    E(d,'small',t(i<4?'dipA':i==4?'dipE':i==5?'dipR':i==6?'dipT':'dipX',1<<n));
  }
  $('dips').textContent=D.supply===0?t('dipDead'):t('dipSum',D.addr,t(D.dip&16?'dipE1':'dipE0'),t(D.dip&32?'dipR1':'dipR0'));
  $('dipu').hidden=D.supply!==2;
  // The 7th switch is the end of the RS485 line, the program does not use it, so it needs no restart
  const c=D.supply===0?[]:[0,1,2,3,4,5].filter(i=>(D.dip^D.dipNow)>>swBit(i)&1),on=(v,i)=>v>>swBit(i)&1?'ON':'OFF';
  $('dipn').hidden=!c.length;$('dipc').textContent=c.map(i=>t('dipCh',i+1,on(D.dip,i),on(D.dipNow,i))).join(', ');
}
// What the lights of the module do now, the same order as in the firmware (statusLed). Empty = not known: no connection, or a pause that has just ended
let lit;
function signal(){
  const s=Date.now()-D.at;
  return updating?'u':old?'':D.light==6?'u':D.find*1e3>s?'f':D.light||D.pause*1e3>s?D.light:'';
}
// Both lights side by side as on the module, blue and green. Drawn again only after a change, so the blinking is not interrupted
function lights(){
  const g=$('lights'),now=signal();
  if(lit==l+now)return;
  lit=l+now;g.textContent='';
  [['','fx','lt9'],['f1','fx','lt1'],['f2','fx','lt2'],['f3','fx','lt3'],['f4','fx','lt4'],['f5','fx','lt5'],['f0','fx','lt0'],['fx','fx','ltx'],['f1','fg','ltg'],['fa','fa fb','ltf'],['fa fr','fa fb fr','ltr'],['fx','fa','ltu']].forEach(([b,c,k])=>{
    const d=E(g,'div',null,'lt'),p=E(d,'b');E(p,'i',null,b);E(p,'i',null,c);E(d,'span',t(k));
    if(k=='lt'+now){d.setAttribute('aria-current','true');E(d,'em',t('ltN'))}
  });
}
async function oldNames(){
  $('olds').hidden=!D.oldNames;
  if(!D.oldNames)return;
  const r=await send('/names');
  if(r.ok)try{$('oldL').textContent=JSON.parse(r.text).map((n,i)=>n&&(i<D.led.length?'LED '+(i+1):'AO '+(i+1-D.led.length))+': '+n).filter(Boolean).join(' · ')}catch(e){}
}

// ---------------------------------------------------------------- debug
// Row = [type, time, source, length, text, number]
const text=r=>r[0]==6?r[4].replace(/^(.*?)( [\d.]+ V)?$/,(_,a,v='')=>(has('ev:'+a)??a)+v):r[4];
const shown=r=>{const k=$('fk').value,f=$('ft').value.toLowerCase();return(k==''||(k=='r'?r[0]<5||r[0]==7:k=='p'?[1,2,4].includes(r[0]):r[0]==k))&&(!f||(text(r)+' '+r[2]).toLowerCase().includes(f))};
function mean(r){
  const p=r[4].replace(/^rail\d+ /,'');let m,s='';
  if(r[0]==6)return t('k6');
  if(m=p.match(/^led(\d+) rgb (\d+)$/)){const v=+m[2];s=`LED ${m[1]} R${v%1000} G${Math.floor(v/1000)%1000} B${Math.floor(v/1e6)}`}
  else if(m=p.match(/^led(\d+) (dim|blk) (\d+)$/))s=`LED ${m[1]} `+(m[2]=='dim'?t('mDim')+' '+m[3]:t('mBlk',num(m[3]/500,1),m[3]));
  else if(m=p.match(/^ao(\d+) (\d+)$/))s=`AO ${m[1]} = ${num(m[2]/25.5,1)} V`;
  else if(m=p.match(/^1w\d (\S+) (\S+)/))s=`${t('mSens')} ${m[2]} °C`;
  else if(/^st \d/.test(p))s=t('mSt');
  else if(p=='rst')s=t('rst');
  return t(`k${r[0]}`)+(s?': '+s:'');
}
const cols=r=>{const e=r[0]==6,o=r[0]==5;return[r[5],tm(r[1],1),e?'':o?t('module'):r[0]==7?'web':r[2]=='0.0.0.0'?'RS485':r[2],e?'':o?t('all'):t('module'),e?'':r[3],text(r)+(!e&&r[3]>r[4].length?'…':''),mean(r)]};
const row=r=>{const e=E($('lb'),'tr',null,'k'+r[0]);cols(r).forEach(c=>E(e,'td',c))};
const count=()=>$('lc').textContent=t('count',rows.length,lost)+(rows.length&&!$('lb').children.length?' '+t('fNone'):'');
function log(){$('lb').textContent='';rows.filter(shown).forEach(row);$('lb').closest('.tw').scrollTop=1e9;count()}
let logging=false,tried=''; // tried = the test command waiting for its result in the log
async function pollLog(){
  if(logging)return;
  logging=true;
  const r=await send('/log?since='+since);
  logging=false;
  let d;
  if(!r.ok){if(!r.status||r.status==401){fail(r);next=Date.now()+2e3}return}
  try{d=JSON.parse(r.text)}catch(e){return}
  if(d.next<since){since=0;const x=[6,Date.now(),'',0,t('restarted'),''];rows.push(x);if(shown(x))row(x);D.stale=true;next=logAt=0;return}
  const base=Date.now()-d.now,w=$('lb').closest('.tw'),end=w.scrollTop+w.clientHeight>w.scrollHeight-40;
  if(since&&d.first>since)lost+=d.first-since;
  d.rows.forEach(x=>{
    x[1]+=base;rows.push(x);if(shown(x))row(x);
    if(tried&&(x[0]==7||x[0]==4)&&x[4].endsWith(tried)){$('tcm').textContent=mean(x);$('tcm').className=x[0]==7?'ok':'er';tried=''}
  });
  since=d.rows.length?d.rows.at(-1)[5]+1:d.next;
  if(rows.length>5000){rows=rows.slice(-4000);log()}
  if(d.rows.length&&end)w.scrollTop=1e9;
  count();
}
async function pollHealth(){
  const r=await send('/health');
  if(!r.ok)return;
  try{H=JSON.parse(r.text)}catch(e){return}
  health();
}
function health(){
  if(!H)return;
  const m=H.last.match(/after (\d+) s in part (\w+)/),slow=H.maxLoop>1000,low=H.minFree<250,p=H.ping,lostPing=p.noArp+p.noReply;
  $('vc').hidden=!H.vccRef;$('vx').hidden=H.vccRef==1100;if(H.vcc)$('vs').textContent=t(H.vccRef==1100?'calS0':'calS1',num(H.vcc/1e3,2));
  const a=[[t('hUp'),dur(H.up)],[t('hLast'),m?t('hUnexp',m[1],m[2]):t(H.last=='power on'?'hPower':H.last=='reset button'?'hButton':'hWanted'),m],[t('hRest'),H.restarts],[t('hLoops'),num(H.loops)],
    [t('hMax'),num(H.maxLoop)+' ms',slow],[t('hPart'),H.longStage+', '+num(H.longStageMs)+' ms',slow],[t('hWeb'),H.stages.web+' ms'],[t('hRam'),num(H.free)+' B, '+num(H.minFree)+' B',low],
    [t('hHeap'),H.heapFree+' B / '+H.heapBlocks],...(H.vcc?[[t('hVcc'),t('hVccV',num(H.vcc/1e3,2),num(H.vccMin/1e3,2)),H.vcc-H.vccMin>400]]:[]),...(H.flash?[[t('hFw'),t('hFw'+H.flash[0],H.flash[1]),H.flash[0]==2]]:[]),[t('hCmd'),num(H.commands)],[t('hPing'),t('hPingV',p.ok,lostPing,p.ms),lostPing>p.ok]];
  $('hs').textContent=t(a.some(x=>x[2])||D.supply===0||D.lowV||D.fwBad||!$('sbad').hidden?'hBad':'hOk');dl($('hd'),a); // the same rule as for the highlighted values
}

// ---------------------------------------------------------------- update of the firmware
const mark=s=>{const m=s.match(/RAILDUINO-FW:1:(\w+):([^;]{1,60});?/);return m&&[m[1],m[2]]};
function parseHex(s){
  const b=[];let hi=0,end=false;
  for(const x of s.split(/\r?\n/)){
    if(!x)continue;
    if(!/^:([0-9a-f]{2}){5,}$/i.test(x))throw 0;
    const v=x.slice(1).match(/../g).map(y=>parseInt(y,16)),a=v[1]*256+v[2];
    if(v.length!=v[0]+5||v.reduce((p,y)=>p+y,0)&255)throw 0;
    if(v[3]==0)for(let i=0;i<v[0];i++)b[hi+a+i]=v[4+i];
    else if(v[3]==1)end=true;
    else if(v[3]==2)hi=(v[4]*256+v[5])*16;
    else if(v[3]==4)hi=(v[4]*256+v[5])*65536;
  }
  if(!end)throw 0;
  return Uint8Array.from({length:b.length},(_,i)=>b[i]??255);
}
const crc32=d=>{let c=-1;for(let x of d){c^=x;for(let i=0;i<8;i++)c=c&1?(c>>>1)^0xEDB88320:c>>>1}return(~c>>>0).toString(16)};
const um=(s,c)=>{$('um').textContent=s;$('um').className=c||''};
const info=async()=>{const r=await send('/update/info');if(!r.ok)throw r;return JSON.parse(r.text)};
async function load(){
  fw=null;um('');$('un').textContent='';
  const f=$('uf').files[0];
  if(!f)return;
  try{
    let d=new Uint8Array(await f.arrayBuffer());
    if(d[0]==58)d=parseHex(new TextDecoder().decode(d));
    const m=mark(new TextDecoder('latin1').decode(d));
    if(!m)throw 0;
    const i=await info();
    if(m[0]!=mark(i.fw)[0])return um(t('uOther',m[0]),'er');
    if(d.length>i.max)return um(t('uLong',num(i.max)),'er');
    fw={d,m,crc:crc32(d)};
    $('un').textContent=t('uNew',m[1],num(d.length));
  }catch(e){um(e&&e.code?says(e):t('uBad'),'er')}
}
const why2=s=>/voltage/.test(s)?t('c_lowV'):/locked|bootloader|Test write/.test(s)?t('uNo'):/another module/.test(s)?t('uOther','?'):/checksum|not complete/.test(s)?t('uBad'):s.trim()?t('uFail',s.trim()):t('uNone');
async function post(q,body){
  for(let n=0;;n++){
    const r=await send('/update?'+q,{method:'POST',body},2e4);
    if(r.status||n>=5)return r;
    await wait(1000);
  }
}
async function install(){
  const n=fw.d.length;let r,p=0,errors=0;
  updating=true;um(t('uSend'));$('ub').value=0;
  try{
    r=await post('begin='+n+'&crc='+fw.crc);
    if(!r.ok)return um(why2(r.text),'er');
    while(p<n){
      r=await post('part='+p,fw.d.slice(p,p+2048));
      if(r.ok){p+=2048;errors=0;um(t('uSend'))}
      else{
        if(++errors>20)return um(why2(r.text),'er');
        um(t('uLost',Math.round(p/n*100)));
        await wait(1500);
        try{const i=await info();if(i.size!=n)return um(t('uRst'),'er');p=i.received}catch(e){}
      }
      $('ub').value=Math.min(100,p/n*100);
    }
    um(t('uCheck'));
    r=await post('finish=1');
    if(!r.ok&&r.status)return um(why2(r.text),'er');
    um(t('uInst'));
    for(let i=0,e=Date.now()+12e4;Date.now()<e;i++){
      await wait(2000);
      try{
        const x=mark((await info()).fw);
        if(x[1]==fw.m[1]){D.stale=true;fw=null;$('un').textContent='';return um(t('uDone'),'ok')}
        if(i>5)return um(t('uOld'),'er');
      }catch(e){}
    }
    um(t('uDead'),'er');
  }finally{updating=false;next=0}
}

// ---------------------------------------------------------------- dialogs and buttons
function ask(h,p,yes,f,bad){
  $('dh').textContent=yes?h+': '+me()+'?':me();$('dp').textContent=p;
  $('dy').textContent=yes||'OK';$('dy').className=bad?'p x':'p';$('dn').hidden=!yes;
  $('dy').onclick=()=>{$('dlg').close();f&&f()};
  if(!$('dlg').open)$('dlg').showModal();
}
const tell=s=>ask('',s);
$('dn').onclick=()=>$('dlg').close();
const A={
  goDesc:()=>{show('set');$('de').focus()},
  setPw:()=>{show('set');$('pws').scrollIntoView();scrollBy(0,-150);$('p1').focus({preventScroll:true})},
  pause:()=>ask(t('pz'),t('askPause',$('pm').value),t('pzB'),()=>act('/pause?min='+$('pm').value),1),
  resume:()=>act('/pause?min=0'),
  tc:()=>{const v=$('tcv').value.trim();if(v=='rst')A.reboot();else if(v){
    // Read the same way as the firmware does (executeCommand): spaces do not matter, no value is 0, more than 255 is 255
    const go=()=>act('/test?c='+encodeURIComponent(v)).then(ok=>{logAt=0;tried=ok?v:'';$('tcm').textContent=ok?t('tcS'):'';$('tcm').className=''}),m=v.match(/^ao([1-9]\d?)/i),x=m&&Math.min(255,Math.max(0,parseInt(v.slice(4))||0));
    if(m)ask(t('tc'),t('aoAsk','AO '+m[1],volt(x),x),t('aoYes'),go);else go();
  }},
  sens:()=>{show('home');$('sens').closest('section').scrollIntoView()},
  ask:askAgain,find:()=>cmd('find=1'),found:()=>cmd('find=0'),
  scan:async()=>{if(await cmd('scan=1')){$('scn').textContent=t('scanR');setTimeout(()=>$('scn').textContent=t('scanD'),2e4)}},
  oldDel:()=>ask(t('askNames'),t('askNamesP'),t('oldDel'),()=>cmd('deleteNames=1').then(ok=>{if(ok)$('olds').hidden=true;D.stale=true}),1),
  clear:()=>{rows=rows.filter(r=>!shown(r));lost=0;log()},
  csv:()=>{
    const q=c=>'"'+String(c).replace(/"/g,'""')+'"',a=E(document.body,'a');
    a.href=URL.createObjectURL(new Blob(['\ufeff'+[t('cols').split('|'),...rows.filter(shown).map(cols)].map(r=>r.map(q).join(';')).join('\n')],{type:'text/csv'}));
    a.download='rail'+D.addr+'-log.csv';a.click();a.remove();
  },
  last:()=>{if(D.lastCommandIP!='0.0.0.0'){$('mi').value=D.lastCommandIP;ipNew=true}},
  ip:()=>{
    const v=$('mi').value.trim(),go=()=>act('/security?masterIP='+encodeURIComponent(v),'mm').then(ok=>{if(ok)ipNew=false;D.stale=true});
    if(v&&v!=D.lastCommandIP)ask(t('askIp'),t(D.lastCommandIP=='0.0.0.0'?'askIpN':'askIpP',v,D.lastCommandIP),t('save'),go);else go();
  },
  pw:async()=>{
    const a=$('p1').value,o=$('p0').value,m=(s,c)=>{$('pwm').textContent=s;$('pwm').className=c};
    if(!/^[ -~]{8,30}$/.test(a))return m(t('pwE1'),'er');
    if(a!=$('p2').value)return m(t('pwE2'),'er');
    if(D.passwordSet&&!o)return m(t('pwNo'),'er');
    if(!/^[ -~]*$/.test(o))return m(t('c_pwWrong'),'er');
    const h={'X-New':btoa(a)};
    if(D.passwordSet)h['X-Old']=btoa('admin:'+o);
    const r=await send('/password',{headers:h},15e3);
    if(!r.ok)return m(says(r),'er');
    $('p0').value=$('p1').value=$('p2').value='';m(t('pwOk'),'ok');dead=true;setTimeout(()=>location.reload(),3e3);
  },
  swc:()=>{const h=$('swg').hidden=!$('swg').hidden;$('swc').setAttribute('aria-expanded',!h)},
  swoff:()=>act('/command?sweep=0'),
  factory:()=>{
    const o=$('p3').value;
    $('fcm').textContent=!o?t('pwNo'):!/^[ -~]*$/.test(o)?t('c_pwWrong'):'';
    if(!$('fcm').textContent)ask(t('fc'),t('fcA'),t('fcB'),async()=>{
      const r=await send('/password?reset=1',{headers:{'X-Old':btoa('admin:'+o)}},15e3);
      $('p3').value='';
      if(!r.ok)return $('fcm').textContent=says(r);
      rebootAt=Date.now();D.stale=true;next=Date.now()+3e3;
    },1);
  },
  reboot:()=>ask(t('rst'),t('rstD'),t('rst'),()=>act('/reboot').then(ok=>{if(ok){rebootAt=Date.now();D.stale=true;next=Date.now()+3e3}}),1)
};
function show(p){
  if(free&&free!='*'&&p!='home')askAgain();
  page=p;
  ['home','dbg','upd','set'].forEach(i=>$(i).hidden=i!=p);
  Q('nav button').forEach(b=>b.dataset.p==p?b.setAttribute('aria-current','page'):b.removeAttribute('aria-current'));
  if(p=='dbg')log();
  title();view();scrollTo(0,0);
}
function lang(){
  R.lang=l;
  Q('[data-t]').forEach(e=>e.textContent=t(e.dataset.t));
  Q('main h2').forEach(h=>h.dataset.old=t('staleT'));
  // Answers written in the former language
  Q('p[role=status]:not(#um)').forEach(e=>e.textContent='');
  if(!updating){um('');$('un').textContent=fw?t('uNew',fw.m[1],num(fw.d.length)):''}
  const k=$('fk').value;
  $('fk').textContent='';
  [['','fAll'],['r','fR'],['5','fS'],['p','fP'],['6','fE']].forEach(([v,x])=>E($('fk'),'option',t(x)).value=v);
  $('fk').value=k;$('ft').placeholder=t('fText');$('mi').placeholder=t('anyone');
  $('stop').textContent=t(run?'stop':'start');
  $('lh').textContent='';t('cols').split('|').forEach(x=>E($('lh'),'th',x));
  title();
  if(built){values(false);about();dips();log();health()}else aos();
  view();
}
document.addEventListener('click',e=>{
  const b=e.target.closest('button');
  if(!b)return;
  touched=Date.now();
  const d=b.dataset;
  if(d.p)show(d.p);
  if(d.go)show(d.go);
  if(d.a)A[d.a]();
  if(d.o){pick(+d.o);reveal($('aoh'),1)}
  if(d.i){sel=+d.i;testTill=0;$('le').textContent='';if(/INPUT|SELECT/.test(document.activeElement.tagName))document.activeElement.blur();leds();editor();reveal($('ledh'),1)}
});
$('swb').onclick=()=>{
  const f=['swf','swt','sws','swm'].map($),[a,b,s,m]=f.map(e=>+e.value),n=ao+1,out=f.some(e=>!e.value||!e.checkValidity())||a==b,bad=out||m*60<2*s;
  $('swe').textContent=out?t('swE'):bad?t('swE2'):'';
  if(!bad)ask(t('sw'),t('swQ',n,num(a,1),num(b,1),s,m),t('swY'),()=>{want=null;act(`/command?sweep=${n}&from=${Math.round(a*25.5)}&to=${Math.round(b*25.5)}&time=${Math.round(s)}&min=${Math.round(m)}`)});
};
const led=q=>cmd('led='+(sel+1)+'&'+q);
$('an').onchange=e=>{note('a'+ao,e.target.value);aos()};
$('ar').oninput=e=>prep(+e.target.value);
$('ax').oninput=e=>{const x=e.target;if(x.value&&x.checkValidity())prep(Math.round(+x.value*25.5));else{want=null;aos()}};
$('ax').onblur=e=>{if(want==null&&!e.target.checkValidity()||!e.target.value)$('acx').textContent=t('numE',0,volt(255));aos()};
$('ar').onpointerdown=()=>{hand=true};
$('ar').onpointercancel=()=>{hand=false;want=null;aos()}; // the finger scrolls the page
$('ar').onchange=()=>{if(isFree()&&hand)put();hand=false;aos();if(want!=null)$('ac').scrollIntoView({block:'nearest'})};
$('ar').onkeydown=$('ax').onkeydown=e=>{hand=false;if(e.key=='Enter'&&isFree())put()};
$('acy').onclick=()=>{$('ar').focus();put()};
$('acq').onclick=()=>{free='a'+ao;$('ar').focus();put()};
$('acw').onclick=()=>ask(t('frW'),t('frP'),t('frW'),()=>{if(old||want==null)return;free='*';put()});
document.addEventListener('visibilitychange',()=>document.hidden&&askAgain());
$('acn').onclick=()=>{want=null;$('ar').focus();aos()};
['swf','swt','sws','swm'].forEach(i=>$(i).oninput=aos);
$('en').onchange=e=>{note('l'+sel,e.target.value);leds()};
$('ec').onchange=e=>{led('rgb='+e.target.value.slice(1));done(e.target)};
$('ej').oninput=e=>{$('ejn').value=e.target.value;$('ejv').textContent=Math.round(e.target.value/2.55)+' % ('+e.target.value+')'};
$('ej').onpointercancel=()=>{held=null;editor()}; // the finger scrolls the page
$('ej').onchange=e=>{led('dim='+e.target.value);done(e.target)};
$('ejn').onchange=e=>{if(numE(e.target,'le',0,255,D.led[sel][3]))led('dim='+Math.round(e.target.value))};
$('bsb').onclick=async()=>{const v=D.led[sel][4];for(const i of others())await cmd('led='+(i+1)+'&blk='+v)};
$('ebs').onchange=e=>{const v=e.target.value;done(e.target);$('le').textContent='';if(v=='x'){own=sel;editor();$('eb').focus()}else{own=-1;led('blk='+v)}};
$('eb').onchange=e=>{if(numE(e.target,'le',.2,19.9,Math.round(D.led[sel][4]/50)/10||3,' s'))led('blk='+Math.round(e.target.value*500))};
$('et').onclick=()=>{testTill=Date.now()+3e4;cmd('test='+(sel+1));setTimeout(()=>{next=0},5200)};
$('de').onchange=e=>cmd('desc='+encodeURIComponent(e.target.value.trim()),'dm').then(()=>{D.stale=true});
$('cy').onchange=e=>{if(numE(e.target,'dm',5,60,D.cycle/1000,' s'))cmd('oneWireCycle='+Math.round(e.target.value)*1000,'dm').then(()=>{D.stale=true})};
// The measurement of 5 V made more accurate by a multimeter, 0 = without it
const cal=async v=>{if(await cmd('vcc='+v,'vm')){$('va').value='';healthAt=0}};
$('vb').onclick=()=>{const e=$('va'),v=Math.round(e.value*1e3);if(v>=4500&&v<=5500)cal(v);else{$('vm').textContent=t('calE');$('vm').className='er';e.focus()}};
$('va').onkeydown=e=>{if(e.key=='Enter')$('vb').click()};
$('vx').onclick=()=>cal(0);
$('mb').onchange=e=>cmd('modbus='+(e.target.checked?1:0),'dm').then(()=>{D.stale=true});
$('uf').onchange=load;
$('ug').onclick=()=>ask(t('nUpd'),D.ver+' → '+fw.m[1]+'. '+t('uP1'),t('uGo'),install);
$('stop').onclick=()=>{run=!run;$('stop').textContent=t(run?'stop':'start')};
$('fk').onchange=$('ft').oninput=log;
// Enter does the same as the button next to the field. Without preventDefault the same press also confirms or closes the dialog it has opened
Object.entries({tcv:'tc',mi:'ip',p0:'pw',p1:'pw',p2:'pw',p3:'factory'}).forEach(([i,a])=>$(i).onkeydown=e=>{if(e.key=='Enter'){e.preventDefault();A[a]()}});
$('mi').oninput=()=>{ipNew=true};
Object.keys(LANGS).forEach(k=>E($('lang'),'option',LANGS[k]._name).value=k);
$('lang').value=l;
$('lang').onchange=()=>{l=$('lang').value;try{localStorage.lang=l}catch(e){}lang()};
document.addEventListener('visibilitychange',()=>{if(!document.hidden){next=0;tick()}});
addEventListener('online',()=>{next=0});
