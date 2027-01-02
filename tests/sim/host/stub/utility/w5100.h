// Copyright (C) 2026-2027  Ondřej Hala
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "../Ethernet.h"
#include "../SPI.h"
namespace SnSR{enum{CLOSED=0,LISTEN=0x14,ESTABLISHED=0x17,FIN_WAIT=0x18,CLOSE_WAIT=0x1C,UDP=0x22};} namespace SnMR{enum{IPRAW=3};} namespace IPPROTO{enum{ICMP=1};} namespace SnIR{enum{TIMEOUT=8,SEND_OK=0x10};}
enum{Sock_OPEN,Sock_SEND,Sock_RECV,Sock_CLOSE};
struct W51{uint16_t SMASK=0x7ff,SSIZE=2048;uint16_t SBASE(int){return 0;}uint16_t RBASE(int){return 0;}bool hasOffsetAddressMapping(){return false;}void write(uint16_t,uint8_t*,uint16_t){}void read(uint16_t,uint8_t*,uint16_t){}
int readSnPORT(int){return 0;}int getChip(){return 51;}int readSnSR(int){return 0;}void writeSnMR(int,int){}void writeSnPROTO(int,int){}void writeSnIR(int,int){}void execCmdSn(int s,int c);int readSnTX_RD(int){return 0;}void writeSnDIPR(int,uint8_t*){}int readSnTX_FSR(int){return 2048;}int readSnTX_WR(int){return 0;}void writeSnTX_WR(int,int){}int readSnIR(int s){return s==2||s==3?0x10:8;}int readSnRX_RSR(int){return 0;}int readSnRX_RD(int){return 0;}void writeSnRX_RD(int,int){}void writeMR(int){}int readMR(){return 0;}};
extern W51 W5100;
