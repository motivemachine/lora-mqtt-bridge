#pragma once
#include <stddef.h>
#include <stdint.h>

namespace protocol {
constexpr uint8_t magic = 0xa7, version = 2, gate = 0x13, bridge = 0x25;
constexpr size_t max_frame = 12;
enum Opcode : uint8_t { Open=1, Close=2, Toggle=3, Status=4,
                       State=0x80, Fault=0x81, LowBattery=0x82, Health=0x83,
                       Environment=0x84 };
inline uint8_t crc(const uint8_t* p, size_t n) {
  uint8_t result=0;
  while (n--) {
    result ^= *p++;
    for (unsigned bit=0; bit<8; ++bit)
      result = (result & 128) ? uint8_t((result<<1)^7) : uint8_t(result<<1);
  }
  return result;
}
inline size_t encode(uint8_t* out, uint8_t dest, uint8_t source,
                     uint8_t seq, uint8_t op, const uint8_t* payload=nullptr, size_t n=0) {
  if (n>5 || (n && !payload)) return 0;
  out[0]=magic; out[1]=version; out[2]=dest; out[3]=source;
  out[4]=seq; out[5]=op;
  for (size_t i=0;i<n;++i) out[6+i]=payload[i];
  out[6+n]=crc(out,6+n);
  return 7+n;
}
struct Telemetry {
  uint8_t opcode=0, sequence=0, position=2, motion=0, fault=0;
  bool battery_valid=false, battery_low=false;
  uint16_t battery_mv=0, uptime_hours=0;
  int16_t temperature_tenths_c=0;
  uint16_t humidity_tenths_pct=0;
};
inline bool decode(const uint8_t* p, size_t n, Telemetry& out) {
  if (n<7 || n>max_frame || p[0]!=magic || p[1]!=version ||
      p[2]!=bridge || p[3]!=gate || crc(p,n-1)!=p[n-1]) return false;
  Telemetry t; t.opcode=p[5]; t.sequence=p[4];
  switch (t.opcode) {
    case State:
      if (n!=10 || p[6]>2 || p[7]>2 || p[8]>3) return false;
      t.position=p[6]; t.motion=p[7]; t.fault=p[8]; break;
    case Fault:
      if (n!=9 || p[6]<1 || p[6]>3 || p[7]>2) return false;
      t.fault=p[6]; t.position=p[7]; break;
    case LowBattery:
      if (n!=8 || p[6]>2) return false;
      t.position=p[6]; t.battery_low=true; break;
    case Health:
      if (n!=12 || (p[8]&~3)) return false;
      t.battery_mv=uint16_t(p[6]) | (uint16_t(p[7])<<8);
      t.battery_valid=p[8]&1; t.battery_low=p[8]&2;
      t.uptime_hours=uint16_t(p[9]) | (uint16_t(p[10])<<8);
      if ((!t.battery_valid && (t.battery_mv || t.battery_low)) ||
          (t.battery_valid && (t.battery_mv<1000 || t.battery_mv>32000))) return false;
      break;
    case Environment:
      if (n!=11) return false;
      t.temperature_tenths_c=int16_t(uint16_t(p[6]) | (uint16_t(p[7])<<8));
      t.humidity_tenths_pct=uint16_t(p[8]) | (uint16_t(p[9])<<8);
      if (t.temperature_tenths_c < -400 || t.temperature_tenths_c > 850 ||
          t.humidity_tenths_pct > 1000) return false;
      break;
    default: return false;
  }
  out=t; return true;
}
}
