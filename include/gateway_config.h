#pragma once
#ifndef GATEWAY_BAND
#error Select gateway_433 or gateway_915 in PlatformIO
#endif
#ifndef LORA_FREQUENCY_HZ
#error Radio frequency must be provided by the build environment
#endif
namespace gateway {
constexpr unsigned long radio_frequency_hz = LORA_FREQUENCY_HZ;
constexpr bool radio_transmit_enabled = false;
}
