// Copyright (C) 2026-2027  Ondřej Hala
// SPDX-License-Identifier: GPL-3.0-or-later
// ---------------------------------------------------------------- drawing of the module
// 6 terminal blocks of 12 as on the module: LED 1-4, 5-8, analog outputs / LED 9-12, 13-16, 1-Wire + RS485 + power
// Column of a voltage filled from the bottom, the same in the drawing and in the tiles of the outputs. x, y = its middle, h = its height
const tubeOf=(x,y,h=32)=>`<rect x="${x-6}" y="${y-h/2}" width="12" height="${h}" rx="2" class="tube"/><rect x="${x-6}" width="12" rx="2" class="fill" data-y="${y+h/2}" data-h="${h}"/>`;
const level=(f,v)=>{const h=f.dataset.h*Math.min(1,v/255);f.setAttribute('height',h);f.setAttribute('y',f.dataset.y-h)};
const TW=28,X0=b=>38+b*354;
function draw(){
  const s=[],T=(x,y,c,v,a='')=>s.push(`<text x="${x}" y="${y}" class="${c}" ${a}>${v}</text>`);
  s.push('<rect y="138" width="1120" height="54" class="rail"/><path d="M0 146h1120M0 184h1120" class="raill"/><rect x="26" y="8" width="1068" height="314" rx="14" class="case"/>');
  for(let r=0;r<2;r++)for(let b=0;b<3;b++){
    const y=r?270:20,x=X0(b);
    s.push(`<rect x="${x-5}" y="${y}" width="${TW*12+10}" height="40" rx="4" class="term"/>`);
    for(let i=0;i<12;i++)s.push(`<circle cx="${x+TW*i+14}" cy="${y+20}" r="8" class="screw"/><path d="M${x+TW*i+9} ${y+25}l10-10" class="slot"/>`);
  }
  const letters=(x,r,l)=>l.forEach((v,i)=>T(x+TW*i+14,r?262:76,'le',v));
  // The terminals belong to the target as well, a finger needs more than the small picture
  const group=(id,x,w,r,label,body)=>{s.push(`<g id="${id}" class="hit r${r}" role="button" tabindex="0"><rect x="${x}" y="${r?165:8}" width="${w}" height="157" fill="transparent"/><rect x="${x+2}" y="${r?200:64}" width="${w-4}" height="${r?66:66}" rx="8" class="box2"/>`);body();T(x+w/2,r?216:126,'nm',label);s.push('</g>')};
  for(let i=0;i<16;i++){
    const r=i>7?1:0,x=X0(Math.floor(i%8/4))+i%4*TW*3;
    group('g'+i,x,84,r,`<tspan class="sm">LED </tspan>${i+1}`,()=>{letters(x,r,['R','G','B']);s.push(`<circle cx="${x+42}" cy="${r?236:97}" r="13" class="lamp"/>`)});
  }
  for(let i=0;i<12;i++){
    const x=X0(2)+i*TW;
    group('v'+i,x,TW,0,'',()=>{T(x+14,78,'le',i+1);s.push(tubeOf(x+14,97,26))});
  }
  T(X0(2)+168,152,'cap','AO 1–12 · 0–10 V');
  const x=X0(2);
  [0,1].forEach(i=>group('w'+i,x+i*84,84,1,'1-Wire '+(i+1),()=>{letters(x+i*84,1,['1W','5V','0V']);T(x+i*84+42,232,'val','');T(x+i*84+42,247,'val tiny','')}));
  group('rs',x+168,56,1,'RS485',()=>{letters(x+168,1,['A+','B-']);T(x+196,240,'val','')});
  letters(x+224,1,['GND','GND','VCC','VCC']);T(x+280,216,'nm','','id="pwr"');
  T(560,172,'me','','id="bme"');
  $('board').innerHTML='<svg viewBox="0 0 1120 330">'+s.join('')+'</svg>';
  const go=e=>{
    const g=e.target.closest('.hit');
    if(!g)return;
    const n=+g.id.slice(1),k=g.id[0],phone=innerWidth<=640;
    if(k=='g'){sel=n;testTill=0;leds();editor();reveal($('ledh'))}
    else if(g.id=='rs'){show('set');$('dipS').scrollIntoView()} // RS485 is set by the switches
    else if(k=='v'){pick(n);if(phone)$('aos').scrollIntoView({behavior:'smooth'});else reveal($('aoh'))} // 12 outputs are too narrow for a finger, so the tiles are shown
    else $('sens').closest('section').scrollIntoView({behavior:'smooth'});
  };
  $('board').onclick=go;
  $('board').onkeydown=e=>{if(e.key=='Enter'||e.key==' '){e.preventDefault();go(e)}};
}
// Values in the drawing, colours of a lamp are the same as in the list
function board(){
  if(!$('board').firstChild)draw();
  $('bme').textContent=me();$('pwr').textContent=t('pwr');
  D.led.forEach((x,i)=>{
    const g=$('g'+i),c=g.querySelector('.lamp'),on=x[3]&&(x[0]||x[1]||x[2]),white=D.testLed==i+1;
    g.classList.toggle('sel',i==sel);g.setAttribute('aria-pressed',i==sel);
    c.classList.toggle('br',!!(on&&x[4]&&!white&&!old));
    c.style.setProperty('--t',x[4]*2+'ms');
    c.style.fill=white?'#fff':on?`color-mix(in srgb,${hex(x)} ${30+x[3]/3.65}%,transparent)`:'';
    g.setAttribute('aria-label','LED '+(i+1)+', '+t((old?'ledWas':'ledState')+(on?x[4]?2:1:0))+(N['l'+i]?', '+N['l'+i]:''));
  });
  D.ao.forEach((v,i)=>{
    const g=$('v'+i);
    g.classList.toggle('sel',i==ao);g.setAttribute('aria-pressed',i==ao);
    level(g.querySelector('.fill'),v);
    g.querySelector('.nm').textContent=num(v/25.5,1);
    g.setAttribute('aria-label','AO '+(i+1)+', '+num(v/25.5,1)+' V');
  });
  [0,1].forEach(i=>{
    const a=D.sensors.filter(s=>s.bus==i+1),c=a.filter(s=>s.ok).map(s=>s.temp),lo=num(Math.min(...c),1),hi=num(Math.max(...c),1),v=c.length?(lo==hi?lo:lo+' – '+hi)+' °C':'–',n=a.length>1?t('sensCount',a.length):'';
    const e=$('w'+i).querySelectorAll('.val');
    e[0].textContent=n||v;e[1].textContent=n?v:'';$('w'+i).setAttribute('aria-label','1-Wire '+(i+1)+', '+n+' '+v);
  });
  const m=D.dip&32?'Modbus':t('rsText');
  $('rs').querySelector('.val').textContent=m;$('rs').setAttribute('aria-label','RS485, '+m);
}

// ---------------------------------------------------------------- state of the connection
// kind: ok, wait (header only), upd (this page sends a firmware, header only), check (first failure), off, pc, busy, rst, auth, back
let kind='ok',kind0='',old=false,wasUp=0,back=null,lockTill=0,stopGame=null,frozen=false;
const time=ms=>{const x=Math.max(0,Math.round(ms/1e3));return nb(x<60?x+' s':x<3600?Math.floor(x/60)+' min '+x%60+' s':Math.floor(x/3600)+' h '+Math.floor(x%3600/60)+' min')};
const HEAD={wait:'stWait',check:'stCheck',off:'stOff',pc:'stPc',busy:'stBusy',rst:'stRst',auth:'stAuth',lim:'stLim',upd:'stUpd'};
const RED=['off','pc','auth','lim'];
function connected(){ // called after every reply
  if(kind=='off'||kind=='pc')back={ms:Date.now()-outage,restart:D.up<wasUp};
  wasUp=D.up;
}
let outage=0;
function lock(on){
  // Without a password the module only shows its state, so nothing but the password can be filled in
  const no=built&&!old&&!D.passwordSet,pw=on;
  on=on||no;
  // Notes and the choice of an output work without the module as well
  Q('#home input:not(#an):not(#en),#ebs,#bsb,#swb,[data-a=scan],[data-a=reboot],[data-a=swoff],#pm,.cf .p,#acq,#acw,#et,#set input,#vc input,#vc button:not(.lk),#set button:not(.lk),#tcv,[data-a=tc],[data-a=pause],[data-a=resume],[data-a=find],[data-a=found],#uf').forEach(e=>{e.disabled=e.closest('#pws')?pw:on;if(no&&e.disabled)e.title=t('npL');else e.removeAttribute('title')});
  Q('.lk').forEach(e=>{e.hidden=!no});
  if(built&&!D.webUpdate)$('uf').disabled=true;
  $('ug').disabled=on||!fw||!D.webUpdate||!D.passwordSet||updating;
}
// Keeps the page where it is when a message above it appears or goes away, nothing may jump under the finger
let steadyIn=false;
function steady(f){
  if(steadyIn)return f();
  // Measured is the first line under the heading of the section in the middle of the screen, a heading may get longer by its label
  const c=[...$(page).children].find(e=>e.offsetParent&&e.getBoundingClientRect().bottom>innerHeight/2)||$(page),e=[...c.children].find(x=>x.tagName!='H2'&&x.offsetParent)||c,y=()=>e.getBoundingClientRect().top,a=y(),s=scrollY;
  steadyIn=true;
  try{f()}finally{steadyIn=false}
  if(s>40&&e.offsetParent&&Math.abs(y()-a)>1)scrollBy(0,y()-a);
}
const view=()=>steady(viewNow);
function viewNow(){
  const now=Date.now(),failed=tries>0;
  if(!failed)outage=last;
  const offline=navigator.onLine===false;
  kind=updating?'upd':offline||why=='pc'?'pc':rebootAt&&now-rebootAt<6e4?'rst':why=='login'?'auth':why=='lim'?'lim':why=='busy'?tries>1?'busy':'wait':failed?tries>1?'off':'check':asked&&now-asked>1e3?'wait':back?'back':'ok';
  if(kind!='back'&&RED.includes(kind))back=null;
  const was=old,red=RED.includes(kind),card=!['ok','wait','check','upd'].includes(kind),W=$('wait');
  old=!['ok','wait','back'].includes(kind)&&(kind!='busy'||now-last>1e4);
  if(was&&!old)lockTill=now+1e3; // a tap meant for the card must not hit a control
  R.classList.toggle('bad',red);R.classList.toggle('warn',['check','busy','rst'].includes(kind));R.classList.toggle('back',kind=='back');R.classList.toggle('old',old);
  ['home','dbg','set','upd'].forEach(i=>$(i).classList.toggle('stale',old&&(i!='upd'||!updating)));
  if(old){
    Q('#home h2,#dbg section:first-child h2,#dbg section:last-child h2,#set .st').forEach(h=>h.dataset.old=t('asOf',tm(last)));
    Q('#set h2:not(.st),#upd h2,#dbg section:not(:first-child):not(:last-child) h2').forEach(h=>h.dataset.old=t('locked'));
  }
  if(was!=old&&built){leds();aos()}
  lock(!built||old||now<lockTill);
  $('lt').textContent=HEAD[kind]?t(HEAD[kind])+(kind=='off'||kind=='pc'?' '+time(now-last):''):built?t('live1',ago(Math.round((now-last)/1e3))):t('live0');
  document.title=(red?'! '+t(HEAD[kind])+' · ':'')+me();
  if(kind!=kind0){$('say').textContent=kind=='ok'?'':kind=='back'?t('backH'):t(HEAD[kind]);$('wu').textContent='';kind0=kind}
  W.hidden=!card;
  if(card){
    const at=tm(last);
    $('wh').textContent=t(kind+'H');
    $('wp').textContent=t(kind+'P',at,time(back&&kind=='back'?back.ms:now-last))+(kind=='back'&&back.restart?' '+t('backR'):'')+(kind=='busy'&&now-last>3e4?' '+t('busyL',at,time(now-last)):'');
    if(has(kind+'U')&&!$('wu').children.length)t(kind+'U',D.ip||location.host).split('|').forEach(x=>E($('wu'),'li',x));
    $('wu').hidden=!has(kind+'U');
    $('wl').hidden=kind!='off'&&kind!='pc';
    $('again').textContent=t(kind=='back'?'close':kind=='auth'?'authB':'again');
    $('wn').textContent=kind=='back'||kind=='auth'?'':polling?t('trying'):t('retry',Math.max(1,Math.ceil((next-now)/1e3)));
    $('wt').textContent=(why=='busy'?'HTTP 503':why=='login'?'HTTP 401':why=='lim'?'HTTP 429':offline?'navigator.onLine = false':t('tNone'))+' · '+t('tTry',tries)+' · '+(D.ip||location.host);
    $('wd').hidden=kind=='back';
  }
  const canPlay=kind=='off'||kind=='pc';
  if(stopGame&&!canPlay&&!frozen){stopGame();frozen=true}
  if(frozen&&kind!='back'){$('game').textContent='';stopGame=null;frozen=false}
  $('play').hidden=!canPlay||!!stopGame;
  $('noPass').hidden=!built||kind=='auth'||kind=='lim'||!!D.passwordSet;
  const p=D.pause*1e3-(now-D.at),f=D.find*1e3-(now-D.at);
  $('paused').hidden=$('pzr').hidden=!(p>0);
  $('pzt').hidden=!(p>0);$('pzs').hidden=p>0;
  if(p>0)$('pt').textContent=$('pzt').textContent=t('pausedT',Math.floor(p/6e4),Math.floor(p%6e4/1e3));
  const fd=f>0&&!updating&&D.light!=6; // an update ends it
  $('finding').hidden=!fd;$('find').dataset.a=fd?'found':'find';$('find').textContent=fd?t('found')+' ('+Math.ceil(f/1e3)+')':t('find');
  if(built)lights();
  if(free&&(old||now>till||!D.passwordSet))askAgain();
  freeLeft();
  if(f>0)$('fdt').textContent=t('findT',Math.ceil(f/1e3));
  const w=D.sweep||[0],l=w[3]-(now-D.at)/1e3;
  $('swn').hidden=!(w[0]&&l>0);
  if(w[0])$('swx').textContent=t('swX',w[0],num(D.ao[w[0]-1]/25.5,1),Math.floor(l/60),String(Math.floor(l%60)).padStart(2,0));
  if(built&&!old){heard();if(w[0])aos()}
  $('fac').hidden=!D.passwordSet;
  $('oldp').hidden=!D.passwordSet;
  if(built&&!D.webUpdate&&!$('um').textContent)um(t('uNo'));
  if(built&&$('tested').hidden==(now<testTill))editor();
  refocus();
}
// A button which hides itself (the end of the pause, Found it) would leave the keyboard at the beginning of the page
let lastF=null;
const refocus=()=>{if(lastF&&document.activeElement==document.body){if(lastF.isConnected&&!lastF.offsetParent)$('live').focus({preventScroll:true});lastF=null}};
document.addEventListener('focusin',e=>{lastF=e.target});
$('again').onclick=()=>{
  if(kind=='back'){back=null;view()}
  else if(kind=='auth')location.reload();
  else{next=0;tick()}
};
$('live').onclick=()=>{if(!$('wait').hidden)$('wait').scrollIntoView()};

// ---------------------------------------------------------------- game for waiting: 9 windows, a tap flips a window and its neighbours
function game(el){
  const g=document.createElement('div'),m=document.createElement('p'),n=document.createElement('button');
  let r=0,s,k,z=[],end;
  const flip=i=>[i,i-3,i+3,i%3?i-1:-1,i%3<2?i+1:-1].forEach(j=>{if(j in z)z[j]=!z[j]});
  const w=[...Array(9)].map((_,i)=>{const b=document.createElement('button');b.onclick=()=>{if(!end&&s){k++;flip(i);paint()}};g.append(b);return b});
  const paint=()=>{
    s=z.filter(x=>x).length;
    w.forEach((b,i)=>{b.className=z[i]?'on':'';b.setAttribute('aria-label',t('gW')+' '+(i+1)+', '+t(z[i]?'gOn':'gOff'))});
    n.hidden=s>0;m.textContent=s?t('gRule')+' '+t('gInfo',Math.min(r+1,9),k):t('gWin',k);
  };
  const start=()=>{r++;k=0;z=Array(9).fill(false);[...z.keys()].sort(()=>Math.random()-.5).slice(0,r+1).forEach(flip);paint();w[4].focus()};
  g.className='game';m.role='status';n.textContent=t('gNext');n.onclick=()=>end||start();
  g.onkeydown=e=>{
    const d={ArrowLeft:-1,ArrowRight:1,ArrowUp:-3,ArrowDown:3}[e.key],i=w.indexOf(e.target);
    if(d){e.preventDefault();if(d%3?(i%3+d+3)%3==i%3+d:1)w[i+d]?.focus()}
  };
  el.append(m,g,n);start();
  return()=>{end=1;[...w,n].forEach(b=>b.setAttribute('aria-disabled','true'));m.textContent=t('gEnd')};
}
$('play').onclick=()=>{stopGame=game($('game'));$('play').hidden=true};

// ---------------------------------------------------------------- start
$('ld').remove();
last=D.at=Date.now(); // the page itself came from the module
show(location.pathname=='/debug'?'dbg':location.pathname=='/update'?'upd':'home');
lang();
setInterval(tick,500);
tick();
