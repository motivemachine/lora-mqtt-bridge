#pragma once
#include "gate_protocol.h"

// RAM-only history of MQTT commands accepted for radio transmission.
class LastIssuedCommand {
 public:
  const char* value() const { return value_; }
  void accepted(uint8_t op) {
    switch (op) {
      case protocol::Open: value_="OPEN"; break;
      case protocol::Close: value_="CLOSE"; break;
      case protocol::Toggle: value_="TOGGLE"; break;
      case protocol::Status: value_="STATUS"; break;
      default: break;
    }
  }
 private:
  const char* value_="NONE";
};
