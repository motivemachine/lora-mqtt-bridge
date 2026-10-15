#pragma once
#include <stddef.h>
#include <stdint.h>
#include "driver/spi_master.h"
class Radio {
 public:
  bool begin();
  bool send(const uint8_t* bytes, size_t length);
  size_t receive(uint8_t* bytes, size_t capacity, int& rssi, float& snr);
  bool healthy() const { return ok_; }
 private:
  uint8_t read(uint8_t address);
  void write(uint8_t address,uint8_t value);
  void listen();
  spi_device_handle_t device_=nullptr;
  bool ok_=false, transmitting_=false;
  int64_t tx_at_=0;
};
