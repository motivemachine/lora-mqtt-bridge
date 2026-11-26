#pragma once
#include <stddef.h>
#include <stdint.h>

// Same envelope/CRC as the gate, with relay-specific opcodes and payloads.
namespace relay {
constexpr uint8_t Magic = 0xa7, Version = 2, Bridge = 0x25;
constexpr uint8_t Set = 0x10, Status = 0x04, State = 0x90, Event = 0x91, Temperature = 0x93;
constexpr size_t MaxFrame = 9;
constexpr uint32_t SequenceIdleMs = 5000;
struct Command { uint8_t sequence, opcode, mask, values; };
inline uint8_t crc(const uint8_t* p, size_t n) {
  uint8_t result = 0;
  while (n--) {
    result ^= *p++;
    for (uint8_t bit = 0; bit < 8; ++bit)
      result = (result & 128) ? uint8_t((result << 1) ^ 7) : uint8_t(result << 1);
  }
  return result;
}
inline bool decode(const uint8_t* p, size_t n, uint8_t address, Command& out, uint8_t source = Bridge) {
  if (n < 7 || n > MaxFrame || p[0] != Magic || p[1] != Version ||
      p[2] != address || p[3] != source || crc(p, n - 1) != p[n - 1]) return false;
  Command c = {p[4], p[5], 0, 0};
  if (c.opcode == Set) {
    if (n != 9 || p[6] == 0 || (p[6] & ~3u) || (p[7] & ~p[6])) return false;
    c.mask = p[6]; c.values = p[7];
  } else if (c.opcode != Status || n != 7) return false;
  out = c;
  return true;
}
inline uint8_t apply(uint8_t current, const Command& c) {
  return uint8_t((current & ~c.mask) | c.values);
}
inline size_t encodeCommand(uint8_t* out, uint8_t address, uint8_t seq,
                            uint8_t op, uint8_t mask = 0, uint8_t values = 0,
                            uint8_t source = Bridge) {
  if (op != Set && op != Status) return 0;
  if (op == Set && (!mask || (mask & ~3u) || (values & ~mask))) return 0;
  out[0]=Magic; out[1]=Version; out[2]=address; out[3]=source;
  out[4]=seq; out[5]=op;
  const size_t n = op == Set ? 9 : 7;
  if (op == Set) { out[6]=mask; out[7]=values; }
  out[n-1]=crc(out,n-1);
  return n;
}
inline void encodeState(uint8_t* out, uint8_t address, uint8_t sequence, uint8_t states,
                        uint8_t opcode = State, uint8_t destination = Bridge) {
  out[0]=Magic; out[1]=Version; out[2]=destination; out[3]=address;
  out[4]=sequence; out[5]=opcode; out[6]=states & 3;
  out[7]=crc(out,7);
}
struct Telemetry { uint8_t opcode, sequence, states; int16_t temperatureTenths; };
inline bool decodeTelemetry(const uint8_t* p, size_t n, uint8_t address, Telemetry& out) {
  if (n < 8 || n > MaxFrame || p[0]!=Magic || p[1]!=Version ||
      p[2]!=Bridge || p[3]!=address || crc(p,n-1)!=p[n-1]) return false;
  Telemetry t = {p[5],p[4],0,0};
  if (t.opcode==State || t.opcode==Event) {
    if (n!=8 || (p[6] & ~3u)) return false;
    t.states=p[6];
  } else if (t.opcode==Temperature) {
    if (n!=9) return false;
    t.temperatureTenths=int16_t(uint16_t(p[6]) | uint16_t(p[7])<<8);
    if (t.temperatureTenths < -400 || t.temperatureTenths > 1250) return false;
  } else return false;
  out=t; return true;
}

enum class Decision { New, Duplicate, Reject };
class SequenceGuard {
 public:
  Decision accept(const Command& c, uint32_t now) {
    if (valid && uint32_t(now - acceptedAt) < SequenceIdleMs) {
      const uint8_t advance = uint8_t(c.sequence - last.sequence);
      if (!advance) {
        return c.opcode == last.opcode && c.mask == last.mask && c.values == last.values
            ? Decision::Duplicate : Decision::Reject;
      }
      if (advance >= 128) return Decision::Reject; // old/out-of-order frame
    }
    valid = true; last = c; acceptedAt = now;
    return Decision::New;
  }
 private:
  bool valid = false;
  Command last = {};
  uint32_t acceptedAt = 0;
};

// Require a stable release before accepting a press, including at startup.
class Debounce {
 public:
  bool update(bool pressed, uint32_t now) {
    if (!initialized) { initialized = true; raw = pressed; changedAt = now; }
    if (pressed != raw) { raw = pressed; changedAt = now; }
    if (uint32_t(now - changedAt) < 45) return false;
    if (!raw) { armed = true; return false; }
    if (!armed) return false;
    armed = false;
    return true;
  }
 private:
  bool initialized = false, raw = false, armed = false;
  uint32_t changedAt = 0;
};
}
