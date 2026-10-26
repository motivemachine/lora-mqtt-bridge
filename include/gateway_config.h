#pragma once
#include <stdint.h>
#ifndef GATEWAY_BAND
#error Select gateway_433 or gateway_915
#endif
#ifndef LORA_FREQUENCY_HZ
#error Select a radio frequency
#endif
namespace gateway {
constexpr int sck=9, miso=11, mosi=10, cs=8, reset=12;
constexpr int dio1=14, busy=13, vext=36, oled_reset=21, led=35;
constexpr float tcxo_voltage=1.8f;
constexpr int tx_power_dbm=17;
// Heltec WiFi LoRa 32 V3: DIO1 is polled; no external wiring/peripherals.
constexpr uint32_t frequency=LORA_FREQUENCY_HZ;
constexpr bool gate_enabled=(GATEWAY_BAND==433);
constexpr uint32_t stale_ms=150UL*60*1000; // allow two missed hourly check-ins
constexpr uint32_t command_ttl_ms=2000;
constexpr const char* command="property/gate/set";
constexpr const char* telemetry="property/gate/telemetry";
constexpr const char* state="property/gate/state";
constexpr const char* availability="property/gate/availability";
constexpr const char* battery_availability="property/gate/battery/availability";
constexpr const char* last_command="property/gate/last_issued_command";
constexpr const char* result="property/gate/command_result";
}
