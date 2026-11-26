#pragma once
#include "mqtt_client.h"
namespace mqtt_output {
// Initialize once before starting the MQTT client. Network writes run in a
// dedicated task so a slow broker cannot block LoRa polling or local controls.
void begin(esp_mqtt_client_handle_t client);
void connection(bool connected);
void refresh();
// Non-blocking latest-value update. No FIFO of obsolete ON/OFF snapshots and
// no stored QoS-0 MQTT outbox messages. Returns 0 when accepted, -1 on failure.
int state(esp_mqtt_client_handle_t client,const char* topic,const char* data,bool retain=false);
}
