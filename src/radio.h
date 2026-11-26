#pragma once
#include "radio_hal.h"
class Radio {
 public:
  Radio() : module_(&hal_,gateway::cs,gateway::dio1,gateway::reset,gateway::busy), radio_(&module_) {}
  bool begin();
  bool send(const uint8_t* bytes,size_t length);
  size_t receive(uint8_t* bytes,size_t capacity,int& rssi,float& snr);
  bool takeTxResult(uint8_t& op,bool& success);
  bool healthy() const { return ok_; }
  bool idle() const { return !ok_ || !transmitting_; }
 private:
  bool listen();
  bool check(int16_t result,const char* operation);
  RadioHal hal_;
  Module module_;
  SX1262 radio_;
  bool ok_=false,transmitting_=false;
  int64_t tx_at_=0;
  uint8_t tx_opcode_=0;
  bool tx_result_=false,tx_success_=false;
};
