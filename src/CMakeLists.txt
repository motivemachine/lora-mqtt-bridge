idf_component_register(
  SRCS "main.cpp" "radio.cpp" "display.cpp" "discovery.cpp" "relay_discovery.cpp"
       "bridge_config.cpp" "bridge_ota.cpp" "activity.cpp" "mqtt_output.cpp"
  INCLUDE_DIRS "." "../include"
  REQUIRES freertos log driver esp_wifi esp_event esp_netif nvs_flash mqtt json esp_timer
           RadioLib app_update esp_app_format esp_http_server mbedtls)
