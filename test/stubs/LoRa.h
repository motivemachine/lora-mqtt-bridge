#pragma once
#include <vector>
#include <stddef.h>
#include <stdint.h>
struct RadioMock {
 std::vector<uint8_t> incoming, outgoing;
 size_t cursor=0;
 void setPins(int,int,int) {}
 bool begin(long) { return true; }
 bool isTransmitting() { return false; }
 int parsePacket() { return incoming.size(); }
 int available() { return incoming.size()-cursor; }
 int read() { return incoming[cursor++]; }
 bool beginPacket() { outgoing.clear(); return true; }
 void write(const uint8_t* p,size_t n) { outgoing.assign(p,p+n); }
 void endPacket(bool) {}
 void setSpreadingFactor(int) {}
 void setSignalBandwidth(long) {}
 void setCodingRate4(int) {}
 void setPreambleLength(int) {}
 void setSyncWord(int) {}
 void disableCrc() {}
 void setTxPower(int) {}
};
static RadioMock LoRa;
