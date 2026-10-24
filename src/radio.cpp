#include "radio.h"
#include "gate_protocol.h"
#include "esp_log.h"

bool Radio::check(int16_t result,const char* operation) {
  if (result==RADIOLIB_ERR_NONE) return true;
  ESP_LOGE("sx1262","%s failed (%d); RF disabled until restart",operation,result);
  ok_=false;
  return false;
}
bool Radio::listen() {
  return check(radio_.startReceive(),"start receive");
}
bool Radio::begin() {
  // OLED and user LED stay off; Vext is active low and not the radio's power rail.
  hal_.pinMode(gateway::vext,1); hal_.digitalWrite(gateway::vext,1);
  hal_.pinMode(gateway::oled_reset,1); hal_.digitalWrite(gateway::oled_reset,0);
  hal_.pinMode(gateway::led,1); hal_.digitalWrite(gateway::led,0);
  // SX1262 private sync word 0x12 maps to on-air-compatible 0x1424.
  ok_=check(radio_.begin(gateway::frequency/1e6f,125.0,7,5,0x12,
                       gateway::tx_power_dbm,8,gateway::tcxo_voltage,false),"initialize");
  if (!ok_) return false;
  if (!check(radio_.setDio2AsRfSwitch(true),"RF switch") ||
      !check(radio_.setCRC(0),"disable hardware CRC") ||
      !check(radio_.invertIQ(false),"normal IQ")) return false;
  return listen();
}
bool Radio::send(const uint8_t* bytes,size_t n) {
  if (!ok_ || transmitting_ || !n || n>protocol::max_frame) return false;
  if (!check(radio_.startTransmit(bytes,n),"start transmit")) return false;
  transmitting_=true; tx_at_=esp_timer_get_time();
  return true;
}
size_t Radio::receive(uint8_t* out,size_t cap,int& rssi,float& snr) {
  if (!ok_) return 0;
  if (transmitting_) {
    if (hal_.digitalRead(gateway::dio1)) {
      if (!check(radio_.finishTransmit(),"finish transmit")) return 0;
      transmitting_=false; listen();
    } else if (esp_timer_get_time()-tx_at_>2000000) {
      radio_.standby(); transmitting_=false;
      check(RADIOLIB_ERR_TX_TIMEOUT,"transmit timeout"); // never retry movement
    }
    return 0;
  }
  if (!hal_.digitalRead(gateway::dio1)) return 0;
  // Freeze the FIFO before measuring it: a second continuous-RX packet must
  // not change the length between the bounds check and RadioLib readData().
  if (!check(radio_.standby(),"freeze received packet")) return 0;
  const size_t n=radio_.getPacketLength();
  if (!n || n>cap || n>protocol::max_frame) {
    // Restart reception to discard the complete oversized frame without truncation.
    listen(); return 0;
  }
  const int16_t result=radio_.readData(out,n);
  if (result==RADIOLIB_ERR_CRC_MISMATCH || result==RADIOLIB_ERR_LORA_HEADER_DAMAGED) {
    listen(); return 0;
  }
  if (!check(result,"read packet")) return 0;
  rssi=int(radio_.getRSSI()); snr=radio_.getSNR();
  if (!listen()) return 0;
  return n;
}
