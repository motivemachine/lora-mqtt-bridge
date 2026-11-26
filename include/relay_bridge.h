#pragma once
#include <stdio.h>
#include <string.h>
#include "relay_protocol.h"
namespace relay_bridge {
// Register each additional uniquely programmed relay board here in a future
// multi-node extension. This first implementation targets ONLY node 0x15.
constexpr uint8_t address=0x15;
constexpr uint32_t stale_ms=45UL*60*1000, ack_timeout_ms=2000;
constexpr uint32_t receive_window_ms=150;
constexpr const char* base="property/relay/15";
constexpr const char* status_command="property/relay/15/set";
constexpr const char* relay1_command="property/relay/15/relay1/set";
constexpr const char* relay2_command="property/relay/15/relay2/set";
constexpr const char* availability="property/relay/15/availability";
constexpr const char* temperature_availability="property/relay/15/temperature/availability";
constexpr const char* telemetry="property/relay/15/telemetry";
constexpr const char* command_result="property/relay/15/command_result";
constexpr const char* temperature="property/relay/15/temperature";
struct Request { uint8_t op,mask,values; uint32_t at,generation; };
inline bool exact(const char* value,int n,const char* expected) {
  return value && n==int(strlen(expected)) && !memcmp(value,expected,n);
}
inline bool commandTopic(const char* topic,int n) {
  return exact(topic,n,status_command) || exact(topic,n,relay1_command) || exact(topic,n,relay2_command);
}
inline bool parse(const char* topic,int tn,const char* data,int n,Request& out) {
  Request r={relay::Status,0,0,0,0};
  if (exact(topic,tn,status_command)) {
    if (!exact(data,n,"STATUS")) return false;
  } else {
    r.op=relay::Set;
    if (exact(topic,tn,relay1_command)) r.mask=1;
    else if (exact(topic,tn,relay2_command)) r.mask=2;
    else return false;
    if (exact(data,n,"ON")) r.values=r.mask;
    else if (!exact(data,n,"OFF")) return false;
  }
  out=r; return true;
}
struct Node {
  bool seen=false,have_temperature=false,pending=false,have_tx_completion=false;
  uint8_t states=0,next_sequence=0,pending_sequence=0,pending_mask=0,pending_values=0;
  uint32_t last_rx=0,last_temperature=0,rx_count=0,command_at=0,tx_completed_at=0;
  int rssi=0; float snr=0; int16_t temperature_tenths=0;
  const char* result="idle";
  bool alive(uint32_t now,bool radio) const { return radio && seen && uint32_t(now-last_rx)<stale_ms; }
  bool temperatureFresh(uint32_t now,bool radio) const {
    return radio && have_temperature && uint32_t(now-last_temperature)<stale_ms;
  }
  // Allow the relay's addressed reply and bridge event to finish before any
  // next bridge TX. This is RF turnaround, not an output/button debounce lock.
  void txFinished(uint32_t now) { have_tx_completion=true; tx_completed_at=now; }
  bool canSend(uint32_t now) const {
    return !have_tx_completion || uint32_t(now-tx_completed_at)>=receive_window_ms;
  }
  void sent(const Request& r,uint8_t sequence,uint32_t now) {
    pending=true; pending_sequence=sequence; pending_mask=r.mask; pending_values=r.values;
    command_at=now; result="transmitted_unconfirmed";
  }
  void tick(uint32_t now) {
    if (pending && uint32_t(now-command_at)>=ack_timeout_ms) { pending=false; result="timeout"; }
  }
  void txFailed() { if (pending) { pending=false; result="tx_failed"; } }
  bool receive(const uint8_t* bytes,size_t n,uint32_t now,int strength,float noise) {
    relay::Telemetry t;
    if (!relay::decodeTelemetry(bytes,n,address,t)) return false;
    if (t.opcode==relay::Temperature) {
      have_temperature=true; last_temperature=now; temperature_tenths=t.temperatureTenths;
    } else {
      seen=true; last_rx=now; states=t.states;
      if (t.opcode==relay::State && pending && t.sequence==pending_sequence) {
        pending=false;
        result=(states & pending_mask)==pending_values ? "confirmed" : "state_mismatch";
      }
    }
    ++rx_count; rssi=strength; snr=noise; return true;
  }
};
}
