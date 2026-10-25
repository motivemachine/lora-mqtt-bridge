#pragma once
#include "mqtt_client.h"
namespace mqtt_output {
inline int state(esp_mqtt_client_handle_t client,const char* topic,const char* data,bool retain=false) {
  // ESP-MQTT enqueue drops QoS-0 messages unless store=true, even while connected.
  // This is an outbound state queue, separate from the expiring motion-command queue.
  return esp_mqtt_client_enqueue(client,topic,data,0,0,retain,true);
}
}
