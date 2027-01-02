// Copyright (C) 2026-2027  Ondřej Hala
// SPDX-License-Identifier: GPL-3.0-or-later
#include <stdio.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>

#include <stdlib.h>
#include <string.h>
#include "sim_avr.h"
#include "sim_elf.h"
#include "sim_hex.h"
#include "sim_irq.h"
#include "avr_ioport.h"
#include "avr_spi.h"
#include "avr_uart.h"
#include "avr_eeprom.h"
#include "avr_adc.h"
static avr_t*A; typedef unsigned char u8;
static double ms(){return A->cycle/16000.0;}
static const char inm[24][3]={"C3","C5","C7","A6","A4","A2","A0","A3","A1","D0","D1","D2","C1","D7","G1","L7","L5","L3","L1","K7","K6","K5","K4","K3"};
static const char rel[12][3]={"C0","C2","C4","C6","A7","A5","G2","G0","L6","L4","L2","L0"};
static const char lss[4][3]={"H6","B5","B6","D3"};
static avr_irq_t*pinirq(const char*p){return avr_io_getirq(A,AVR_IOCTL_IOPORT_GETIRQ(p[0]),p[1]-'0');}
static int quiet;static void out(avr_irq_t*i,uint32_t v,void*n){static int last[64];static int init;if(!init){memset(last,-1,sizeof last);init=1;}
  static char names[64][8];static int nn;int k;for(k=0;k<nn;k++)if(!strcmp(names[k],n))break;if(k==nn)strcpy(names[nn++],n);
  if(last[k]!=(int)v){ if(!quiet&&!(last[k]==-1&&v==0))printf("%9.1f  PIN %s=%d\n",ms(),(char*)n,v);last[k]=v;}}
/* W5500 */
static u8 com[256],sr[8][256],tx[8][2048],rx[8][2048];static uint16_t rxw[8],rxc[8],txc[8];
static int quiet=0;static int cs=1,fp;static u8 h[3];static uint16_t ad;static double dhcpfrom=0;static int ping=1;
static u8 cap[200000];static int capn;static double hstart;static int httpsock=-1;static long sends;
static uint16_t g16(u8*p){return p[0]<<8|p[1];}static void s16(u8*p,uint16_t v){p[0]=v>>8;p[1]=v;}
static void push(int s,const u8*d,int n){for(int i=0;i<n;i++)rx[s][rxw[s]++&2047]=d[i];}
static void udpin(int s,u8*ip,int port,const u8*d,int n){if((uint16_t)(rxw[s]-rxc[s])+8+n>2048&&!getenv("OVERWRITE"))return;u8 H[8]={ip[0],ip[1],ip[2],ip[3],port>>8,port,n>>8,n};push(s,H,8);push(s,d,n);}
static u8 CIP[4]={192,168,50,10};static u8 GW[4]={192,168,50,1},ME[4]={192,168,50,21};
static void dhcp(int s,u8*d,int n){u8 r[300]={2,1,6,0};memcpy(r+4,d+4,4);memcpy(r+16,ME,4);memcpy(r+20,GW,4);memcpy(r+28,d+28,16);
 r[236]=0x63;r[237]=0x82;r[238]=0x53;r[239]=0x63;int t=0;for(int i=240;i<n&&d[i]!=255;){if(d[i]==0){i++;continue;}if(d[i]==53)t=d[i+2];i+=2+d[i+1];}
 u8 o[]={53,1,t==1?2:5,54,4,192,168,50,1,51,4,0,0,14,16,1,4,255,255,255,0,3,4,192,168,50,1,6,4,192,168,50,1,255};memcpy(r+240,o,sizeof o);
 if(!quiet)printf("%9.1f  DHCP msg %d %s\n",ms(),t,ms()>=dhcpfrom?"answered":"ignored");if(ms()>=dhcpfrom)udpin(s,GW,67,r,240+sizeof o);}
static u8 rt[2];static int vanish=-1;static double vanT[8];static int bridge=0,bfd[8]={-1,-1,-1,-1,-1,-1,-1,-1},lfd=-1;static long httpDone=0;static char httpLast[64];static u8 sh[8][2];static void cmd(int s,u8 c){u8*r=sr[s];
 if(c==1){r[3]=(r[0]&15)==1?0x13:(r[0]&15)==2?0x22:0x32;rxw[s]=rxc[s]=txc[s]=0;s16(sh[s],0);s16(r+0x24,0);s16(r+0x28,0);}
 else if(c==2)r[3]=0x14;else if(c==8){if(bfd[s]>=0){close(bfd[s]);bfd[s]=-1;}if(s==httpsock&&quiet){httpDone++;cap[capn]=0;strncpy(httpLast,(char*)cap,40);httpsock=-1;}if(s==httpsock){printf("%9.1f  HTTP done %d bytes, %ld sends, %.0f ms\n",ms(),capn,sends,ms()-hstart);static int hn;char fnm[40];sprintf(fnm,"http%02d.out",hn++);{cap[capn]=0;char*b=strstr((char*)cap,"\r\n\r\n");printf("            <- %.40s | %.150s\n",strtok(strdup((char*)cap),"\r\n"),b?b+4:"");}FILE*f=fopen(fnm,"w");fwrite(cap,1,capn,f);fclose(f);httpsock=-1;}r[3]=0;}
 else if(c==0x10){if(bfd[s]>=0){close(bfd[s]);bfd[s]=-1;}if(s==httpsock)httpsock=-1;r[3]=0;}else if(c==0x40)rxc[s]=g16(r+0x28);
 else if(c==0x20&&s==vanish&&(r[0]&15)==1){double t=0,rt0=g16(com+0x19)/10.0;for(int k=0;k<=com[0x1b];k++)t+=rt0*(1<<k)>6553.5?6553.5:rt0*(1<<k);vanT[s]=ms()+t;if(!quiet)printf("%9.1f  lost data, RTR=%d RCR=%d, close in %.0f ms\n",ms(),g16(com+0x19),com[0x1b],t);}
 else if(c==0x20){uint16_t w=g16(sh[s]);int n=(uint16_t)(w-txc[s]);u8 b[2048];for(int i=0;i<n;i++)b[i]=tx[s][(txc[s]+i)&2047];txc[s]=w;r[2]|=0x10;
  if((r[0]&15)==1&&bfd[s]>=0){fcntl(bfd[s],F_SETFL,0);write(bfd[s],b,n);fcntl(bfd[s],F_SETFL,O_NONBLOCK);}
  else if((r[0]&15)==1){if(n<60&&(httpsock<0||s!=httpsock)&&capn<2000){printf("%9.1f  TCP TX ",ms());for(int i=0;i<n;i++)printf("%02x ",b[i]);puts("");}memcpy(cap+capn,b,n);if(capn<190000)capn+=n;sends++;}
  else if((r[0]&15)==3){if(ping){b[0]=0;u8 H[6]={192,168,50,1,0,n};push(s,H,6);push(s,b,n);}else r[2]|=0;}
  else if(g16(r+0x10)==67)dhcp(s,b,n);
  else{if(!quiet)printf("%9.1f  TX src=%d.%d.%d.%d dst=%d.%d.%d.%d:%d len=%d '",ms(),com[15],com[16],com[17],com[18],r[12],r[13],r[14],r[15],g16(r+0x10),n);for(int i=0;i<n;i++)if(!quiet)b[i]>=32&&b[i]<127?putchar(b[i]):printf("\\x%02x",b[i]);if(!quiet)puts("'");}}
}
static char usbs[100];static int usbp=-1;static double usbt;
static u8 *mem(int wr){int b=h[2]>>3;if(b==0)return com+(ad&255);int s=b>>2,k=b&3;
 if(k==1){u8*r=sr[s];int a_=ad&255;if(a_==0x24||a_==0x25){if(wr)return sh[s]+(a_&1);s16(rt,txc[s]);return rt+(a_&1);}if(!wr){if(vanish==s&&vanT[s]&&ms()>vanT[s]){r[3]=0;r[2]|=8;vanT[s]=0;vanish=-1;if(!quiet)printf("%9.1f  socket %d closed by timeout\n",ms(),s);if(s==httpsock)httpsock=-1;}s16(r+0x20,2048);s16(r+0x26,rxw[s]-rxc[s]);r[1]=0;}return r+(ad&255);}
 return k==2?tx[s]+(ad&2047):rx[s]+(ad&2047);}
static void spi(avr_irq_t*i,uint32_t v,void*p){u8 o=0;if(!cs){if(fp<3){h[fp]=v;o=fp+1;if(fp==2)ad=h[0]<<8|h[1];}
  else{int wr=h[2]>>2&1;u8*m=mem(wr);if(wr){int b=h[2]>>3;if(b==0&&ad==0&&(v&0x80)){memset(sr,0,sizeof sr);memset(com,0,64);com[0x39]=4,com[0x19]=7,com[0x1a]=0xd0,com[0x1b]=8;}
     else if(b==0&&ad==0x39);else if((b&3)==1&&(ad&255)==1)cmd(b>>2,v);else if((b&3)==1&&(ad&255)==2)*m&=~v;else *m=v;}else o=*m;ad++;}fp++;}
  avr_raise_irq(avr_io_getirq(A,AVR_IOCTL_SPI_GETIRQ(0),SPI_IRQ_INPUT),o);}
static void csn(avr_irq_t*i,uint32_t v,void*p){cs=v;if(!v)fp=0;}
static char ub[256];static int un;static void ser(avr_irq_t*i,uint32_t v,void*p){if(v=='\n'){ub[un]=0;printf("%9.1f  RS485 '%s'\n",ms(),ub);un=0;}else if(v!='\r'&&un<250)ub[un++]=v;}
static void ser0(avr_irq_t*i,uint32_t v,void*p){static char b[256];static int n;if(v=='\n'){b[n]=0;printf("%9.1f  USB '%s'\n",ms(),b);n=0;}else if(v!='\r'&&n<250)b[n++]=v;}
#include <signal.h>
/* Kolikrát se zapsal který bajt EEPROM, na konci se vypíše */
static avr_io_write_t eeW;static void*eeP;static long eeN[4096];
static void eecr(avr_t*a,avr_io_addr_t d,uint8_t v,void*p){if((a->data[0x3f]&6)==4&&v&2)eeN[(a->data[0x41]|a->data[0x42]<<8)&4095]++;eeW(a,d,v,eeP);}
int main(int c,char**v){ /* h fw addr endms eepfile|- loopaddr script [oldeth] */
 signal(SIGPIPE,SIG_IGN);setvbuf(stdout,0,_IOLBF,0);int addr=atoi(v[2]);double end=atof(v[3]);unsigned la=strtoul(v[5],0,16);
 A=avr_make_mcu_by_name("atmega2560");avr_init(A);A->frequency=16000000;A->log=0;
 elf_firmware_t f={0};if(strstr(v[1],".bin")){FILE*q=fopen(v[1],"r");fread(A->flash,1,262144,q);A->codeend=A->flashend;A->pc=A->reset_pc=0x3e000;}else if(strstr(v[1],".hex")){uint32_t dz,st;u8*d=read_ihex_file(v[1],&dz,&st);memcpy(A->flash+st,d,dz);A->codeend=A->flashend;A->pc=0;}else{elf_read_firmware(v[1],&f);avr_load_firmware(A,&f);A->frequency=16000000;}
 A->avcc=A->aref=A->vcc=5000;
 u8 ee[4096];memset(ee,255,4096);FILE*e=strcmp(v[4],"-")?fopen(v[4],"r"):0;if(e){fread(ee,1,4096,e);fclose(e);}
 avr_eeprom_desc_t ed={ee,0,4096};avr_ioctl(A,AVR_IOCTL_EEPROM_SET,&ed);eeW=A->io[0x3f-0x20].w.c;eeP=A->io[0x3f-0x20].w.param;A->io[0x3f-0x20].w.c=eecr;
 uint32_t fl=0;for(char*q="03";*q;q++){avr_ioctl(A,AVR_IOCTL_UART_GET_FLAGS(*q),&fl);fl&=~AVR_UART_FLAG_STDIO;avr_ioctl(A,AVR_IOCTL_UART_SET_FLAGS(*q),&fl);}
 avr_irq_register_notify(avr_io_getirq(A,AVR_IOCTL_UART_GETIRQ('3'),UART_IRQ_OUTPUT),ser,0);
 avr_irq_register_notify(avr_io_getirq(A,AVR_IOCTL_UART_GETIRQ('0'),UART_IRQ_OUTPUT),ser0,0);
 avr_irq_register_notify(avr_io_getirq(A,AVR_IOCTL_SPI_GETIRQ(0),SPI_IRQ_OUTPUT),spi,0);
 avr_irq_register_notify(pinirq("B4"),csn,0);com[0x39]=4,com[0x19]=7,com[0x1a]=0xd0,com[0x1b]=8;
 static char nm[20][8];for(int i=0;i<12;i++){sprintf(nm[i],"ro%d",i+1);avr_irq_register_notify(pinirq(rel[i]),out,nm[i]);}
 for(int i=0;i<4;i++){sprintf(nm[12+i],"lo%d",i+1);avr_irq_register_notify(pinirq(lss[i]),out,nm[12+i]);}
 int di[24];for(int i=0;i<24;i++)di[i]=1;
 struct{double t;char k[8];char a[420];}ev[400];int ne=0,ie=0;FILE*s=fopen(v[6],"r");char ln[500];
 while(s&&fgets(ln,500,s)){ln[strcspn(ln,"\n")]=0;if(sscanf(ln,"%lf %7s %419[^\n]",&ev[ne].t,ev[ne].k,ev[ne].a)>=2)ne++;}
 for(int i=0;i<ne;i++){if(!strcmp(ev[i].k,"dhcp"))dhcpfrom=atof(ev[i].a);if(!strcmp(ev[i].k,"noping"))ping=0;}
 #define EXT(p,val) avr_raise_irq(pinirq(p),val)
 for(int i=0;i<24;i++)EXT(inm[i],1);EXT("F3",!(addr&1));EXT("F2",!(addr>>1&1));EXT("F1",!(addr>>2&1));EXT("F0",!(addr>>3&1));EXT("F4",0);EXT("F5",1);EXT("K0",1);
 double last=0,mx=0;long loops=0;unsigned sp=0x21ff,hp=0;double wd=ms();
 unsigned hb=0;avr_flashaddr_t pp=0;
 if(c>8){bridge=atoi(v[8]);lfd=socket(AF_INET,SOCK_STREAM,0);int one=1;setsockopt(lfd,SOL_SOCKET,SO_REUSEADDR,&one,4);struct sockaddr_in sa={0};sa.sin_family=AF_INET;sa.sin_port=htons(bridge);sa.sin_addr.s_addr=htonl(0x7f000001);bind(lfd,(void*)&sa,sizeof sa);listen(lfd,20);fcntl(lfd,F_SETFL,O_NONBLOCK);}
 unsigned bt=0;

 int soak=getenv("SOAK")?atoi(getenv("SOAK")):0; quiet=soak; unsigned aMb=0,aMil=0,aBrk=0,aFlp=0,aHs=0;int led=0;
 if(soak){sscanf(getenv("SYM"),"%x %x %x %x %x",&aMb,&aMil,&aBrk,&aFlp,&aHs);led=atoi(getenv("LED"));srand(soak);}
 double jumped=0,nextEv=4000,nextRep=0,httpT=0;long nUdp=0,nBad=0,nHttp=0,nJump=0,nVan=0,nMis=0,nTo=0,nReset=0,nCmp=0,nHttpBad=0,nSet=0,nLost=0;int model[128]={0},shad[128]={0},regsN=led?102:13,paused=0,filter=0,phase=0,first=1,mbn=0;char expct[8]="";double phT=0,quietT=0;
 #define RD16(a) (A->data[a]|A->data[(a)+1]<<8)
 #define RD32(a) ((uint32_t)RD16(a)|(uint32_t)RD16((a)+2)<<16)
 #define WR32(a,v) do{uint32_t z=(v);for(int q=0;q<4;q++)A->data[(a)+q]=z>>8*q;}while(0)
 if(led)for(int i=0;i<16;i++)model[i*5+3]=255;
 const char*AU="Authorization: Basic YWRtaW46VGFqbmUtSGVzbG8gMQ==";
 double t00=getenv("T0")?atof(getenv("T0")):0;
 const char*E_JUMPS=getenv("JUMPS");double nextJ=5000;const char*E_OVERWRITE=getenv("OVERWRITE");const char*E_TRACE=getenv("TRACE");
 while(ms()<end){
  // JUMPS=1: čas poskočí každou půlvteřinu až o 4 hodiny, za minutu tak projde několik dní
  if(E_JUMPS&&!first&&!paused&&httpsock<0&&ms()>nextJ&&A->sreg[7]){nextJ=ms()+500;uint32_t j=1000+rand()%14400000;WR32(aMil,RD32(aMil)+j);jumped+=j;nJump++;}
  if(soak&&ms()>nextEv){
   if(first){first=0;if(t00>0&&A->sreg[7]){WR32(aMil,(uint32_t)t00);}else if(t00>0)first=1;}
   nextEv=ms()+15+rand()%60; int busy=httpsock>=0;
   if(busy&&ms()-httpT>9000){nTo++;printf("%9.1f  !!! HTTP without end\n",ms());httpsock=-1;busy=0;}
   if(httpDone){ if(expct[0]&&strncmp(httpLast+9,expct,3)&&!(!strcmp(expct,"401")&&!strncmp(httpLast+9,"429",3))){nHttpBad++;printf("%9.1f  !!! HTTP answer %.30s expected %s\n",ms(),httpLast,expct);} httpDone=0;expct[0]=0;}
   int sq=-1;for(int q=0;q<8;q++)if(sr[q][3]==0x22&&g16(sr[q]+4)==44444)sq=q; static double emptyT=0;if(sq<0||rxw[sq]!=rxc[sq])emptyT=ms(); if(!busy&&ms()-quietT>250&&ms()-emptyT>60){nCmp++; // compare registers with the model
     int bad=0;for(int i=0;i<regsN;i++)if((!led||1)&&RD16(aMb+2*i)!=model[i]&&!(!led&&i==2)){if(!bad)printf("%9.1f  !!! register %d is %d, expected %d (paused %d, dhcp %d ping %d)\n",ms(),i,RD16(aMb+2*i),model[i],paused,ms()>=dhcpfrom,ping);bad=1;model[i]=RD16(aMb+2*i);}
     nMis+=bad;quietT=ms()+400; }
   int e=rand()%100; char u[200],rq[600]; u[0]=0; int s80=-1,sud=-1; for(int q=0;q<8;q++){if(sr[q][3]==0x14&&g16(sr[q]+4)==80)s80=q; if(sr[q][3]==0x22&&g16(sr[q]+4)==44444)sud=q;}
   u8 mi[4]={192,168,50,10},st_[4]={192,168,50,66};
   #define HTTP(ex,...) do{if(s80>=0){sprintf(rq,__VA_ARGS__);sr[s80][3]=0x17;push(s80,(u8*)rq,strlen(rq));httpsock=s80;capn=0;sends=0;httpT=ms();strcpy(expct,ex);nHttp++;quietT=ms();}}while(0)
   if(phase==0){HTTP("200","GET /password HTTP/1.1\r\nX-Railduino: 1\r\nX-New: VGFqbmUtSGVzbG8gMQ==\r\n\r\n");phase=1;nextEv=ms()+900;}
   else if(e<48){ if(sud>=0&&(uint16_t)(rxw[sud]-rxc[sud])>1980&&!E_OVERWRITE)sud=-1; // valid command
     int n,v,idx=-1; char name[20]="rail1"; sprintf(name,"rail%d",addr); int from=(filter&&rand()%10==0);
     if(!led){int k=rand()%4;if(k<2){n=rand()%12;v=rand()&1;sprintf(u,"%s ro%d %s",name,n+1,v?"on":"off");}else if(k==2){n=rand()%4;int hs=rand()&1;v=rand()%256;if(v==1)v=2;int w=rand()%3;if(!hs&&n==3&&w==2)w=0;if(w==0)v=255;if(w==1)v=0;sprintf(u,w==0?"%s %co%d on":w==1?"%s %co%d off":"%s %co%d_pwm %d",name,hs?'h':'l',n+1,v);idx=3+(hs?0:4)+n;}else{n=rand()%2;v=rand()%256;sprintf(u,rand()&1?"%s ao%d %d":"%s ao%d %d.7",name,n+1,v);idx=11+n;}
       int*m=paused?shad:model; if(sud>=0&&!from){if(k<2){int rg=n<8?0:1,b=n&7;m[rg]=(m[rg]&~(1<<b))|v<<b;}else m[idx]=v;}}
     else{int k=rand()%4;int*m=paused?shad:model;int ok=sud>=0&&!from;n=rand()%16;if(k==0){int r=rand()%256,g=rand()%256,b=rand()%256;sprintf(u,"%s led%d rgb %ld",name,n+1,b*1000000L+g*1000L+r);if(ok){m[n*5]=r;m[n*5+1]=g;m[n*5+2]=b;}}
       else if(k==1){v=rand()%256;sprintf(u,"%s led%d dim %d",name,n+1,v);if(ok)m[n*5+3]=v;}else if(k==2){v=rand()%3?rand()%10000:0;sprintf(u,"%s led%d blk %d",name,n+1,v);if(ok)m[n*5+4]=v;}else{n=rand()%12;v=rand()%256;sprintf(u,"%s ao%d %d",name,n+1,v);if(ok)m[90+n]=v;}}
     if(sud>=0){{if(E_TRACE)printf("%9.1f  > %s%s sock %d rx %d ping %d paused %d filter %d\n",ms(),u,from?" (foreign)":"",sud,(uint16_t)(rxw[sud]-rxc[sud]),ping,paused,filter);udpin(sud,from?st_:mi,5000,(u8*)u,strlen(u));}nUdp++;quietT=ms();}else nLost++;
   }
   else if(e<60){ // garbage UDP
     int n=rand()%(rand()%8?60:900);u8 g[1000];for(int i=0;i<n;i++)g[i]=rand()%3?32+rand()%95:rand();if(rand()&1){char z[20];int l=sprintf(z,"rail%d ",addr);if(n>l+3){memcpy(g,z,l);g[l]='x';}}
     if(sud>=0&&n&&(uint16_t)(rxw[sud]-rxc[sud])<900){udpin(sud,mi,5000,g,n);nBad++;quietT=ms();}
   }
   else if(e<70&&!led){int n=rand()%24;avr_raise_irq(pinirq(inm[n]),rand()&1);}
   else if(e<90&&!busy){ int k=rand()%16;
     if(k<4)HTTP("200","GET /log?since=%d HTTP/1.1\r\nHost: x\r\n%s\r\nUser-Agent: Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/140.0.0.0 Safari/537.36\r\nAccept: */*\r\n\r\n",rand()%3000,AU);
     else if(k<6)HTTP("200","GET /status HTTP/1.1\r\n%s\r\n\r\n",AU);
     else if(k==6)HTTP("200","GET /health HTTP/1.1\r\n%s\r\n\r\n",AU);
     else if(k==7)HTTP("200","GET %s HTTP/1.1\r\n%s\r\n\r\n",rand()%3?"/debug":"/",AU);
     else if(k==8&&rand()%4==0)HTTP("","GET /status HTTP/1.1\r\nAuthorization: Basic YWRtaW46c3BhdG5lMTIz\r\n\r\n");
     else if(k==9)HTTP("401","GET /command?relay1=1&ao=1&val=9 HTTP/1.1\r\nX-Railduino: 1\r\n\r\n");
     else if(k==10)HTTP("403","GET /command?relay1=1&ao=1&val=9 HTTP/1.1\r\n%s\r\n\r\n",AU);
     else if(k==11){if(sud>=0&&s80>=0&&rxw[sud]==rxc[sud]){filter^=1;HTTP("200","GET /security?masterIP=%s HTTP/1.1\r\nX-Railduino: 1\r\n%s\r\n\r\n",filter?"192.168.50.10":"",AU);nextEv=ms()+150;nSet++;}}
     else if(k==12){if(!paused&&sud>=0&&s80>=0&&rxw[sud]==rxc[sud]&&ms()-quietT>200){memcpy(shad,model,sizeof model);paused=1;HTTP("200","GET /pause?min=60 HTTP/1.1\r\nX-Railduino: 1\r\n%s\r\n\r\n",AU);nextEv=ms()+150;}else if(paused&&s80>=0&&sud>=0&&rxw[sud]==rxc[sud]&&ms()-quietT>200){memcpy(model,shad,sizeof model);paused=0;HTTP("200","GET /pause?min=0 HTTP/1.1\r\nX-Railduino: 1\r\n%s\r\n\r\n",AU);nextEv=ms()+150;}}
     else if(k==13){char g[500];int n=rand()%480;for(int i=0;i<n;i++)g[i]=rand()%4?32+rand()%95:rand();g[n]=0;if(s80>=0){sr[s80][3]=0x17;push(s80,(u8*)g,n);httpsock=s80;capn=0;httpT=ms();expct[0]=0;nHttp++;}}
     else if(k==14){ if(s80>=0&&rand()%3==0){HTTP("","GET %s HTTP/1.1\r\n%s\r\n\r\n",rand()&1?"/":"/debug",AU);vanish=s80;nVan++;nextEv=ms()+3500;}}
     else HTTP("400",led?"GET /command?led=%d&rgb=zz HTTP/1.1\r\nX-Railduino: 1\r\n%s\r\n\r\n":"GET /pause?min=%d HTTP/1.1\r\nX-Railduino: 1\r\n%s\r\n\r\n",led?rand()%40:61+rand()%100000,AU);
   }
   else if(e<97&&!busy&&A->sreg[7]){ // time runs faster
     uint32_t j=1000+rand()%(paused?1500:rand()%2?60000:14400000);WR32(aMil,RD32(aMil)+j);jumped+=j;nJump++; }
   else if(e==97&&!busy){ping=!ping;}
   else if(e==98){dhcpfrom=dhcpfrom>ms()?0:ms()+rand()%8000;}
   if(ms()>nextRep){nextRep=ms()+end/60;unsigned hf=0,hb_=0,big=0;for(unsigned f=RD16(aFlp);f&&hb_<200;f=RD16(f+2)){hf+=RD16(f)+2;hb_++;if(RD16(f)>big)big=RD16(f);}
     printf("%9.0f days=%.2f heap=%d holes=%d/%d biggest=%d minSP=%04x stackGap=%d | udp %ld bad %ld http %ld vanish %ld jumps %ld lost %ld | compared %ld | errors: reg %ld http %ld noend %ld reset %ld\n",ms(),(ms()+jumped)/864e5,RD16(aBrk)?RD16(aBrk)-aHs:0,hf,hb_,big,sp,sp-(RD16(aBrk)?RD16(aBrk):aHs),nUdp,nBad,nHttp,nVan,nJump,nLost,nCmp,nMis,nHttpBad,nTo,nReset);}
  }
  if(bridge&&(++bt&4095)==0){int q;for(q=0;q<8;q++)if(sr[q][3]==0x14&&g16(sr[q]+4)==80)break;if(q<8){int f=accept(lfd,0,0);if(f>=0){bfd[q]=f;fcntl(f,F_SETFL,O_NONBLOCK);sr[q][3]=0x17;u8 pc[4]={192,168,50,50};memcpy(sr[q]+0x0c,pc,4);}}
   for(q=0;q<8;q++)if(bfd[q]>=0&&(uint16_t)(rxw[q]-rxc[q])<1000){u8 d[1000];int n=read(bfd[q],d,1000);if(n>0)push(q,d,n);else if(n==0&&sr[q][3]==0x17)sr[q][3]=0x1c;}}
  while(ie<ne&&ev[ie].t<=ms()){char*a=ev[ie].a,*k=ev[ie].k;int n,x;
   if(!strcmp(k,"di")){sscanf(a,"%d %d",&n,&x);EXT(inm[n-1],!x);}
   else if(!strcmp(k,"udp")){for(int q=0;q<8;q++)if(sr[q][3]==0x22&&g16(sr[q]+4)==44444){u8 mi[4]={192,168,50,10};memcpy(mi,CIP,4);udpin(q,mi,5000,(u8*)a,strlen(a));printf("%9.1f  RX '%s'\n",ms(),a);break;}else if(q==7)printf("%9.1f  RX LOST (no socket) '%s'\n",ms(),a);}
   else if(!strcmp(k,"adc")){sscanf(a,"%d %d",&n,&x);avr_raise_irq(avr_io_getirq(A,AVR_IOCTL_ADC_GETIRQ,ADC_IRQ_ADC0+n),x);}
   else if(!strcmp(k,"mb")){for(int q=0;q<8;q++)if((sr[q][3]==0x14||sr[q][3]==0x17)&&g16(sr[q]+4)==502){sr[q][3]=0x17;memcpy(sr[q]+0x0c,CIP,4);u8 d[300];int n=0,o,x;while(sscanf(a,"%x%n",&x,&o)==1){d[n++]=x;a+=o;}push(q,d,n);printf("%9.1f  MB RX %d bytes sock %d\n",ms(),n,q);break;}}
   else if(!strcmp(k,"from")){int q[4];sscanf(a,"%d.%d.%d.%d",q,q+1,q+2,q+3);for(int z=0;z<4;z++)CIP[z]=q[z];}
   else if(!strcmp(k,"vanish")){for(int q=0;q<8;q++)if(q==httpsock)vanish=q;printf("%9.1f  client vanished (sock %d)\n",ms(),vanish);}
   else if(!strcmp(k,"usb")){usbp=0;strcpy(usbs,a);strcat(usbs,"\n");}
   else if(!strcmp(k,"req")){int q;for(q=0;q<8;q++)if(sr[q][3]==0x14&&g16(sr[q]+4)==80){sr[q][3]=0x17;memcpy(sr[q]+0x0c,CIP,4);char rq[900]="GET ",*w=rq+4,*z=a;int first=1;for(;*z;z++){if(*z=='|'){w+=sprintf(w,first?" HTTP/1.1\r\nHost: x\r\n":"\r\n");first=0;}else *w++=*z;}w+=sprintf(w,first?" HTTP/1.1\r\n\r\n":"\r\n\r\n");push(q,(u8*)rq,w-rq);httpsock=q;capn=0;sends=0;hstart=ms();printf("%9.1f  REQ %s\n",ms(),a);break;}if(q==8)printf("%9.1f  no LISTEN 80 socket\n",ms());}
   else if(!strcmp(k,"http")){for(int q=0;q<8;q++)if(sr[q][3]==0x14){sr[q][3]=0x17;char rq[300];sprintf(rq,"GET %s HTTP/1.1\r\nHost: 192.168.50.21\r\n\r\n",a);push(q,(u8*)rq,strlen(rq));httpsock=q;capn=0;sends=0;hstart=ms();break;}else if(q==7)printf("%9.1f  no LISTEN socket\n",ms());}
   else if(!strcmp(k,"stat")){printf("%9.1f  pc=%x\n",ms(),A->pc);printf("%9.1f  STAT loops=%ld maxgap=%.1f ms minSP=0x%04x heapEnd=0x%04x ao1OCR=%d ao2OCR=%d\n",ms(),loops,mx,sp,hb,A->data[0x9c]|A->data[0x9d]<<8,A->data[0x9a]|A->data[0x9b]<<8);mx=0;loops=0;}
   ie++;}
  if(usbp>=0&&ms()>usbt+0.2){if(usbs[usbp]){avr_raise_irq(avr_io_getirq(A,AVR_IOCTL_UART_GETIRQ('0'),UART_IRQ_INPUT),(u8)usbs[usbp++]);usbt=ms();}else usbp=-1;}
  int st=avr_run(A);if(st==cpu_Done||st==cpu_Crashed){printf("%9.1f CRASH state %d pc=%x\n",ms(),st,A->pc);break;}
  if(A->pc==0&&pp&&pp<0x3e000){printf("%9.1f  RESET (pc=0 from %x)\n",ms(),pp);nReset++;phase=0;}
  pp=A->pc;
  if(A->pc==la){double t=ms();if(last&&t-last>mx)mx=t-last;last=t;loops++;}
  unsigned S=A->data[0x5d]|A->data[0x5e]<<8;if(S<sp&&S>0x200&&ms()>1)sp=S;
  if(c>7){unsigned b=strtoul(v[7],0,16);unsigned q=A->data[b]|A->data[b+1]<<8;if(q>hb&&q<0x2200)hb=q;}
 }
 avr_eeprom_desc_t g={0,0,4096};g.ee=ee;avr_ioctl(A,AVR_IOCTL_EEPROM_GET,&g);FILE*o=fopen("ee.out","w");fwrite(g.ee,1,4096,o);fclose(o);
 printf("EEPROM settings %ld days %.2f writes",nSet,(ms()+jumped)/864e5);for(int i=0;i<4096;i++)if(eeN[i])printf(" %d:%ld",i,eeN[i]);puts("");
 printf("%9.1f  END\n",ms());}
