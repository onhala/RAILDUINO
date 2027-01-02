#pragma once
#define SPI_ETHERNET_SETTINGS 0
struct SPIC{void begin(){}void end(){}int transfer(int){return 3;}void beginTransaction(int){}void endTransaction(){}};extern SPIC SPI;
