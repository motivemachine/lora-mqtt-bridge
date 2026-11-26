#pragma once
#include "mqtt_client.h"
namespace mqtt_output {
// Initialize once before starting the MQTT client. A dedicated task feeds the
// MQTT outbox so broker backpressure stays off the LoRa polling path.
void begin(esp_mqtt_client_handle_t client);
void connection(bool connected);
void refresh();
// Latest-value update. The worker admits only one state message into the
// MQTT outbox at a time. Returns 0 when accepted, -1 on failure.
int state(esp_mqtt_client_handle_t client,const char* topic,const char* data,bool retain=false);
}
