#include "bridge_config.h"

#include <string.h>
#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"

#if __has_include("secrets.h")
#include "secrets.h"
#else
#include "secrets.example.h"
#endif

namespace {
constexpr char partition[] = "bridge_cfg";

template <size_t Size>
bool readString(nvs_handle_t nvs, const char* key, char (&out)[Size]) {
  size_t len = Size;
  return nvs_get_str(nvs, key, out, &len) == ESP_OK;
}
}

bool loadBridgeConfig(BridgeConfig& config) {
  config = {WIFI_SSID, WIFI_PASSWORD, MQTT_HOST, MQTT_PORT, MQTT_USERNAME, MQTT_PASSWORD, {}, 0};
  if (nvs_flash_init_partition(partition) == ESP_OK) {
    nvs_handle_t nvs;
    if (nvs_open_from_partition(partition, "bridge", NVS_READONLY, &nvs) == ESP_OK) {
      BridgeConfig provisioned{};
      const bool network_ok = readString(nvs, "ssid", provisioned.ssid) && provisioned.ssid[0] &&
          readString(nvs, "wifi_pass", provisioned.wifi_password) &&
          readString(nvs, "mqtt_host", provisioned.mqtt_host) && provisioned.mqtt_host[0] &&
          nvs_get_u16(nvs, "mqtt_port", &provisioned.mqtt_port) == ESP_OK && provisioned.mqtt_port &&
          readString(nvs, "mqtt_user", provisioned.mqtt_username) &&
          readString(nvs, "mqtt_pass", provisioned.mqtt_password);
      if (network_ok) {
        config = provisioned;
        ESP_LOGI("bridge_cfg", "Loaded USB provisioned network settings");
      } else {
        ESP_LOGW("bridge_cfg", "Incomplete network settings, using build configuration");
      }
      size_t key_size = sizeof(config.ota_public_key);
      if (nvs_get_blob(nvs, "ota_pub", config.ota_public_key, &key_size) == ESP_OK) {
        config.ota_public_key_size = key_size;
      }
      nvs_close(nvs);
    }
  }
  return strcmp(config.ssid, "CHANGE_ME") != 0;
}
