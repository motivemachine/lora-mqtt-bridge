#pragma once

#include <stddef.h>
#include <stdint.h>

struct BridgeConfig {
  char ssid[33];
  char wifi_password[65];
  char mqtt_host[254];
  uint16_t mqtt_port;
  char mqtt_username[128];
  char mqtt_password[128];
  uint8_t ota_public_key[128];
  size_t ota_public_key_size;
};

// Prefer the USB provisioned partition. Existing secrets.h builds still work.
bool loadBridgeConfig(BridgeConfig& config);
