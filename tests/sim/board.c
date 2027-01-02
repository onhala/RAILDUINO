#include <math.h>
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
static int w51=0;
#define getenv_nopin w51 // LED board drives the same pins as LED outputs all the time
static avr_t*A; typedef unsigned char u8;
static double ms(){return A->cycle/16000.0;}
static const char inm[24][3]={"C3","C5","C7","A6","A4","A2","A0","A3","A1","D0","D1","D2","C1","D7","G1","L7","L5","L3","L1","K7","K6","K5","K4","K3"};
static const char rel[12][3]={"C0","C2","C4","C6","A7","A5","G2","G0","L6","L4","L2","L0"};
static const char lss[4][3]={"H6","B5","B6","D3"};
static avr_irq_t*pinirq(const char*p){return avr_io_getirq(A,AVR_IOCTL_IOPORT_GETIRQ(p[0]),p[1]-'0');}
static void out(avr_irq_t*i,uint32_t v,void*n){static int last[64];static int init;if(!init){memset(last,-1,sizeof last);init=1;}
  static char names[64][8];static int nn;int k;for(k=0;k<nn;k++)if(!strcmp(names[k],n))break;if(k==nn)strcpy(names[nn++],n);
  if(last[k]!=(int)v){ if(!(last[k]==-1&&v==0)&&!getenv_nopin)printf("%9.1f  PIN %s=%d\n",ms(),(char*)n,v);last[k]=v;}}
/* W5500 */
static u8 com[256],sr[8][256],tx[8][2048],rx[8][2048];static uint16_t rxw[8],rxc[8],txc[8];
static int uout=-1,lan=1;static int cs=1,fp;static u8 h[3];static uint16_t ad;static double dhcpfrom=0;static int ping=1;
static u8 cap[200000];static int capn;static double hstart;static int httpsock=-1;static long sends;
static uint16_t g16(u8*p){return p[0]<<8|p[1];}static void s16(u8*p,uint16_t v){p[0]=v>>8;p[1]=v;}
static void push(int s,const u8*d,int n){for(int i=0;i<n;i++)rx[s][rxw[s]++&2047]=d[i];}
static void udpin(int s,u8*ip,int port,const u8*d,int n){u8 H[8]={ip[0],ip[1],ip[2],ip[3],port>>8,port,n>>8,n};push(s,H,8);push(s,d,n);}
static u8 CIP[4]={192,168,50,10};static u8 GW[4]={192,168,50,1},ME[4]={192,168,50,21};
static int dhcpBad=0; // 1 cut in the middle, 2 other transaction, 3 option longer than the packet, 4 refused, 5 sent twice
static void dhcp(int s,u8*d,int n){u8 r[300]={2,1,6,0};memcpy(r+4,d+4,4);memcpy(r+16,ME,4);memcpy(r+20,GW,4);memcpy(r+28,d+28,16);
 r[236]=0x63;r[237]=0x82;r[238]=0x53;r[239]=0x63;int t=0;for(int i=240;i<n&&d[i]!=255;){if(d[i]==0){i++;continue;}if(d[i]==53)t=d[i+2];i+=2+d[i+1];}
 u8 o[]={53,1,t==1?2:5,54,4,192,168,50,1,51,4,0,0,14,16,1,4,255,255,255,0,3,4,192,168,50,1,6,4,192,168,50,1,255};memcpy(r+240,o,sizeof o);
 printf("%9.1f  DHCP msg %d %s\n",ms(),t,(lan&&ms()>=dhcpfrom)?"answered":"ignored");if((lan&&ms()>=dhcpfrom)){int l=240+sizeof o;if(dhcpBad==1)l=250;if(dhcpBad==2)r[4]^=0x55;if(dhcpBad==3)r[244]=250;if(dhcpBad==6)for(int z=240;z<l;z++)r[z]=rand();if(dhcpBad==4&&t!=1)r[242]=6;udpin(s,GW,67,r,l);if(dhcpBad==5)udpin(s,GW,67,r,l);}}
static double blueT[64]={0},greenT[64]={0};static unsigned blueN=0,greenN=0;
static double lagA=0,lagB=0; // lag A B: every TCP packet is confirmed after A to B ms, as in a slow network with lost packets
static double txlag=0,pinglag=0,okT[8],pgT=0;static int pgS=-1,pgN,txn[8];static u8 pgB[64];static u8 rt[2];static int vanish=-1;static double vanT[8];static int bridge=0,bfd[8]={-1,-1,-1,-1,-1,-1,-1,-1},lfd=-1;static int quiet=0;static long httpDone=0;static char httpLast[64];static u8 sh[8][2];static void cmd(int s,u8 c){u8*r=sr[s];
 if(c==1){okT[s]=0;txn[s]=0;r[3]=(r[0]&15)==1?0x13:(r[0]&15)==2?0x22:0x32;rxw[s]=rxc[s]=txc[s]=0;s16(sh[s],0);s16(r+0x24,0);s16(r+0x28,0);}
 else if(c==2)r[3]=0x14;else if(c==8){if(bfd[s]>=0){close(bfd[s]);bfd[s]=-1;}if(s==httpsock&&quiet){httpDone++;cap[capn]=0;strncpy(httpLast,(char*)cap,40);httpsock=-1;}if(s==httpsock){printf("%9.1f  HTTP done %d bytes, %ld sends, %.0f ms\n",ms(),capn,sends,ms()-hstart);static int hn;char fnm[40];sprintf(fnm,"http%02d.out",hn++);{cap[capn]=0;char*b=strstr((char*)cap,"\r\n\r\n");printf("            <- %.40s | %.150s\n",strtok(strdup((char*)cap),"\r\n"),b?b+4:"");}FILE*f=fopen(fnm,"w");fwrite(cap,1,capn,f);fclose(f);httpsock=-1;}r[3]=0;}
 else if(c==0x10){if(bfd[s]>=0){close(bfd[s]);bfd[s]=-1;}if(s==httpsock)httpsock=-1;r[3]=0;}else if(c==0x40)rxc[s]=g16(r+0x28);
 else if(c==0x20&&s==vanish&&(r[0]&15)==1){int R_=w51?0x17:0x19,C_=w51?0x19:0x1b;double t=0,rt0=g16(com+R_)/10.0;for(int k=0;k<=com[C_];k++)t+=rt0*(1<<k)>6553.5?6553.5:rt0*(1<<k);vanT[s]=ms()+t;printf("%9.1f  lost data, RTR=%d RCR=%d, close in %.0f ms\n",ms(),g16(com+R_),com[C_],t);}
 else if(c==0x20){uint16_t w=g16(sh[s]);int n=(uint16_t)(w-txc[s]);u8 b[2048];for(int i=0;i<n;i++)b[i]=tx[s][(txc[s]+i)&2047];txc[s]=w;if(txlag){okT[s]=ms()+txlag+((r[0]&15)==1&&lagB>0?lagA+rand()%(int)(lagB-lagA+1):0);txn[s]=n;}else r[2]|=0x10;
  if((r[0]&15)==1&&bfd[s]>=0){fcntl(bfd[s],F_SETFL,0);write(bfd[s],b,n);fcntl(bfd[s],F_SETFL,O_NONBLOCK);}
  else if((r[0]&15)==1){if(n<60&&(httpsock<0||s!=httpsock)&&capn<2000){printf("%9.1f  TCP TX ",ms());for(int i=0;i<n;i++)printf("%02x ",b[i]);puts("");}memcpy(cap+capn,b,n);if(capn<190000)capn+=n;sends++;}
  else if((r[0]&15)==3){if(b[0]!=8||n!=12)printf("%9.1f  !!! wrong ping, %d bytes, type %d\n",ms(),n,b[0]);if(ping){b[0]=0;pgS=s;pgN=n;memcpy(pgB,b,n);pgT=ms()+pinglag;}else r[2]|=0;}
  else if(g16(r+0x10)==67)dhcp(s,b,n);
  else{if(uout>=0&&lan&&getenv("UDPOUT")){struct sockaddr_in q={0};q.sin_family=AF_INET;q.sin_addr.s_addr=htonl(0x7f000001);q.sin_port=htons(atoi(getenv("UDPOUT")));sendto(uout,b,n,0,(void*)&q,sizeof q);}printf("%9.1f  TX src=%d.%d.%d.%d dst=%d.%d.%d.%d:%d len=%d '",ms(),com[15],com[16],com[17],com[18],r[12],r[13],r[14],r[15],g16(r+0x10),n);for(int i=0;i<n;i++)b[i]>=32&&b[i]<127?putchar(b[i]):printf("\\x%02x",b[i]);puts("'");}}
}
static char usbs[100];static int usbp=-1;static double usbt;
static char rss[450];static int rsp=-1;static double rst_;
static u8 *mem(int wr){int b=h[2]>>3;if(b==0)return com+(ad&255);int s=b>>2,k=b&3;
 if(k==1){u8*r=sr[s];int a_=ad&255;if(a_==0x24||a_==0x25){if(wr)return sh[s]+(a_&1);s16(rt,txc[s]);return rt+(a_&1);}if(!wr&&(a_==0x22||a_==0x23)){s16(rt,txc[s]);return rt+(a_&1);}if(!wr){if(okT[s]&&ms()>=okT[s]){okT[s]=0;txn[s]=0;r[2]|=0x10;}if(pgS==s&&ms()>=pgT){pgS=-1;if((r[0]&15)==3&&r[3]==0x32){u8 H[6]={192,168,50,1,0,pgN};push(s,H,6);push(s,pgB,pgN);}}if(vanish==s&&vanT[s]&&ms()>vanT[s]){r[3]=0;r[2]|=8;vanT[s]=0;vanish=-1;if(!quiet)printf("%9.1f  socket %d closed by timeout\n",ms(),s);if(s==httpsock)httpsock=-1;}s16(r+0x20,2048-txn[s]);s16(r+0x26,rxw[s]-rxc[s]);r[1]=0;}return r+(ad&255);}
 return k==2?tx[s]+(ad&2047):rx[s]+(ad&2047);}
static u8 op51;static void access_(int wr,u8 v,u8*o);
// W5100: 4 bytes for every byte of data, 4 sockets, other addresses than W5500
static void spi51(u8 v,u8*o){if(fp==0)op51=v;else if(fp==1)ad=v<<8;else if(fp==2)ad|=v;else if(fp==3&&(op51==0xf0||op51==0x0f)){unsigned a=ad;
  if(a<0x400)h[2]=0;else if(a<0x800){h[2]=((a-0x400)>>8<<2|1)<<3;ad=a&255;}else if(a>=0x4000&&a<0x6000){h[2]=((a-0x4000)>>11<<2|2)<<3;ad=a&2047;}else if(a>=0x6000&&a<0x8000){h[2]=((a-0x6000)>>11<<2|3)<<3;ad=a&2047;}else return;
  if((h[2]>>3)==0&&ad==0x39){*o=0;return;}access_(op51==0xf0,v,o);}fp++;}
static void spi(avr_irq_t*i,uint32_t v,void*p){u8 o=0;if(!cs&&w51){spi51(v,&o);avr_raise_irq(avr_io_getirq(A,AVR_IOCTL_SPI_GETIRQ(0),SPI_IRQ_INPUT),o);return;}if(!cs){if(fp<3){h[fp]=v;o=fp+1;if(fp==2)ad=h[0]<<8|h[1];}
  else access_(h[2]>>2&1,v,&o);fp++;}
  avr_raise_irq(avr_io_getirq(A,AVR_IOCTL_SPI_GETIRQ(0),SPI_IRQ_INPUT),o);}
static void access_(int wr,u8 v,u8*o){u8*m=mem(wr);if(wr){int b=h[2]>>3;if(b==0&&ad==0&&(v&0x80)){memset(sr,0,sizeof sr);memset(com,0,64);com[0x39]=4,com[0x19]=7,com[0x1a]=0xd0,com[0x1b]=8;if(w51){com[0x1a]=0x55;com[0x1b]=0x55;com[0x17]=7;com[0x18]=0xd0;com[0x19]=8;}}
     else if(b==0&&ad==0x39);else if((b&3)==1&&(ad&255)==1)cmd(b>>2,v);else if((b&3)==1&&(ad&255)==2)*m&=~v;else *m=v;}else *o=*m;ad++;}
static void csn(avr_irq_t*i,uint32_t v,void*p){cs=v;if(!v)fp=0;}
static char ub[256];static int un;static int rsn=-1,rtu; /* rtu = binary bytes on RS485 (Modbus RTU), rsn = length of a binary request */
static void ser(avr_irq_t*i,uint32_t v,void*p){if(rtu){printf("%9.1f  RTU TX %02x\n",ms(),(unsigned)v&255);return;}if(v=='\n'){ub[un]=0;printf("%9.1f  RS485 '%s'\n",ms(),ub);un=0;}else if(v!='\r'&&un<250)ub[un++]=v;}
static void ser0(avr_irq_t*i,uint32_t v,void*p){static char b[256];static int n;if(v=='\n'){b[n]=0;printf("%9.1f  USB '%s'\n",ms(),b);n=0;}else if(v!='\r'&&n<250)b[n++]=v;}

// ---------------- 1-Wire slaves
typedef struct{u8 rom[8];int bus,on;double t,vad,vs;int st,nb;u8 cur,sel;u8 out[12];int no,bo;int sr;u8 page,adsel;double lowTill;u8 sp[9];}OW;
static OW ow[16];static int now_=0;static u8 crc8(u8*p,int n){u8 c=0;while(n--){u8 b=*p++;for(int i=8;i;i--){u8 m=(c^b)&1;c>>=1;if(m)c^=0x8c;b>>=1;}}return c;}
static void owScratch(OW*o){int v=(int)floor(o->t*16+.5);o->sp[0]=v;o->sp[1]=v>>8;o->sp[2]=0x4b;o->sp[3]=0x46;o->sp[4]=0x7f;o->sp[5]=0xff;o->sp[6]=0x0c;o->sp[7]=0x10;}
static void owPage(OW*o,int pg){memset(o->sp,0,9);if(pg==0){int v=(int)floor(o->t*32+.5)<<3;o->sp[0]=0x0b;o->sp[1]=v;o->sp[2]=v>>8;int u=(int)((o->adsel?5.0:o->vad)*100+.5);o->sp[3]=u;o->sp[4]=u>>8;int c=(int)(o->vs/0.0002441+.5);o->sp[5]=c;o->sp[6]=c>>8;}}
/* Faults of the bus: owbus <1|2> ok | short | open | noise N (every Nth bit read from it is wrong). owcut N = sensor N disconnects during its next answer */
static int busSt[3],busN[3],owCut=-1;static long busBits;
static void owSend(OW*o,u8*d,int n){memcpy(o->out,d,n);o->no=n*8;o->bo=0;o->st=9;}
static void owByte(OW*o,u8 b){
 if(o->st==1){ // rom command
  if(b==0xf0){o->st=2;o->nb=0;o->sr=0;}else if(b==0x55){o->st=3;o->nb=0;o->sel=1;}else if(b==0xcc)o->st=4;else if(b==0x33){owSend(o,o->rom,8);}else o->st=0;}
 else if(o->st==3){if(b!=o->rom[o->nb])o->sel=0;if(++o->nb==8)o->st=o->sel?4:0;}
 else if(o->st==4){ // function
  if(o->rom[0]!=0x26&&o->rom[0]!=0x28){if(o->rom[0]==0x10&&b==0xbe){int v=(int)floor(o->t*2+.5);u8 q[8]={v,v>>8,0x4b,0x46,0xff,0xff,0x0c,0x10};memcpy(o->sp,q,8);o->sp[8]=crc8(o->sp,8);owSend(o,o->sp,9);} // DS18S20: half degrees
   else if(o->rom[0]==0x3a&&b==0xf5){u8 q=0x0f;owSend(o,&q,1);}else o->st=0;} // DS2413: a switch, has no scratchpad
  else if(o->rom[0]==0x28){if(b==0xbe){owScratch(o);o->sp[8]=crc8(o->sp,8);owSend(o,o->sp,9);}else if(b==0x4e){o->st=5;o->nb=3;}else o->st=0;}
  else{if(b==0xb8||b==0x48)o->st=6;else if(b==0xbe)o->st=7;else if(b==0x4e)o->st=8;else o->st=0;}}
 else if(o->st==5){if(--o->nb==0)o->st=0;}
 else if(o->st==6)o->st=0;
 else if(o->st==7){owPage(o,b);o->sp[8]=crc8(o->sp,8);owSend(o,o->sp,9);}
 else if(o->st==8){o->page=b;o->st=10;}
 else if(o->st==10){if(o->page==0)o->adsel=!(b&8)?0:1;o->st=0;}
}
// A change of the pin direction makes simavr forget the level, so it has to be set again (lev=0)
static void owStep(void){static int prev[8],lev[8];static double fall[8];static u8 bitn[8];double us=A->cycle/16.0;u8 d=A->data[0x107],p=A->data[0x108];
 for(int b=1;b<3;b++)if(busSt[b]==1)A->data[0x106]&=~(1<<b); // a short circuit wins over the pull-up of the processor at every moment
 static u8 pd,pp_;static double nextT=0;if(d==pd&&p==pp_&&us<nextT)return;pd=d;pp_=p;nextT=us+5;
 for(int bus=0;bus<3;bus++){int m=(d>>bus&1)&&!(p>>bus&1);
  if(m!=prev[bus]){prev[bus]=m;lev[bus]=0;if(m){fall[bus]=us;for(int i=0;i<now_;i++){OW*o=ow+i;if(o->bus!=bus||!o->on||busSt[bus]==2)continue;
     if(o->st==9){if(owCut==i&&o->bo>=12&&o->no>=64){o->on=0;owCut=-1;printf("%9.1f  sensor %d disconnected during reading\n",ms(),i);continue;}int bit=o->bo<o->no?o->out[o->bo>>3]>>(o->bo&7)&1:1;if(busSt[bus]==3&&++busBits%busN[bus]==0)bit=!bit;if(!bit)o->lowTill=us+30;}
     else if(o->st==2&&o->sr<2){int bit=o->rom[o->nb>>3]>>(o->nb&7)&1;if(o->sr==1)bit=!bit;if(!bit)o->lowTill=us+30;}}}
   else{double L=us-fall[bus];for(int i=0;i<now_;i++){OW*o=ow+i;if(o->bus!=bus||!o->on||busSt[bus]==2)continue;
     if(L>=400){o->st=1;o->nb=0;o->cur=0;bitn[i]=0;o->lowTill=-(us+30);continue;}
     int bit=L<15;
     if(o->st==9){if(++o->bo>=o->no&&o->no<0)o->st=0;continue;}
     if(o->st==2){if(o->sr<2)o->sr++;else{int my=o->rom[o->nb>>3]>>(o->nb&7)&1;if(bit!=my)o->st=0;else if(++o->nb==64)o->st=4;o->sr=0;}continue;}
     if(o->st==0)continue;
     o->cur=o->cur>>1|(bit?0x80:0);if(++bitn[i]==8){bitn[i]=0;u8 b=o->cur;o->cur=0;owByte(o,b);}}}}
  int low=m;for(int i=0;i<now_;i++){OW*o=ow+i;if(o->bus!=bus||!o->on||busSt[bus]==2)continue;if(o->lowTill<0&&us>-o->lowTill)o->lowTill=us+120;if(o->lowTill>us)low=1;}
  if(busSt[bus]==1){low=1;avr_raise_irq(pinirq(bus==0?"K0":bus==1?"K1":"K2"),1);lev[bus]=0;} // simavr forgets the level when the direction changes
  if(lev[bus]!=!low+1){lev[bus]=!low+1;avr_raise_irq(pinirq(bus==0?"K0":bus==1?"K1":"K2"),!low);}}}
static void owAdd(const char*hex,int bus,double t,double vad,double vs){OW*o=ow+now_++;memset(o,0,sizeof*o);for(int i=0;i<7;i++){unsigned x;sscanf(hex+2*i,"%2x",&x);o->rom[i]=x;}o->rom[7]=crc8(o->rom,7);o->bus=bus;o->on=1;o->t=t;o->vad=vad;o->vs=vs;}
// ---------------- wires on the desk
static int wire[24][3],ext24[24],loop_=0;static double inV[2]={0,0};
static int lockb=0xff; // lock bits of the chip, 0xff = not locked
static double anaV[16];static u8 adH;static uint8_t adch(struct avr_t*a,avr_io_addr_t ad,void*p){return a->data[0x79]=adH;}
static uint8_t adcl(struct avr_t*a,avr_io_addr_t ad,void*p){int ch=(a->data[0x7c]&7)|(a->data[0x7b]&8);int v=(int)(anaV[ch]/5.0*1023+.5);if(v>1023)v=1023;adH=v>>8;a->data[0x78]=v;a->data[0x79]=v>>8;return v;}
// LED board: the 1-Wire buses are on the analog inputs 9 and 10. simavr converts them, but keeps voltages only for the channels 0-7
static avr_io_read_t lowR,highR;static void*lowP,*highP;
#define HICH (A->data[0x7b]&8&&!(A->data[0x7c]&0x18))
static uint8_t adclLed(struct avr_t*a,avr_io_addr_t ad,void*p){uint8_t o=lowR(a,ad,lowP);return HICH?adcl(a,ad,p):o;}
static uint8_t adchLed(struct avr_t*a,avr_io_addr_t ad,void*p){uint8_t o=highR(a,ad,highP);return HICH?adch(a,ad,p):o;}
#define EXT(p,val) avr_raise_irq(pinirq(p),val)
static int refresh_=0,rstby=0; // rstby = reason of the next reset: 0 power, 2 button, 8 watchdog
// Levels from outside, needed after every reset: simavr forgets them and ignores an unchanged level
static void lvl(const char*p,int v){EXT(p,!v);EXT(p,v);}
static void pins(int addr){for(int i=0;i<24;i++)lvl(inm[i],1);lvl("F3",!(addr&1));lvl("F2",!(addr>>1&1));lvl("F1",!(addr>>2&1));lvl("F0",!(addr>>3&1));lvl("F4",0);lvl("F5",1);lvl("K0",1);refresh_=1;}
#include <signal.h>
static volatile int stop_=0;static void onterm(int x){stop_=1;} // web tests end with SIGTERM, PROF must still be written
/* LED board: decodes the signal of all 16 WS2811 outputs, one LED on each. The simulator counts cycles exactly, so it checks timing too.
   FastLED at 16 MHz: high for 6 cycles = 0, 14 cycles = 1, 20 cycles per bit. Prints a colour only when it changes */
static const char ledpin[16][3]={"A7","A5","A3","A1","D0","D1","D2","D3","L2","L1","L0","K7","K6","K5","K4","K3"};
static struct{uint64_t rise,fall;uint32_t bits,shown;int n,lev,bad;long frames;}wl[16];static int hmin[2]={99,99},hmax[2],pmin=9999,pmax;
static void ledEnd(int i){if(wl[i].n){if(wl[i].n!=24||wl[i].bad)printf("%9.1f  !!! LED %d: %d bits, wrong timing of %d\n",ms(),i+1,wl[i].n,wl[i].bad);
   else{wl[i].frames++;if(wl[i].bits!=wl[i].shown||wl[i].frames==1){wl[i].shown=wl[i].bits;printf("%9.1f  LED %d = %06x\n",ms(),i+1,wl[i].bits);}}}wl[i].n=wl[i].bad=0;wl[i].bits=0;}
static void ledsig(avr_irq_t*q,uint32_t v,void*a){int i=(int)(long)a;uint64_t t=A->cycle;v=v!=0;if((int)v==wl[i].lev)return;wl[i].lev=v;
  if(v){int p=t-wl[i].rise;if(t-wl[i].rise>800)ledEnd(i);else if(wl[i].n){if(p<pmin)pmin=p;if(p>pmax)pmax=p;if(p<19||p>22)wl[i].bad++;}wl[i].rise=t;}
  else{uint64_t h=t-wl[i].rise;if(h>100&&!wl[i].n)return;int b=h>=10;if((int)h<hmin[b])hmin[b]=h;if((int)h>hmax[b])hmax[b]=h;if(!(h>=5&&h<=7)&&!(h>=13&&h<=15))wl[i].bad++;wl[i].bits=wl[i].bits<<1|b;wl[i].n++;}}
/* EEPROM: simavr uloží bajt hned, ve skutečnosti trvá zápis 3,4 ms a další zápis i čtení na něj čekají */
static avr_io_write_t eeW;static void*eeP;static int eeLog; // EELOG=1 vypíše každý zápis: adresa a hodnota
static avr_cycle_count_t eeDone(avr_t*a,avr_cycle_count_t w,void*p){a->data[0x3f]&=~2;return 0;}
static void eecr(avr_t*a,avr_io_addr_t d,uint8_t v,void*p){int start=(a->data[0x3f]&6)==4&&v&2;eeW(a,d,v,eeP);if(start){if(eeLog)printf("%9.1f  EE %d %d\n",ms(),a->data[0x41]|a->data[0x42]<<8,a->data[0x40]);a->data[0x3f]|=2;avr_cycle_timer_register_usec(a,3400,eeDone,0);}}
int main(int c,char**v){ /* h fw addr endms eepfile|- loopaddr script [oldeth] */
 signal(SIGPIPE,SIG_IGN);w51=getenv("W5100")!=0;if(getenv("TXLAG"))txlag=atof(getenv("TXLAG"));if(getenv("PINGLAG"))pinglag=atof(getenv("PINGLAG"));setvbuf(stdout,0,_IOLBF,0);int addr=atoi(v[2]);double end=atof(v[3]);unsigned la=strtoul(v[5],0,16);
 eeLog=getenv("EELOG")!=0;A=avr_make_mcu_by_name("atmega2560");avr_init(A);A->frequency=16000000;A->log=0;
 elf_firmware_t f={0};if(strstr(v[1],".bin")){FILE*q=fopen(v[1],"r");fread(A->flash,1,262144,q);A->codeend=A->flashend;A->pc=A->reset_pc=0x3e000;}else if(strstr(v[1],".hex")){uint32_t dz,st;u8*d=read_ihex_file(v[1],&dz,&st);memcpy(A->flash+st,d,dz);A->codeend=A->flashend;A->pc=0;}else{elf_read_firmware(v[1],&f);avr_load_firmware(A,&f);A->frequency=16000000;}
 A->avcc=A->aref=A->vcc=5000;
 if(getenv("LOCK"))lockb=strtol(getenv("LOCK"),0,0);
 {FILE*q=fopen(getenv("BOOT"),"r");memset(A->flash+0x3e000,255,0x2000);fread(A->flash+0x3e000,1,0x2000,q);fclose(q);A->codeend=A->flashend;A->reset_pc=0x3e000;A->pc=0x3e000;}
 u8*newfw=0;int newn=0;if(getenv("NEWFW")){newfw=malloc(262144);FILE*q=fopen(getenv("NEWFW"),"r");newn=fread(newfw,1,262144,q);fclose(q);}
 if(getenv("IMG")){FILE*q=fopen(getenv("IMG"),"r");fread(A->flash,1,0x3e000,q);fclose(q);}
 int cuts[20],nc=0,ci=0,fast=getenv("FAST")!=0;if(getenv("CUT")){char*q=getenv("CUT"),*w;for(;;){int x=strtol(q,&w,10);if(w==q)break;cuts[nc++]=x;q=*w?w+1:w;}}
 double cutms=getenv("CUTMS")?atof(getenv("CUTMS")):0;srand(getenv("SEED")?atoi(getenv("SEED")):1);
 long spmn=0;uint64_t busy=0;int rww=0,viol=0,copierSeen=0,done=0,erased[1024];memset(erased,0,sizeof erased);int unerased=0;
 u8 ee[4096];memset(ee,255,4096);FILE*e=strcmp(v[4],"-")?fopen(v[4],"r"):0;if(e){fread(ee,1,4096,e);fclose(e);}
 avr_eeprom_desc_t ed={ee,0,4096};avr_ioctl(A,AVR_IOCTL_EEPROM_SET,&ed);eeW=A->io[0x3f-0x20].w.c;eeP=A->io[0x3f-0x20].w.param;A->io[0x3f-0x20].w.c=eecr;
 uint32_t fl=0;for(char*q="03";*q;q++){avr_ioctl(A,AVR_IOCTL_UART_GET_FLAGS(*q),&fl);fl=0;avr_ioctl(A,AVR_IOCTL_UART_SET_FLAGS(*q),&fl);}
 avr_irq_register_notify(avr_io_getirq(A,AVR_IOCTL_UART_GETIRQ('3'),UART_IRQ_OUTPUT),ser,0);
 avr_irq_register_notify(avr_io_getirq(A,AVR_IOCTL_UART_GETIRQ('0'),UART_IRQ_OUTPUT),ser0,0);
 avr_irq_register_notify(avr_io_getirq(A,AVR_IOCTL_SPI_GETIRQ(0),SPI_IRQ_OUTPUT),spi,0);
 avr_irq_register_notify(pinirq("B4"),csn,0);com[0x39]=4,com[0x19]=7,com[0x1a]=0xd0,com[0x1b]=8;
 static char nm[20][8];for(int i=0;i<12;i++){sprintf(nm[i],"ro%d",i+1);avr_irq_register_notify(pinirq(rel[i]),out,nm[i]);}
 for(int i=0;i<4;i++){sprintf(nm[12+i],"lo%d",i+1);avr_irq_register_notify(pinirq(lss[i]),out,nm[12+i]);}
 if(w51)for(int i=0;i<16;i++)avr_irq_register_notify(pinirq(ledpin[i]),ledsig,(void*)(long)i);
 int di[24];for(int i=0;i<24;i++)di[i]=1;
 struct{double t;char k[8];char a[420];}ev[400];int ne=0,ie=0;FILE*s=fopen(v[6],"r");char ln[500];
 while(s&&fgets(ln,500,s)){ln[strcspn(ln,"\n")]=0;if(sscanf(ln,"%lf %7s %419[^\n]",&ev[ne].t,ev[ne].k,ev[ne].a)>=2)ne++;}
 for(int i=0;i<ne;i++){if(!strcmp(ev[i].k,"dhcp"))dhcpfrom=atof(ev[i].a);if(!strcmp(ev[i].k,"noping"))ping=0;if(!strcmp(ev[i].k,"dhcpbad")&&ev[i].t==0)dhcpBad=atoi(ev[i].a);}
 if(w51){anaV[9]=anaV[10]=4.95;lowR=A->io[0x78-0x20].r.c;lowP=A->io[0x78-0x20].r.param;highR=A->io[0x79-0x20].r.c;highP=A->io[0x79-0x20].r.param;if(lowR)A->io[0x78-0x20].r.c=adclLed;if(highR)A->io[0x79-0x20].r.c=adchLed;}
 for(int i=0;i<24;i++)EXT(inm[i],1);EXT("F3",!(addr&1));EXT("F2",!(addr>>1&1));EXT("F1",!(addr>>2&1));EXT("F0",!(addr>>3&1));EXT("F4",0);EXT("F5",1);EXT("K0",1);
 /* DIP přepínače drží svou úroveň i proti vnitřnímu odporu procesoru */
 {avr_ioport_external_t xf={.name='F',.mask=0x3f,.value=(!(addr&1))<<3|(!(addr>>1&1))<<2|(!(addr>>2&1))<<1|!(addr>>3&1)|0x20},xk={.name='K',.mask=1,.value=1};avr_ioctl(A,AVR_IOCTL_IOPORT_SET_EXTERNAL('F'),&xf);avr_ioctl(A,AVR_IOCTL_IOPORT_SET_EXTERNAL('K'),&xk);}
 double last=0,mx=0;long loops=0;unsigned sp=0x21ff,hp=0;double wd=ms();
 unsigned hb=0;avr_flashaddr_t pp=0;
 if(c>8){bridge=atoi(v[8]);lfd=socket(AF_INET,SOCK_STREAM,0);int one=1;setsockopt(lfd,SOL_SOCKET,SO_REUSEADDR,&one,4);struct sockaddr_in sa={0};sa.sin_family=AF_INET;sa.sin_port=htons(bridge);sa.sin_addr.s_addr=htonl(0x7f000001);bind(lfd,(void*)&sa,sizeof sa);listen(lfd,20);fcntl(lfd,F_SETFL,O_NONBLOCK);}
 unsigned bt=0;int us=socket(AF_INET,SOCK_DGRAM,0),uc=socket(AF_INET,SOCK_DGRAM,0);uout=us;
 {struct sockaddr_in q={0};q.sin_family=AF_INET;q.sin_addr.s_addr=htonl(0x7f000001);int up=getenv("UDPIN")?atoi(getenv("UDPIN")):0;if(up){q.sin_port=htons(up);bind(us,(void*)&q,sizeof q);fcntl(us,F_SETFL,O_NONBLOCK);q.sin_port=htons(up+1);bind(uc,(void*)&q,sizeof q);fcntl(uc,F_SETFL,O_NONBLOCK);}
  if(getenv("OWMANY"))for(int i=0;i<11;i++){char r[20];sprintf(r,"28%02x1122334455",i+1);owAdd(r,2,20+i,0,0);}
  if(getenv("LOOP"))loop_=1;if(getenv("OWD")){owAdd("28ff641e8216",strcmp(getenv("OWD"),"led")?0:1,21.5,0,0);owAdd("28a1b2c3d401",strcmp(getenv("OWD"),"led")?0:2,19.25,0,0);owAdd("26112233445500",strcmp(getenv("OWD"),"led")?0:2,22.75,2.51,0.01);}}
 const char*E_ADBG=getenv("ADBG");const char*E_PCS=getenv("PCS");const char*E_SNAP=getenv("SNAP");const char*E_SNAPEND=getenv("SNAPEND");const char*E_SPMLOG=getenv("SPMLOG");const char*E_STOPOK=getenv("STOPOK");const char*E_UDPIN=getenv("UDPIN");const char*E_VEC=getenv("VEC");unsigned E_BRK=getenv("BRK")?strtoul(getenv("BRK"),0,16)&0xffff:0;
 /* PROF=from,to in ms: cycles spent at every address go to prof.out, prof.py shows them by functions */
 static uint32_t*prof;double pf=0,pt=0;if(getenv("PROF")){signal(SIGTERM,onterm);prof=calloc(131072,4);sscanf(getenv("PROF"),"%lf,%lf",&pf,&pt);}
 while(ms()<end){
  if(bridge&&(++bt&4095)==0){int q;for(q=0;q<8;q++)if(sr[q][3]==0x14&&g16(sr[q]+4)==80)break;if(q<8){int f=lan?accept(lfd,0,0):-1;if(f>=0){bfd[q]=f;fcntl(f,F_SETFL,O_NONBLOCK);sr[q][3]=0x17;u8 pc[4]={192,168,50,50};memcpy(sr[q]+0x0c,pc,4);}}
   {u8 d[600];struct sockaddr_in f;socklen_t fl_=sizeof f;int n;static int UI=-1;if(UI<0)UI=E_UDPIN!=0;if(UI){while((n=recvfrom(us,d,600,0,(void*)&f,&fl_))>0){if(lan)for(q=0;q<8;q++)if(sr[q][3]==0x22&&g16(sr[q]+4)==44444&&(uint16_t)(rxw[q]-rxc[q])<1400)udpin(q,CIP,5000,d,n);}
    while((n=recvfrom(uc,d,599,0,(void*)&f,&fl_))>0){d[n]=0;char k[20]="";double x=0,y=0;sscanf((char*)d,"%19s %lf %lf",k,&x,&y);printf("%9.1f  CONTROL %s\n",ms(),d);
     if(!strcmp(k,"di"))ext24[(int)x-1]=y;else if(!strcmp(k,"temp"))ow[(int)x].t=y;else if(!strcmp(k,"ow"))ow[(int)x].on=y;else if(!strcmp(k,"loop"))loop_=x;else if(!strcmp(k,"lan"))lan=x,ping=x;else if(!strcmp(k,"adc"))inV[(int)x]=y;else if(!strcmp(k,"power")){sendto(uc,"ok",2,0,(void*)&f,fl_);goto powercut;}
     else if(!strcmp(k,"cut")){ci=0;nc=1;cuts[0]=spmn+x;}sendto(uc,"ok",2,0,(void*)&f,fl_);}}}
   for(q=0;q<8;q++)if(bfd[q]>=0&&(uint16_t)(rxw[q]-rxc[q])<1000){u8 d[1000];int n=read(bfd[q],d,1000);if(n>0)push(q,d,n);else if(n==0&&sr[q][3]==0x17)sr[q][3]=0x1c;}}
  while(ie<ne&&ev[ie].t<=ms()){char*a=ev[ie].a,*k=ev[ie].k;int n,x;
   if(!strcmp(k,"di")){sscanf(a,"%d %d",&n,&x);EXT(inm[n-1],!x);}
   else if(!strcmp(k,"udp")){for(int q=0;q<8;q++)if(sr[q][3]==0x22&&g16(sr[q]+4)==44444){u8 mi[4]={192,168,50,10};memcpy(mi,CIP,4);udpin(q,mi,5000,(u8*)a,strlen(a));printf("%9.1f  RX '%s'\n",ms(),a);break;}else if(q==7)printf("%9.1f  RX LOST (no socket) '%s'\n",ms(),a);}
   else if(!strcmp(k,"net")){n=0;char w[12]="";sscanf(a,"%11s %d",w,&n);printf("%9.1f  NET %s\n",ms(),a);for(int q=0;q<8;q++)if(sr[q][3]==0x22&&g16(sr[q]+4)==44444){u8 d[1500];if(!strcmp(w,"long")){memset(d,'x',sizeof d);memcpy(d,"rail3 ao1 77 ",13);udpin(q,CIP,5000,d,n);}else if(!strcmp(w,"empty"))udpin(q,CIP,5000,d,0);else if(!strcmp(w,"junk")){for(int z=0;z<n;z++)d[z]=rand();udpin(q,CIP,5000,d,n);}else if(!strcmp(w,"zero")){memset(d,0,n);udpin(q,CIP,5000,d,n);}break;}} // net long N | empty | junk N | zero N
   else if(!strcmp(k,"ow")){sscanf(a,"%d %d",&n,&x);ow[n].on=x;}
   else if(!strcmp(k,"owbus")){char w[12];x=1;sscanf(a,"%d %11s %d",&n,w,&x);n=n==1?2:1;busSt[n]=!strcmp(w,"short")?1:!strcmp(w,"open")?2:!strcmp(w,"noise")?3:0;busN[n]=x;printf("%9.1f  1-Wire bus %s\n",ms(),a);
    anaV[8+n]=busSt[n]==1?0:4.95;} // the same pins are A9 and A10
   else if(!strcmp(k,"light")){int n=0,g=0;for(int i=0;i<64;i++){if(blueT[i]>ms()-atof(a))n++;if(greenT[i]>ms()-atof(a))g++;}printf("%9.1f  LIGHT blue %d green %d in %s ms\n",ms(),n,g,a);}
   else if(!strcmp(k,"vcc")){A->vcc=A->avcc=A->aref=atoi(a);printf("%9.1f  VCC %s mV\n",ms(),a);} // supply of the processor in mV
   else if(!strcmp(k,"flip")){unsigned q;sscanf(a,"%x",&q);A->flash[q]^=4;printf("%9.1f  FLASH DAMAGED at %x\n",ms(),q);} // one bit of the firmware
   else if(!strcmp(k,"chip")){memset(sr,0,sizeof sr);memset(com,0,64);com[0x39]=4,com[0x19]=7,com[0x1a]=0xd0,com[0x1b]=8;for(int q=0;q<8;q++)if(bfd[q]>=0){close(bfd[q]);bfd[q]=-1;}httpsock=-1;printf("%9.1f  NETWORK CHIP LOST ITS SETTINGS\n",ms());} // the module itself runs on
   else if(!strcmp(k,"net0"))lan=ping=0,printf("%9.1f  NETWORK DOWN\n",ms()); // router and all clients are gone
   else if(!strcmp(k,"net1"))lan=ping=1,printf("%9.1f  NETWORK UP\n",ms());
   else if(!strcmp(k,"poke")){unsigned q,w;sscanf(a,"%x %x",&q,&w);for(int z=0;z<4;z++)A->data[(q&0xffff)+z]=w>>(8*z);printf("%9.1f  POKE %x = %x\n",ms(),q,w);} // 32-bit variable in RAM
   else if(!strcmp(k,"dhcpbad"))dhcpBad=atoi(a);
   else if(!strcmp(k,"lag")){sscanf(a,"%lf %lf",&lagA,&lagB);printf("%9.1f  LAG %s\n",ms(),a);}
   else if(!strcmp(k,"owcut")){owCut=atoi(a);}
   else if(!strcmp(k,"owadd")){char w[20];double q;sscanf(a,"%d %19s %lf",&n,w,&q);owAdd(w,n==1?2:1,q,0,0);printf("%9.1f  1-Wire new chip %s\n",ms(),a);}
   else if(!strcmp(k,"adc")){sscanf(a,"%d %d",&n,&x);avr_raise_irq(avr_io_getirq(A,AVR_IOCTL_ADC_GETIRQ,ADC_IRQ_ADC0+n),x);}
   else if(!strcmp(k,"mb")){for(int q=0;q<8;q++)if((sr[q][3]==0x14||sr[q][3]==0x17)&&g16(sr[q]+4)==502){sr[q][3]=0x17;memcpy(sr[q]+0x0c,CIP,4);u8 d[300];int n=0,o,x;while(sscanf(a,"%x%n",&x,&o)==1){d[n++]=x;a+=o;}push(q,d,n);printf("%9.1f  MB RX %d bytes sock %d\n",ms(),n,q);break;}}
   else if(!strcmp(k,"from")){int q[4];sscanf(a,"%d.%d.%d.%d",q,q+1,q+2,q+3);for(int z=0;z<4;z++)CIP[z]=q[z];}
   else if(!strcmp(k,"vanish")){for(int q=0;q<8;q++)if(q==httpsock)vanish=q;printf("%9.1f  client vanished (sock %d)\n",ms(),vanish);}
   else if(!strcmp(k,"rs")){rsp=0;strcpy(rss,a);int l=strlen(rss);if(l&&rss[l-1]=='~')rss[l-1]=0;else strcat(rss,"\n");printf("%9.1f  RS485 IN '%s'\n",ms(),a);} // ~ at the end = no line ending
   else if(!strcmp(k,"rtu")){int o,x,n=0;unsigned c=0xffff;while(sscanf(a,"%x%n",&x,&o)==1&&n<440){rss[n++]=x;a+=o;c^=x;for(int j=0;j<8;j++)c=c&1?c>>1^0xa001:c>>1;}rss[n++]=c;rss[n++]=c>>8;rsn=n;rsp=0;rtu=1;printf("%9.1f  RTU RX %d bytes\n",ms(),n);} // request of Modbus RTU in hex, the checksum is added
   else if(!strcmp(k,"part")){int q;for(q=0;q<8;q++)if(sr[q][3]==0x14&&g16(sr[q]+4)==80){sr[q][3]=0x17;memcpy(sr[q]+0x0c,CIP,4);u8 d[900];memset(d,'x',sizeof d);memcpy(d,"GET /",5);push(q,d,atoi(a));printf("%9.1f  unfinished request of %d bytes, sock %d\n",ms(),atoi(a),q);break;}} // the module waits for the rest
   else if(!strcmp(k,"hang")){u8*f=A->flash;for(x=0x200;f[x]!=0xff||f[x+1]!=0xcf;x+=2);A->pc=x;A->sreg[7]=1;printf("%9.1f  HANG at %x\n",ms(),x);} // endless loop with interrupts on, the watchdog has to help (with interrupts off millis() stops and the module takes it for the reset button)
   else if(!strcmp(k,"reset")){rstby=atoi(a);ie++;printf("%9.1f  RESET BY %d\n",ms(),rstby);goto powercut;} // keeps RAM
   else if(!strcmp(k,"idle")){int q;for(q=0;q<8;q++)if(sr[q][3]==0x14&&g16(sr[q]+4)==80){sr[q][3]=0x17;memcpy(sr[q]+0x0c,CIP,4);printf("%9.1f  idle connection, sock %d\n",ms(),q);break;}if(q==8)printf("%9.1f  idle: no LISTEN 80 socket\n",ms());}
   else if(!strcmp(k,"usb")){usbp=0;strcpy(usbs,a);strcat(usbs,"\n");}
   else if(!strcmp(k,"req")||!strcmp(k,"post")){int q;for(q=0;q<8;q++)if(sr[q][3]==0x14&&g16(sr[q]+4)==80){sr[q][3]=0x17;memcpy(sr[q]+0x0c,CIP,4);char rq[900],*w=rq+sprintf(rq,k[0]=='p'?"POST ":"GET "),*z=a;int first=1;for(;*z;z++){if(*z=='|'){w+=sprintf(w,first?" HTTP/1.1\r\nHost: x\r\n":"\r\n");first=0;}else *w++=*z;}w+=sprintf(w,first?" HTTP/1.1\r\n\r\n":"\r\n\r\n");push(q,(u8*)rq,w-rq);httpsock=q;capn=0;sends=0;hstart=ms();printf("%9.1f  REQ %s\n",ms(),a);break;}if(q==8)printf("%9.1f  no LISTEN 80 socket\n",ms());}
   else if(!strcmp(k,"http")){for(int q=0;q<8;q++)if(sr[q][3]==0x14){sr[q][3]=0x17;char rq[300];sprintf(rq,"GET %s HTTP/1.1\r\nHost: 192.168.50.21\r\n\r\n",a);push(q,(u8*)rq,strlen(rq));httpsock=q;capn=0;sends=0;hstart=ms();break;}else if(q==7)printf("%9.1f  no LISTEN socket\n",ms());}
   else if(!strcmp(k,"stat")){printf("%9.1f  pc=%x\n",ms(),A->pc);printf("%9.1f  STAT loops=%ld maxgap=%.1f ms minSP=0x%04x heapEnd=0x%04x ao1OCR=%d ao2OCR=%d\n",ms(),loops,mx,sp,hb,A->data[0x9c]|A->data[0x9d]<<8,A->data[0x9a]|A->data[0x9b]<<8);mx=0;loops=0;}
   ie++;}
  if(usbp>=0&&ms()>usbt+0.2){if(usbs[usbp]){avr_raise_irq(avr_io_getirq(A,AVR_IOCTL_UART_GETIRQ('0'),UART_IRQ_INPUT),(u8)usbs[usbp++]);usbt=ms();}else usbp=-1;}
  if(rsp>=0&&ms()>rst_+0.1){if(rsn<0?rss[rsp]:rsp<rsn){avr_raise_irq(avr_io_getirq(A,AVR_IOCTL_UART_GETIRQ('3'),UART_IRQ_INPUT),(u8)rss[rsp++]);rst_=ms();}else rsp=rsn=-1;}
  if(now_)owStep();
  if((bt&255)==0&&E_UDPIN){static int pv[24];int q[24];const char*P[]={"C0","C2","C4","C6","A7","A5","G2","G0","L6","L4","L2","L0"};
   #define OUTP(a) (A->data[(a)[0]=='A'?0x22:(a)[0]=='C'?0x28:(a)[0]=='G'?0x34:0x10b]>>((a)[1]-'0')&1)
   int ro[12],ho[4];for(int i=0;i<12;i++)ro[i]=OUTP(P[i]);
   // high-side: pins 5 E3 (OC3A), 6 H3 (OC4A), 7 H4 (OC4B), 8 H5 (OC4C)
   {int en[4]={A->data[0x90]>>7&1,A->data[0xa0]>>7&1,A->data[0xa0]>>5&1,A->data[0xa0]>>3&1},oc[4]={A->data[0x98],A->data[0xa8],A->data[0xaa],A->data[0xac]},pt[4]={A->data[0x2e]>>3&1,A->data[0x102]>>3&1,A->data[0x102]>>4&1,A->data[0x102]>>5&1};
    double ph=fmod(ms(),2.04)/2.04*255;for(int i=0;i<4;i++)ho[i]=en[i]?ph<oc[i]:pt[i];}
   for(int i=0;i<24;i++)q[i]=ext24[i];
   if(loop_){for(int i=0;i<9;i++)q[i]|=ro[i];q[9]|=ho[0];q[10]|=ho[1];q[11]|=ho[2];q[12]|=ro[9];q[13]|=ro[10];q[14]|=ro[11];q[15]|=ho[3];for(int i=0;i<8;i++)q[16+i]|=ro[i];}
   if(loop_==2)q[4]=0; // a broken wire
   if(refresh_){refresh_=0;for(int i=0;i<24;i++)pv[i]=0;}for(int i=0;i<24;i++)if(q[i]!=pv[i]){pv[i]=q[i];EXT(inm[i],!q[i]);}
   double a1=(A->data[0x90]>>3&1)?A->data[0x9c]/255.0:(A->data[0x2e]>>5&1),a2=(A->data[0x90]>>5&1)?A->data[0x9a]/255.0:(A->data[0x2e]>>4&1);
   static double f1,f2;f1+=(a1*5000-f1)*.05;f2+=(a2*5000-f2)*.05;static int cnt;if((++cnt&63)==0){if(E_ADBG&&(cnt&0xffff)==0)printf("AD %f %f f %f %f tccr3a %x ocr %x %x loop %d\n",a1,a2,f1,f2,A->data[0x90],A->data[0x9c],A->data[0x9a],loop_);if(!w51){A->io[0x78-0x20].r.c=adcl;A->io[0x79-0x20].r.c=adch;anaV[10]=loop_?f1/1000:inV[0]/2;anaV[9]=loop_?f2/1000:inV[1]/2;}}
  }
  {static int inCopy=0;unsigned pc=A->pc;
   if(pc==0x3bb00&&!inCopy){inCopy=1;printf("%9.1f  COPIER starts\n",ms());if(!copierSeen++&&E_SNAP){FILE*q=fopen(E_SNAP,"w");fwrite(A->flash,1,0x3e000,q);fclose(q);if(E_SNAPEND)break;}}
   if(rww&&pc<0x3e000&&viol++<5)printf("%9.1f  !!! code at %x runs while flash is being written\n",ms(),pc);
   if(busy){if(A->cycle>=busy){busy=0;A->data[0x57]&=~1;}else A->data[0x57]|=1;}
   {int lk=!(lockb&8);unsigned op=A->flash[pc]|A->flash[pc+1]<<8,zz=A->data[30]|A->data[31]<<8; // LOCK=0xCF: the firmware cannot read the bootloader
     if(pc<0x3e000&&(op&0xfe0f)==0x9004&&(A->data[0x57]&9)==9){avr_run(A);A->data[op>>4&31]=zz==1?lockb:255;A->data[0x57]&=~9;continue;}
     if(lk&&pc<0x3e000&&(op&0xfe0e)==0x9006&&(zz|A->data[0x5b]<<16)>=0x3e000){avr_run(A);A->data[op>>4&31]=0;continue;}
     if(lk&&pc>=0x3e000&&pp<0x3e000&&pp>0x100&&A->sreg[7])printf("%9.1f  !!! interrupts are on in the locked bootloader\n",ms());
     if(lk&&fast&&pc==0x3fc24&&!busy){A->cycle+=800000;A->pc=0x3fc3a;continue;}}
   if(A->flash[pc]==0xe8&&A->flash[pc+1]==0x95){int m=A->data[0x57]&0x3f;unsigned z=A->data[30]|A->data[31]<<8|A->data[0x5b]<<16;
     if(pc<0x3e000){printf("%9.1f  !!! SPM from application %x\n",ms(),pc);break;}
     if(busy)printf("%9.1f  !!! SPM while busy\n",ms());
     if(m==3||m==5){spmn++;if(z<0x3bb00&&E_SPMLOG)printf("%9.1f  SPM %ld %s page %d\n",ms(),spmn,m==3?"erase":"write",z>>8);
       if(z>=0x3c000)printf("%9.1f  !!! boot section written %x\n",ms(),z);
       if(m==3)erased[z>>8]=1;else if(!erased[z>>8]){unerased++;printf("%9.1f  !!! page %d written without erase\n",ms(),z>>8);}else erased[z>>8]=0;}
     int doCut=(m==3||m==5)&&ci<nc&&spmn==cuts[ci];u8 before[256];if(doCut)memcpy(before,A->flash+(z&~255),256);
     avr_run(A);
     if(m==3||m==5){busy=A->cycle+72000;rww=1;}if(m==0x11)rww=0;
     if(doCut){ci++;int part=rand()%3;if(part)for(int i=0;i<256;i++){u8*f=A->flash+(z&~255)+i;*f=part==1?(rand()&1?*f:before[i]):((*f&before[i])|(rand()&(*f^before[i])));}
       printf("%9.1f  POWER CUT at %s of page %d (part %d)\n",ms(),m==3?"erase":"write",z>>8,part);goto powercut;}
     continue;}
   if(cutms&&ms()>cutms){cutms=0;printf("%9.1f  POWER CUT in time\n",ms());
     powercut:if(!rstby)for(int i=0x200;i<0x2200;i++)A->data[i]=rand();memset(sr,0,sizeof sr);memset(com,0,64);com[0x39]=4,com[0x19]=7,com[0x1a]=0xd0,com[0x1b]=8;for(int q=0;q<8;q++)if(bfd[q]>=0){close(bfd[q]);bfd[q]=-1;}
     if(E_UDPIN)usleep(300000);avr_reset(A);A->data[0x54]=rstby;rstby=0;A->data[0x5b]=A->data[0x5c]=0;A->pc=0x3e000;A->reset_pc=0x3e000;busy=rww=0;inCopy=0;pp=0;pins(addr);continue;}
   if(fast&&!busy&&pc>=0x3e000&&A->sreg[7]&&(A->data[0x60]&0x40)&&!rww){A->cycle+=16000;}
   if(pc==0&&inCopy)inCopy=0;
   if(pc==0x3e000&&pp<0x3e000&&pp)printf("%9.1f  CHIP RESET (from %x)\n",ms(),pp);
   if(newfw&&!done&&(bt&1023)==0){for(int q=0;q<8;q++)if(sr[q][3]==0x14&&g16(sr[q]+4)==80&&pc<0x3b000){static double t0=0;if(!t0)t0=ms();if(ms()-t0>200){done=1;}break;}
     if(done){int d=memcmp(A->flash,newfw,newn);unsigned mg=A->flash[0x3bf00]|A->flash[0x3bf01];printf("%9.1f  WEB RUNS: firmware %s, record %s, cuts %d, green light %d\n",ms(),d?"DIFFERENT":"NEW",mg==0x5244||mg?"PENDING":"cleared",ci,greenN);if(E_STOPOK)break;}}
   bt+=bridge?0:1;}
  if(E_PCS&&(bt&0x7ffff)==0)printf("%9.1f pc %x cyc %llu\n",ms(),A->pc,(unsigned long long)A->cycle);
  {static unsigned q1;if(E_VEC&&A->pc>0&&A->pc<0xe4&&(A->pc&3)==0&&A->pc!=0x5c&&A->pc!=0x30)printf("%9.1f vector %d from %x\n",ms(),A->pc/4,q1);if(E_VEC&&A->pc>=0x3e000&&q1<0x3e000)printf("%9.1f boot from %x\n",ms(),q1);q1=A->pc;}
  {static unsigned rg[256];static int ri,dn;rg[ri++&255]=A->pc;if(E_VEC&&!dn&&A->pc>=0x1d000&&A->pc<0x3bb00){dn=1;for(int i=0;i<256;i++)printf("%x ",rg[(ri+i)&255]);printf("\nsp %x\n",A->data[0x5d]|A->data[0x5e]<<8);}}
  unsigned p0=A->pc;uint64_t c0=A->cycle;
  if(stop_)break;int st=avr_run(A);if(prof&&ms()>=pf&&ms()<pt)prof[p0>>1]+=A->cycle-c0;if(st==cpu_Done||st==cpu_Crashed){printf("%9.1f CRASH state %d pc=%x\n",ms(),st,A->pc);break;}
  {static u8 pb,pg;u8 b=A->data[0x25]>>7,g=A->data[0x102]&1;if(b&&!pb)blueT[blueN++&63]=ms();if(g&&!pg)greenT[greenN++&63]=ms();pb=b;pg=g;} // lights of the module
  if(A->pc==0&&pp&&pp<0x3bb00){printf("%9.1f  RESET (pc=0 from %x)\n",ms(),pp);}
  if(A->pc==0x3e000&&pp&&pp<0x3e000){printf("%9.1f  CHIP RESET\n",ms());pins(addr);}
  pp=A->pc;
  if(A->pc==la){double t=ms();if(last&&t-last>mx)mx=t-last;last=t;loops++;}
  unsigned S=A->data[0x5d]|A->data[0x5e]<<8;if(S<sp&&S>0x200&&ms()>1)sp=S;
  if(E_BRK){ /* BRK=address of __brkval: the least memory between the heap and the stack and who called whom */
   static unsigned lo=600,l1,same;unsigned h=A->data[E_BRK]|A->data[E_BRK+1]<<8,g=S-h;same=g==l1?same+1:0;l1=g;
   if(same==3&&h>0x200&&S>h&&S<0x2200&&g+8<=lo&&ms()>1000){lo=g;printf("%9.1f  LOW %u heap %x pc %x calls",ms(),g,h,A->pc);
    for(unsigned q=S+1;q<0x21fe;q++){unsigned r=(A->data[q]<<16|A->data[q+1]<<8|A->data[q+2])*2;if(r<8||r>0x1e000)continue;unsigned o=A->flash[r-4]|A->flash[r-3]<<8,t=A->flash[r-2]|A->flash[r-1]<<8;
     if((o&0xfe0e)==0x940e||(t&0xf000)==0xd000||t==0x9509||t==0x9519)printf(" %x@%u",r,0x21ff-q);}
    printf("\n");}}
  if(c>7&&v[7][0]!=48){unsigned b=strtoul(v[7],0,16);unsigned q=A->data[b]|A->data[b+1]<<8;if(q>hb&&q<0x2200)hb=q;}
 }
 avr_eeprom_desc_t g={0,0,4096};g.ee=ee;avr_ioctl(A,AVR_IOCTL_EEPROM_GET,&g);FILE*o=fopen("ee.out","w");fwrite(g.ee,1,4096,o);fclose(o);
 if(prof){FILE*q=fopen("prof.out","w");fwrite(prof,4,131072,q);fclose(q);}
 if(w51){long mn=1e9;for(int i=0;i<16;i++)if(wl[i].frames<mn)mn=wl[i].frames;printf("%9.1f  LED signal: 0 = %d-%d, 1 = %d-%d, bit = %d-%d cycles, at least %ld frames on every output\n",ms(),hmin[0],hmax[0],hmin[1],hmax[1],pmin,pmax,mn);}
 printf("%9.1f  END spm=%ld viol=%d\n",ms(),spmn,viol);}
