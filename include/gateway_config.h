#pragma once
#include <stdint.h>
#ifndef GATEWAY_BAND
#error Select gateway_433 or gateway_915
#endif
#ifndef LORA_FREQUENCY_HZ
#error Select a radio frequency
#endif
namespace gateway {
constexpr int sck=19, miso=20, mosi=18, cs=23, reset=22;
// DIO0 is unconnected in the supplied PCB: the driver polls radio IRQ registers.
constexpr uint32_t frequency=LORA_FREQUENCY_HZ;
constexpr bool gate_enabled=(GATEWAY_BAND==433);
constexpr uint32_t stale_ms=150UL*60*1000; // allow two missed hourly check-ins
constexpr uint32_t command_ttl_ms=2000;
constexpr const char* command="property/gate/set";
constexpr const char* telemetry="property/gate/telemetry";
constexpr const char* state="property/gate/state";
constexpr const char* availability="property/gate/availability";
constexpr const char* battery_availability="property/gate/battery/availability";
constexpr const char* result="property/gate/command_result";
}
