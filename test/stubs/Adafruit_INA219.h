#pragma once
#include <stdint.h>
class Adafruit_INA219 {
 public:
 explicit Adafruit_INA219(uint8_t) {}
 float voltage=13.0f;
 bool begin() { return true; }
 void setCalibration_32V_2A() {}
 float getBusVoltage_V() { return voltage; }
 float getShuntVoltage_mV() { return 0; }
 float getCurrent_mA() { return 0; }
};
