#pragma once
#include <stddef.h>
#include <stdint.h>
#include <vector>
#include <assert.h>
#include <string.h>
#include "driver/gpio.h"
using RadioLibTime_t=unsigned long;
constexpr uint32_t RADIOLIB_NC=0xffffffff;
constexpr int RADIOLIB_ERR_NONE=0,RADIOLIB_ERR_TX_TIMEOUT=-5,RADIOLIB_ERR_CRC_MISMATCH=-7,RADIOLIB_ERR_LORA_HEADER_DAMAGED=-24;
class RadioLibHal {
 public:
 RadioLibHal(int,int,int,int,int,int) {}
 virtual void init() {}
 virtual void term() {}
 virtual void pinMode(uint32_t,uint32_t)=0;
 virtual void digitalWrite(uint32_t,uint32_t)=0;
 virtual uint32_t digitalRead(uint32_t)=0;
 virtual void attachInterrupt(uint32_t,void (*)(),uint32_t)=0;
 virtual void detachInterrupt(uint32_t)=0;
 virtual void delay(RadioLibTime_t)=0;
 virtual void delayMicroseconds(RadioLibTime_t)=0;
 virtual RadioLibTime_t millis()=0;
 virtual RadioLibTime_t micros()=0;
 virtual void yield()=0;
 virtual long pulseIn(uint32_t,uint32_t,RadioLibTime_t)=0;
 virtual void spiBegin()=0;
 virtual void spiBeginTransaction()=0;
 virtual void spiTransfer(uint8_t*,size_t,uint8_t*)=0;
 virtual void spiEndTransaction()=0;
 virtual void spiEnd()=0;
};
class Module {
 public:
 Module(RadioLibHal*,int cs,int irq,int reset,int busy) {
  assert(cs==8 && irq==14 && reset==12 && busy==13);
 }
};
extern int library_result,read_result,rx_starts,tx_starts;
extern std::vector<uint8_t> rx_bytes;
extern bool frozen;
class SX1262 {
 public:
 explicit SX1262(Module*) {}
 int16_t begin(float f,float bw,int sf,int cr,int sync,int power,int preamble,float tcxo,bool ldo) {
  assert(f==430 && bw==125 && sf==7 && cr==5 && sync==0x12 && power==17 && preamble==8 && tcxo==1.8f && !ldo);
  return library_result;
 }
 int16_t setDio2AsRfSwitch(bool enabled) { assert(enabled); return library_result; }
 int16_t setCRC(int n) { assert(n==0); return library_result; }
 int16_t invertIQ(bool invert) { assert(!invert); return library_result; }
 int16_t startReceive() { ++rx_starts; fake_pins[14]=0; frozen=false; return library_result; }
 int16_t startTransmit(const uint8_t*,size_t) { ++tx_starts; return library_result; }
 int16_t finishTransmit() { return library_result; }
 int16_t standby() { frozen=true; return library_result; }
 size_t getPacketLength() { assert(frozen); return rx_bytes.size(); }
 int16_t readData(uint8_t* out,size_t n) { memcpy(out,rx_bytes.data(),n); return read_result; }
 float getRSSI() { return -80; }
 float getSNR() { return 7.5; }
};
