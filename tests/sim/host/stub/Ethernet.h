#pragma once
#include "Arduino.h"
#ifndef UDP_TX_PACKET_MAX_SIZE
#define UDP_TX_PACKET_MAX_SIZE 24
#endif
#define MAX_SOCK_NUM 8
extern std::deque<std::string> g_in; extern std::vector<std::string> g_sent;
struct Eth{int begin(byte*,uint32_t=0,uint32_t=0){return 1;}void begin(byte*,IPAddress){}void begin(byte*,IPAddress,IPAddress,IPAddress,IPAddress){}int maintain(){return 0;}void setRetransmissionTimeout(int){}void setRetransmissionCount(int){}int linkStatus(){return 1;}int hardwareStatus(){return 3;}
 IPAddress localIP(){return IPAddress(192,168,50,21);}IPAddress subnetMask(){return IPAddress(255,255,255,0);}IPAddress gatewayIP(){return IPAddress(192,168,50,1);}IPAddress dnsServerIP(){return IPAddress(192,168,50,1);}};
extern Eth Ethernet;

extern std::string g_tcp[2],g_out80;extern bool g_open[2];extern IPAddress g_from,g_udpfrom;
struct EthernetClient:Print{int p=-1;EthernetClient(){}EthernetClient(int q):p(q){}size_t write(uint8_t c)override{return write(&c,1);}size_t write(const uint8_t*b,size_t n)override{if(p==0)g_out80.append((const char*)b,n);return n;}using Print::write;
 operator bool(){return p>=0;}bool connected(){return p>=0&&g_open[p];}int available(){return p<0?0:g_tcp[p].size();}int availableForWrite(){return 2048;}int read(){if(p<0||g_tcp[p].empty())return -1;int c=(uint8_t)g_tcp[p][0];g_tcp[p].erase(0,1);return c;}int read(uint8_t*b,size_t n){size_t i=0;while(i<n&&available())b[i++]=read();return i?(int)i:-1;}void stop(){if(p>=0){g_open[p]=0;g_tcp[p].clear();}}IPAddress remoteIP(){return g_from;}int connect(IPAddress,int){return 0;}void setTimeout(int){}};
struct EthernetServer{int p;EthernetServer(int q):p(q==80?0:1){}void begin(){}EthernetClient available(){return g_open[p]&&g_tcp[p].size()?EthernetClient(p):EthernetClient();}};
struct EthernetUDP{std::string cur,tx;void begin(int){}void stop(){}IPAddress remoteIP(){return g_udpfrom;}
 int parsePacket(){if(g_in.empty())return 0;cur=g_in.front();g_in.pop_front();return cur.size();}int available(){return cur.size();}
 int read(char*b,size_t n){size_t k=std::min(n,cur.size());memcpy(b,cur.data(),k);cur.erase(0,k);return k;}
 int beginPacket(IPAddress,int){tx="";return 1;}void write(const char*b,size_t n){tx.append(b,n);}void print(const String&s){tx+=s.c_str();}int endPacket(){if(g_sent.size()<100000)g_sent.push_back(tx);return 1;}};
