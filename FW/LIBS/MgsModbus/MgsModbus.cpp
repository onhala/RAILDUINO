// Modified for Railduino by Ondřej Hala, December 2026 and January 2027: https://github.com/onhala/RAILDUINO
#include "MgsModbus.h"
#include <SPI.h>
#include <utility/w5100.h>

#define MB_IDLE_MAX 300000UL // ms without a request, then the only connection is closed so that another client can connect

// For Arduino 1.0
EthernetServer MbServer(MB_PORT);
#ifdef MGS_MODBUS_MASTER
EthernetClient MbmClient;
#endif

// #define DEBUG

MgsModbus::MgsModbus()
{
}


#ifdef MGS_MODBUS_MASTER
//****************** Send data for ModBusMaster ****************
void MgsModbus::Req(MB_FC FC, word Ref, word Count, word Pos)
{
  MbmFC = FC;
  byte ServerIp[] = {192,168,0,12};
  MbmByteArray[0] = 0;  // ID high byte
  MbmByteArray[1] = 1;  // ID low byte
  MbmByteArray[2] = 0;  // protocol high byte
  MbmByteArray[3] = 0;  // protocol low byte
  MbmByteArray[5] = 6;  // Lenght low byte;
  MbmByteArray[4] = 0;  // Lenght high byte
  MbmByteArray[6] = 1;  // unit ID
  MbmByteArray[7] = FC; // function code
  MbmByteArray[8] = highByte(Ref);
  MbmByteArray[9] = lowByte(Ref);
  //****************** Read Coils (1) & Read Input discretes (2) **********************
  if(FC == MB_FC_READ_COILS || FC == MB_FC_READ_DISCRETE_INPUT) {
    if (Count < 1) {Count = 1;}
    if (Count > 125) {Count = 2000;}
    MbmByteArray[10] = highByte(Count);
    MbmByteArray[11] = lowByte(Count);
  }
  //****************** Read Registers (3) & Read Input registers (4) ******************
  if(FC == MB_FC_READ_REGISTERS || FC == MB_FC_READ_INPUT_REGISTER) {
    if (Count < 1) {Count = 1;}
    if (Count > 125) {Count = 125;}
    MbmByteArray[10] = highByte(Count);
    MbmByteArray[11] = lowByte(Count);
  }
  //****************** Write Coil (5) **********************
  if(MbmFC == MB_FC_WRITE_COIL) {
    if (GetBit(Pos)) {MbmByteArray[10] = 0xFF;} else {MbmByteArray[10] = 0;} // 0xFF coil on 0x00 coil off
    MbmByteArray[11] = 0; // always zero
  }
  //****************** Write Register (6) ******************
  if(MbmFC == MB_FC_WRITE_REGISTER) {
    MbmByteArray[10] = highByte(MbData[Pos]);
    MbmByteArray[11] = lowByte(MbData[Pos]);
  }
  //****************** Write Multiple Coils (15) **********************
  // not fuly tested
  if(MbmFC == MB_FC_WRITE_MULTIPLE_COILS) {
    if (Count < 1) {Count = 1;}
    if (Count > 800) {Count = 800;}
    MbmByteArray[10] = highByte(Count);
    MbmByteArray[11] = lowByte(Count);
    MbmByteArray[12] = (Count + 7) /8;
    MbmByteArray[4] = highByte(MbmByteArray[12] + 7); // Lenght high byte
    MbmByteArray[5] = lowByte(MbmByteArray[12] + 7); // Lenght low byte;
    for (int i=0; i<Count; i++) {
      bitWrite(MbmByteArray[13+(i/8)],i-((i/8)*8),GetBit(Pos+i));
    }
  }
  //****************** Write Multiple Registers (16) ******************
  if(MbmFC == MB_FC_WRITE_MULTIPLE_REGISTERS) {
    if (Count < 1) {Count = 1;}
    if (Count > 100) {Count = 100;}
    MbmByteArray[10] = highByte(Count);
    MbmByteArray[11] = lowByte(Count);
    MbmByteArray[12] = (Count*2);
    MbmByteArray[4] = highByte(MbmByteArray[12] + 7); // Lenght high byte
    MbmByteArray[5] = lowByte(MbmByteArray[12] + 7); // Lenght low byte;
    for (int i=0; i<Count;i++) {
      MbmByteArray[(i*2)+13] = highByte (MbData[Pos + i]);
      MbmByteArray[(i*2)+14] = lowByte (MbData[Pos + i]);
    }
  }
  //****************** ?? ******************
  if (MbmClient.connect(ServerIp,502)) {
    #ifdef DEBUG
      Serial.println("connected with modbus slave");
      Serial.print("Master request: ");
      for(int i=0;i<MbmByteArray[5]+6;i++) {
        if(MbmByteArray[i] < 16){Serial.print("0");}
        Serial.print(MbmByteArray[i],HEX);
        if (i != MbmByteArray[5]+5) {Serial.print(".");} else {Serial.println();}
      }
    #endif    
    for(int i=0;i<MbmByteArray[5]+6;i++) {
      MbmClient.write(MbmByteArray[i]);
    }
    MbmCounter = 0;
    MbmByteArray[7] = 0;
    MbmPos = Pos;
    MbmBitCount = Count;
  } else {
    #ifdef DEBUG
      Serial.println("connection with modbus master failed");
    #endif    
    MbmClient.stop();
  }
}


//****************** Recieve data for ModBusMaster ****************
void MgsModbus::MbmRun()
{
  //****************** Read from socket ****************
  while (MbmClient.available()) {
    MbmByteArray[MbmCounter] = MbmClient.read();
    if (MbmCounter > 4)  {
      if (MbmCounter == MbmByteArray[5] + 5) { // the full answer is recieved  
        MbmClient.stop();
        MbmProcess();
        #ifdef DEBUG
          Serial.println("recieve klaar");
        #endif    
      }
    }
    MbmCounter++;
  }
}

void MgsModbus::MbmProcess()
{
  MbmFC = SetFC(int (MbmByteArray[7]));
  #ifdef DEBUG
    for (int i=0;i<MbmByteArray[5]+6;i++) {
      if(MbmByteArray[i] < 16) {Serial.print("0");}
      Serial.print(MbmByteArray[i],HEX);
      if (i != MbmByteArray[5]+5) {Serial.print(".");
      } else {Serial.println();}
    }
  #endif    
  //****************** Read Coils (1) & Read Input discretes (2) **********************
  if(MbmFC == MB_FC_READ_COILS || MbmFC == MB_FC_READ_DISCRETE_INPUT) {
    word Count = MbmByteArray[8] * 8;
    if (MbmBitCount < Count) {
      Count = MbmBitCount;
    }
    for (int i=0;i<Count;i++) {
      if (i + MbmPos < MbDataLen * 16) {
        SetBit(i + MbmPos,bitRead(MbmByteArray[(i/8)+9],i-((i/8)*8)));
      }
    }
  }
  //****************** Read Registers (3) & Read Input registers (4) ******************
  if(MbmFC == MB_FC_READ_REGISTERS || MbmFC == MB_FC_READ_INPUT_REGISTER) {
    word Pos = MbmPos;
    for (int i=0;i<MbmByteArray[8];i=i+2) {
      if (Pos < MbDataLen) {
        MbData[Pos] = (MbmByteArray[i+9] * 0x100) + MbmByteArray[i+1+9];
        Pos++;
      }
    }
  }
  //****************** Write Coil (5) **********************
  if(MbmFC == MB_FC_WRITE_COIL){
  }
  //****************** Write Register (6) ******************
  if(MbmFC == MB_FC_WRITE_REGISTER){
  }
  //****************** Write Multiple Coils (15) **********************
  if(MbmFC == MB_FC_WRITE_MULTIPLE_COILS){
  }
  //****************** Write Multiple Registers (16) ******************
  if(MbmFC == MB_FC_WRITE_MULTIPLE_REGISTERS){
  }
}
#endif


//****************** Recieve data for ModBusSlave ****************
// Check addresses and lengths of the received request
boolean MgsModbus::MbsRequestValid(int Length)
{
  unsigned long First = word(MbsByteArray[8],MbsByteArray[9]);
  unsigned long Count = word(MbsByteArray[10],MbsByteArray[11]);
  switch (MbsByteArray[7]) {
    case 1: case 2: return Count >= 1 && Count <= 2000 && First + ((Count + 7) / 8) * 8 <= MbDataLen * 16UL;
    case 3: case 4: return Count >= 1 && Count <= 125 && First + Count <= MbDataLen;
    case 5: return First < MbDataLen * 16UL;
    case 6: return First < MbDataLen;
    case 15: return Count >= 1 && Count <= 1968 && First + Count <= MbDataLen * 16UL && Length >= 13 + (int)((Count + 7) / 8);
    case 16: return Count >= 1 && Count <= 123 && First + Count <= MbDataLen && Length >= 13 + (int)Count * 2;
  }
  return false;
}

// One socket only: it listens or serves one client. EthernetServer::available() would take one more for the next client,
// and with a permanently connected client nothing would be left for the webserver on W5100.
static EthernetClient singleClient() {
  static unsigned long lastRequest = 0;
  for (uint8_t i = 0; i < MAX_SOCK_NUM; i++) {
    if (EthernetServer::server_port[i] != MB_PORT) continue;
    EthernetClient c(i);
    c.setConnectionTimeout(20); // the longest waiting in stop()
    uint8_t s = c.status();
    if (s == SnSR::CLOSED) { EthernetServer::server_port[i] = 0; continue; }
    if (s == SnSR::LISTEN) { lastRequest = millis(); return EthernetClient(); }
    if (s == SnSR::ESTABLISHED || s == SnSR::CLOSE_WAIT) {
      if (c.available()) { lastRequest = millis(); return c; }
      // A client which disappeared without closing the connection would block the others for ever
      if (s == SnSR::CLOSE_WAIT || millis() - lastRequest > MB_IDLE_MAX) c.stop();
    }
    return EthernetClient(); // connecting or closing
  }
  MbServer.begin();
  return EthernetClient();
}

// The reply is given to the chip without waiting. EthernetClient::write() would wait for a client which does not read its
// data for ever, the watchdog would restart the module and switch the outputs off.
static uint8_t replySocket = MAX_SOCK_NUM; // the chip is still sending the last reply to this one
static uint16_t replySince;

void MgsModbus::sendReply(EthernetClient& client, const uint8_t* data, int length)
{
  replySocket = client.getSocketNumber();
  replySince = millis();
  Ethernet.socketBufferData(replySocket, 0, data, length);
  SPI.beginTransaction(SPI_ETHERNET_SETTINGS);
  W5100.writeSnIR(replySocket, SnIR::SEND_OK);
  W5100.execCmdSn(replySocket, Sock_SEND);
  SPI.endTransaction();
}

// Nothing else is read before the last reply is gone, a client which has not taken it in a second is disconnected
bool MgsModbus::replyWaiting()
{
  if (replySocket == MAX_SOCK_NUM) return false;
  SPI.beginTransaction(SPI_ETHERNET_SETTINGS);
  bool sent = W5100.readSnIR(replySocket) & SnIR::SEND_OK;
  SPI.endTransaction();
  uint8_t s = Ethernet.socketStatus(replySocket);
  if (!sent && (s == SnSR::ESTABLISHED || s == SnSR::CLOSE_WAIT)) {
    if ((uint16_t)millis() - replySince < 1000) return true;
    Ethernet.socketClose(replySocket);
  }
  replySocket = MAX_SOCK_NUM;
  return false;
}

void MgsModbus::MbsRun()
{  
  if (replyWaiting()) return;
  //****************** Read from socket ****************
  EthernetClient client = MbsSingle ? singleClient() : MbServer.available();
  if(client.available())
  {
    if (MbsFilter && !MbsFilter(client.remoteIP())) {client.stop(); return;}
    delay(10);
    int i = client.read(MbsByteArray, sizeof(MbsByteArray));
    // Incomplete or too long request or registers outside of MbData - close the connection
    if (i < 12 || client.available() || !MbsRequestValid(i)) {client.stop(); return;}
    MbsFC = SetFC(MbsByteArray[7]);  //Byte 7 of request is FC
    // The filter is asked only about writes, the sketch counts them as commands
    if (MbsWriteFilter && (MbsFC == MB_FC_WRITE_COIL || MbsFC == MB_FC_WRITE_REGISTER
        || MbsFC == MB_FC_WRITE_MULTIPLE_COILS || MbsFC == MB_FC_WRITE_MULTIPLE_REGISTERS) && !MbsWriteFilter()) {
      MbsByteArray[4] = 0;
      MbsByteArray[5] = 3;
      MbsByteArray[7] |= 0x80;
      MbsByteArray[8] = 6;
      sendReply(client, MbsByteArray, 9);
      MbsFC = MB_FC_NONE;
    }
  } else if (!MbsSingle) client.stop();
  int Start, WordDataLength, ByteDataLength, CoilDataLength, MessageLength;
  //****************** Read Coils (1 & 2) **********************
  if(MbsFC == MB_FC_READ_COILS || MbsFC == MB_FC_READ_DISCRETE_INPUT) {
    Start = word(MbsByteArray[8],MbsByteArray[9]);
    CoilDataLength = word(MbsByteArray[10],MbsByteArray[11]);
    ByteDataLength = CoilDataLength / 8;
    if(ByteDataLength * 8 < CoilDataLength) ByteDataLength++;      
    CoilDataLength = ByteDataLength * 8;
    MbsByteArray[5] = ByteDataLength + 3; //Number of bytes after this one.
    MbsByteArray[8] = ByteDataLength;     //Number of bytes after this one (or number of bytes of data).
    for(int i = 0; i < ByteDataLength ; i++)
    {
      MbsByteArray[9 + i] = 0; // To get all remaining not written bits zero
      for(int j = 0; j < 8; j++)
      {
        bitWrite(MbsByteArray[9 + i], j, GetBit(Start + i * 8 + j));
      }
    }
    MessageLength = ByteDataLength + 9;
  }
  //****************** Read Registers (3 & 4) ******************
  if(MbsFC == MB_FC_READ_REGISTERS || MbsFC == MB_FC_READ_INPUT_REGISTER) {
    Start = word(MbsByteArray[8],MbsByteArray[9]);
    WordDataLength = word(MbsByteArray[10],MbsByteArray[11]);
    ByteDataLength = WordDataLength * 2;
    MbsByteArray[5] = ByteDataLength + 3; //Number of bytes after this one.
    MbsByteArray[8] = ByteDataLength;     //Number of bytes after this one (or number of bytes of data).
    for(int i = 0; i < WordDataLength; i++)
    {
      MbsByteArray[ 9 + i * 2] = highByte(MbData[Start + i]);
      MbsByteArray[10 + i * 2] =  lowByte(MbData[Start + i]);
    }
    MessageLength = ByteDataLength + 9;
  }
  //****************** Write Coil (5) **********************
  if(MbsFC == MB_FC_WRITE_COIL) {
    Start = word(MbsByteArray[8],MbsByteArray[9]);
    if (word(MbsByteArray[10],MbsByteArray[11]) == 0xFF00){SetBit(Start,true);}
    if (word(MbsByteArray[10],MbsByteArray[11]) == 0x0000){SetBit(Start,false);}
    MbsByteArray[5] = 6; //Number of bytes after this one.
    MessageLength = 12;
  } 
  //****************** Write Register (6) ******************
  if(MbsFC == MB_FC_WRITE_REGISTER) {
    Start = word(MbsByteArray[8],MbsByteArray[9]);
    MbData[Start] = word(MbsByteArray[10],MbsByteArray[11]);
    MbsByteArray[5] = 6; //Number of bytes after this one.
    MessageLength = 12;
  }
  //****************** Write Multiple Coils (15) **********************
  if(MbsFC == MB_FC_WRITE_MULTIPLE_COILS) {
    Start = word(MbsByteArray[8],MbsByteArray[9]);
    CoilDataLength = word(MbsByteArray[10],MbsByteArray[11]);
    MbsByteArray[5] = 6;
    for(int i = 0; i < CoilDataLength; i++)
    {
      SetBit(Start + i,bitRead(MbsByteArray[13 + (i/8)],i-((i/8)*8)));
    }
    MessageLength = 12;
  }  
  //****************** Write Multiple Registers (16) ******************
  if(MbsFC == MB_FC_WRITE_MULTIPLE_REGISTERS) {
    Start = word(MbsByteArray[8],MbsByteArray[9]);
    WordDataLength = word(MbsByteArray[10],MbsByteArray[11]);
    ByteDataLength = WordDataLength * 2;
    MbsByteArray[5] = 6;
    for(int i = 0; i < WordDataLength; i++)
    {
      MbData[Start + i] =  word(MbsByteArray[ 13 + i * 2],MbsByteArray[14 + i * 2]);
    }
    MessageLength = 12;
  }
  if (MbsFC != MB_FC_NONE) sendReply(client, MbsByteArray, MessageLength);
  MbsFC = MB_FC_NONE;
}


//****************** ?? ******************
MB_FC MgsModbus::SetFC(int fc)
{
  MB_FC FC;
  FC = MB_FC_NONE;
  if(fc == 1) FC = MB_FC_READ_COILS;
  if(fc == 2) FC = MB_FC_READ_DISCRETE_INPUT;
  if(fc == 3) FC = MB_FC_READ_REGISTERS;
  if(fc == 4) FC = MB_FC_READ_INPUT_REGISTER;
  if(fc == 5) FC = MB_FC_WRITE_COIL;
  if(fc == 6) FC = MB_FC_WRITE_REGISTER;
  if(fc == 15) FC = MB_FC_WRITE_MULTIPLE_COILS;
  if(fc == 16) FC = MB_FC_WRITE_MULTIPLE_REGISTERS;
  return FC;
}

 
word MgsModbus::GetDataLen()
{
  return MbDataLen;
}
 
 
boolean MgsModbus::GetBit(word Number)
{
  int ArrayPos = Number / 16;
  int BitPos = Number - ArrayPos * 16;
  boolean Tmp = bitRead(MbData[ArrayPos],BitPos);
  return Tmp;
}


boolean MgsModbus::SetBit(word Number,boolean Data)
{
  int ArrayPos = Number / 16;
  int BitPos = Number - ArrayPos * 16;
  boolean Overrun = ArrayPos > MbDataLen * 16; // check for data overrun
  if (!Overrun){                 
    bitWrite(MbData[ArrayPos],BitPos,Data);
  } 
  return Overrun;
}

