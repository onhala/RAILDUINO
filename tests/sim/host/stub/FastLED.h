#pragma once
#include "Arduino.h"
enum ESPI{WS2811};enum EORD{RGB};
struct CRGB{uint8_t r,g,b;CRGB(int R=0,int G=0,int B=0):r(R),g(G),b(B){}};
extern int g_led[16][4];
#define DISABLE_DITHER 0
struct Ctl{void setDither(int){}int i;CRGB*l;void showLeds(uint8_t s){g_led[i][0]=l->r;g_led[i][1]=l->g;g_led[i][2]=l->b;g_led[i][3]=s;}};
struct FL{int n=0;Ctl c[16];template<ESPI C,int P,EORD O>void addLeds(CRGB*l,int){c[n]={n,l};n++;}Ctl&operator[](int i){return c[i];}};extern FL FastLED;
inline void fill_solid(CRGB*l,int n,const CRGB&c){for(int i=0;i<n;i++)l[i]=c;}
inline uint8_t scale8(uint8_t i,uint8_t s){return ((uint16_t)i*(1+(uint16_t)s))>>8;}
inline uint8_t dim8_video(uint8_t x){return ((x*x)>>8)+(x?1:0);}
inline uint8_t ease(uint8_t i){uint8_t ii=scale8(i,i),iii=scale8(ii,i);uint16_t r=3*ii-2*iii;return r>255?255:r;}
inline uint8_t cubicwave8(uint8_t x){if(x&0x80)x=255-x;return ease(x<<1);}
