// Copyright (C) 2026-2027  Ondřej Hala
// SPDX-License-Identifier: GPL-3.0-or-later
#include "SPI.h"
#include "EEPROM.h"
#include "utility/w5100.h"
#include "OneWire.h"
#include <set>
uint8_t MCUSR;uint32_t g_ms=1000;int g_tick,g_din[100],g_ain[100],g_out[100],g_led[100][3];Ser Serial;Ser3 Serial3;std::string g_ser;std::string g_ser3;Eth Ethernet;W51 W5100;SPIC SPI;unsigned char g_ee[4096];EE EEPROM;uint16_t TCNT1;char*__brkval;char __heap_start;
uint16_t EthernetServer::server_port[MAX_SOCK_NUM];static std::string g_buf;
uint8_t Eth::socketStatus(uint8_t s){return s<2||s>3?0:g_open[s-2]?SnSR::ESTABLISHED:SnSR::LISTEN;}
int Eth::socketRecvAvailable(uint8_t s){return s<2||s>3?0:g_tcp[s-2].size();}
int Eth::socketRecv(uint8_t s,uint8_t*b,int16_t n){return EthernetClient(s).read(b,n);}
uint16_t Eth::socketBufferData(uint8_t s,uint16_t o,const uint8_t*b,uint16_t n){if(s==3&&o==0&&n<=260)return n;if(s!=2||o!=g_buf.size()||o+n>2048){printf("BAD WRITE TO THE CHIP: socket %d offset %d length %d have %zu\n",s,o,n,g_buf.size());abort();}g_buf.append((const char*)b,n);return n;}
void Eth::socketDisconnect(uint8_t s){if(s==2||s==3){g_open[s-2]=0;g_tcp[s-2].clear();if(s==2)g_buf.clear();}}
void W51::execCmdSn(int s,int c){if(s==2&&c==Sock_SEND){g_out80+=g_buf;g_buf.clear();}}
struct FreeBlockX;FreeBlockX*__flp;
std::deque<std::string> g_in;std::vector<std::string> g_sent;std::map<int,std::vector<Rom>> g_ow;std::string g_tcp[2],g_out80;bool g_open[2];IPAddress g_from(192,168,50,10),g_udpfrom(192,168,50,10);
#ifdef LED
#endif
char* dtostrf(double v,signed char w,unsigned char p,char*b){char t[400];snprintf(t,400,"%*.*f",w,p,v);strcpy(b,t);return b;}
static char*cv(unsigned long u,bool n,char*b,int r){char t[70];int i=0;do{int d=u%r;t[i++]=d<10?'0'+d:'a'+d-10;u/=r;}while(u);char*o=b;if(n)*b++='-';while(i)*b++=t[--i];*b=0;return o;}
char* ltoa(long v,char*b,int r){return cv(v<0&&r==10?-(unsigned long)v:v,v<0&&r==10,b,r);}char* itoa(int v,char*b,int r){return ltoa(v,b,r);}
char* ultoa(unsigned long v,char*b,int r){return cv(v,0,b,r);}char* utoa(unsigned v,char*b,int r){return cv(v,0,b,r);}
#ifdef LED
#define RST
#else
#define RST
#endif
static void rh(){throw 1;}
static uint64_t rs=88172645463325252ull;static uint32_t R(uint32_t n){rs^=rs<<13;rs^=rs>>7;rs^=rs<<17;return (rs>>11)%n;}
typedef std::string S;
static S ch(std::initializer_list<const char*>l){auto i=l.begin();std::advance(i,R(l.size()));return *i;}
static S rnd(int n,bool txt){S s;while(n--)s+=(char)(txt?32+R(95):R(256));return s;}
static S num(){switch(R(9)){case 0:return "";case 1:return "-1";case 2:return "65536";case 3:return "4294967296";case 4:return "99999999999999999999999999999999999999";case 5:return std::to_string(R(20));case 6:return "1e30";case 7:return std::to_string(R(300))+"."+std::to_string(R(99));default:return std::to_string(R(70000));}}
static S b64(const S&in){static const char*t="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";S o;for(size_t i=0;i<in.size();i+=3){uint32_t v=(uint8_t)in[i]<<16|(i+1<in.size()?(uint8_t)in[i+1]<<8:0)|(i+2<in.size()?(uint8_t)in[i+2]:0);for(int j=0;j<4;j++)o+=(j==3&&i+2>=in.size())||(j==2&&i+1>=in.size())?'=':t[v>>(18-6*j)&63];}return o;}
static S mut(S s){int k=R(4);while(k--&&s.size()){size_t p=R(s.size());switch(R(5)){case 0:s[p]=R(256);break;case 1:s.erase(p,1+R(6));break;case 2:s.insert(p,rnd(R(20),R(2)));break;case 3:s.insert(p,s.substr(R(s.size()),R(30)));break;default:s=s.substr(0,p);}}return s;}
static S cmd(){S u="rail"+std::to_string(R(8)?ADDR:R(17));int n=R(4)?1+R(17):R(70000);S N=std::to_string(n);switch(R(10)){case 0:return u+" ro"+N+(R(2)?" on":" off");case 1:return u+(R(2)?" ho":" lo")+N+(R(2)?" on":" off");case 2:return u+(R(2)?" ho":" lo")+N+"_pwm "+num();case 3:case 4:return u+" ao"+N+" "+num();case 5:return u+" led"+N+" rgb "+num();case 6:return u+" led"+N+" dim "+num();case 7:return u+" led"+N+" blk "+num();case 8:return R(20)?u+" rs"+rnd(R(30),1):u+" rst";default:return u+" "+rnd(R(80),R(2));}}
static S path(){if(!R(12))return R(3)?S("/update?")+ch({"begin","part","finish","cancel","x"})+"="+num()+"&crc="+num()+(R(4)?"":"&force=1"):S(ch({"/update","/update/info"}));switch(R(16)){case 0:return "/";case 1:return "/status";case 2:return "/log?since="+num();case 3:return "/health";case 4:return "/debug";case 5:return "/pause?min="+num();case 6:return "/test?c="+cmd();case 7:return "/security?masterIP="+(R(2)?S("192.168.50.10"):num()+"."+num()+"."+num()+".1");case 8:return "/password";case 9:return "/reboot";case 10:return "/?lock="+num();
 default:{S p="/command?";int k=1+R(4);while(k--)p+=KEYS[R(sizeof KEYS/sizeof*KEYS)]+S(R(3)?std::to_string(R(18)):"")+"="+(R(3)?num():rnd(R(60),1))+(k?"&":"");return p;}}}
unsigned char g_flash[0x40000];volatile unsigned long timer0_millis;
static S pw="Tajne-Heslo1";static int nInst;static long nRtu,nUpd,nReq,nOk,nReset,nChanged;
static S state();static S state(){S s((char*)g_ee,4096);s.append((char*)Mb.MbData,2*OUTREGS);return s;}
static void go(int n){while(n--){g_ms+=1;try{loop();}catch(int e){if(e==2)nInst++;nReset++;RST;setup();}}}
static std::deque<S> hist;static uint64_t HASHV=1469598103934665603ull;static void hv(const S&x){for(unsigned char c:x)HASHV=(HASHV^c)*1099511628211ull;}static S http(const S&r){hist.push_back(r);if(hist.size()>9)hist.pop_front();g_out80.clear();g_tcp[0]=r;g_open[0]=1;
#ifdef LED
 for(int i=0;i<3000&&g_open[0];i++){g_ms-=1;go(1);}g_open[0]=0;g_tcp[0].clear();g_buf.clear();go(1);g_ms+=150;go(60); // reply in steps, then actions after the reply and texts saved byte by byte
#else
 go(2);g_open[0]=0;g_tcp[0].clear();
#endif
 hv(g_out80);hv(state());if(getenv("DUMP"))printf("R|%s|%016llx %zu\n",r.substr(0,70).c_str(),(unsigned long long)HASHV,g_out80.size());return g_out80;}
#include <iostream>
int main(int c,char**v){long N=atol(v[1]);rs+=atol(v[2])*7919;memset(g_ee,0xff,4096);for(int i=0;i<100;i++)g_din[i]=1;for(int i=0;i<4;i++)g_din[dipSwitchPins[i]]=!((ADDR>>i)&1);g_din[dipSwitchPins[4]]=0;resetFunc=rh;
 g_ow[62].push_back({0x28,1,2,3,4,5,6,0});try{setup();}catch(int){setup();}go(5);
 http("GET /password HTTP/1.1\r\nX-Railduino: 1\r\nX-New: "+b64(pw)+"\r\n\r\n");
 S good="Authorization: Basic "+b64("admin:"+pw)+"\r\n",own="X-Railduino: 1\r\n";
 if(http("GET /status HTTP/1.1\r\n\r\n").substr(9,3)!="401"){puts("password not set");return 1;}
 for(long i=0;i<N;i++){int k=R(10);
  if(!R(20)){S l=R(3)?cmd():R(2)?mut(cmd()):rnd(R(200),R(2));for(char&c:l)if(c=='\n'||c=='\r')c=' ';g_ser3=l+(R(4)?"\n":"");hist.push_back("RS485 "+l);go(40);g_ser3.clear();} // whole message is processed before the next step
  if(!R(12)){ // Modbus RTU on RS485: mostly a valid checksum, addresses and counts also outside of the registers
   S m;m+=(char)(R(9)?ADDR:0);m+=(char)(R(9)?(R(2)?3:R(2)?6:16):R(256));uint16_t a=R(3)?R(OUTREGS+4):R(65536),q=R(3)?R(40):R(3)?R(300):R(65536);m+=(char)(a>>8);m+=(char)a;m+=(char)(q>>8);m+=(char)q;if(m[1]==16){int l=R(4)?q*2&255:R(60);m+=(char)l;m+=rnd(l,0);}
   uint16_t c=0xFFFF;for(unsigned char b:m){c^=b;for(int j=0;j<8;j++)c=c&1?c>>1^0xA001:c>>1;}m+=(char)c;m+=(char)(c>>8);if(!R(6))m=mut(m);
   g_ser3=m;modbus_configure(&Serial3,19200,0,ADDR,60,RTU_SIZE,Mb.MbData);modbus_update();g_ser3.clear();nRtu++;hv(state());}
  if(k<3){g_in.push_back(R(3)?cmd():R(2)?mut(cmd()):rnd(R(1400),R(2)));hist.push_back("UDP "+g_in.back());g_udpfrom=IPAddress(192,168,50,R(3)?10:R(255));go(1);}
  else if(k==3){S m;m+=(char)R(256);m+=(char)R(256);m+=S(2,0);int l=R(2)?6:R(300);m+=(char)(l>>8);m+=(char)l;m+=(char)R(2);m+=(char)(R(6)?ch({"\1","\2","\3","\4","\5","\6","\x0f","\x10"})[0]:R(256));m+=(char)(R(5)?0:R(256));m+=(char)R(256);m+=(char)(R(5)?0:R(256));m+=(char)R(256);m+=rnd(R(280),0);g_tcp[1]=m;g_open[1]=1;go(1);g_open[1]=0;g_tcp[1].clear();}
  else{ // HTTP
   bool auth=R(2),hdr=R(3);S w="Authorization: Basic "+b64("admin:"+rnd(R(40),R(2)))+"\r\n";S extra;int e=R(4);while(e--)extra+=R(3)?rnd(R(200),1)+"\r\n":ch({"X-Old: ","X-New: ","X-Railduino: ","Authorization: Basic "})+(R(2)?b64(rnd(R(60),R(2))):rnd(R(150),R(2)))+"\r\n";
   S p=path();if(auth&&p=="/password"&&R(50))p="/status";
   bool m=!R(3);S r=S(p.find("/update?")==S::npos?"GET ":"POST ")+p+" HTTP/1.1\r\n"+(auth?good:R(2)?w:S(""))+(hdr?own:S(""))+extra+"\r\n"+(p.find("/update?")==S::npos?S(""):rnd(R(2100),0));
   if(!auth){ // nothing may change without a valid password
     if(m)r=mut(r);if(r.find(b64("admin:"+pw))!=S::npos)continue;
     g_in.clear();go(3);bool pz=debug.paused();S a=state();long rr=nReset;S o=http(r);nReq++;if((!pz||debug.paused())&&state()!=a||nReset!=rr){printf("pause %d>%d gin %zu\n",pz,debug.paused(),g_in.size());for(auto&h:hist)printf("H %s\n",h.substr(0,150).c_str());printf("CHANGED WITHOUT PASSWORD step %ld resets %ld: %s\n-> %s\n",i,nReset-rr,r.substr(0,60).c_str(),o.substr(0,60).c_str());S b=state();for(size_t q=0;q<a.size();q++)if(a[q]!=b[q])printf("%zu: %d>%d\n",q,(uint8_t)a[q],(uint8_t)b[q]);return 2;}
     if(o.size()>12&&o.substr(9,3)!="401"&&o.substr(9,3)!="429"&&o.find("before the login.")==S::npos){printf("ANSWER WITHOUT PASSWORD: %s\n%s\n",r.c_str(),o.substr(0,200).c_str());return 2;}
   }else{ if(m)r=mut(r);S rl=r;for(char&c:rl)c=tolower((unsigned char)c);bool has=rl.find("x-railduino")!=S::npos; /* header names are case-insensitive */g_in.clear();go(3);bool pz=debug.paused();S a=state();long rr=nReset;S o=http(r);nReq++;if(o.substr(0,12)=="HTTP/1.1 200")nOk++;
     bool chg=state()!=a||nReset!=rr;nChanged+=chg;if(chg&&!has&&(!pz||debug.paused()||nReset!=rr)){ /* the end of a pause carries out the waiting commands */ printf("CHANGED WITHOUT HEADER: %s\n",r.c_str());return 2;}
     if(p=="/status"&&!m&&o.substr(0,12)=="HTTP/1.1 200"&&getenv("JSON")&&!R(20))std::cout<<"J|"<<o.substr(o.find("{"))<<"\n";}
   // the password may have been changed by a valid request
   if(http("GET /health HTTP/1.1\r\n"+good+"\r\n").substr(9,3)=="401"){memset(g_ee+3000,0xff,64);security.begin(3000);http("GET /password HTTP/1.1\r\nX-Railduino: 1\r\nX-New: "+b64(pw)+"\r\n\r\n");}
   if(http("GET /health HTTP/1.1\r\n"+good+"\r\n").substr(9,3)=="429")g_ms+=31000;
  }
  if(!R(300)){ // complete update: only a correct firmware may be installed
   S f=rnd(10000+R(60000),0),m=firmwareMarker;bool good_=R(2);if(good_)f.replace(f.size()/2,m.size(),m);uint32_t c=0xFFFFFFFF;for(unsigned char b:f){c^=b;for(int i=0;i<8;i++)c=c&1?c>>1^0xEDB88320:c>>1;}c=~c;bool crcOk=R(3);if(!crcOk)c^=1u<<R(32);
   char q[200];auto P=[&](const char*x,const S&b){return http(S("POST ")+x+" HTTP/1.1\r\n"+good+own+"\r\n"+b).substr(9,3);};
   snprintf(q,200,"/update?begin=%zu&crc=%x&force=1",f.size(),(unsigned)c);S a=P(q,"");for(size_t p=0;a=="200"&&p<f.size();p+=2048){snprintf(q,200,"/update?part=%zu",p);a=P(q,f.substr(p,2048));}
   nInst=0;try{P("/update?finish=1","");}catch(int){}if((nInst>0)!=(a=="200"&&good_&&crcOk)){printf("UPDATE: parts %s installed %d, marker %d, crc %d\n",a.c_str(),nInst,good_,crcOk);return 2;}nUpd++;
  }
  if(!R(400))g_ms+=R(4000000);if(!R(500))g_ser=R(2)?rnd(R(100),1)+"\n":"x\n";
 }
 printf("hash %016llx\n",(unsigned long long)HASHV);printf("OK rtu=%ld steps=%ld http=%ld ok=%ld changes=%ld restarts=%ld updates=%ld\n",nRtu,N,nReq,nOk,nChanged,nReset,nUpd);}
