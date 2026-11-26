#pragma once
using esp_mqtt_client_handle_t=void*;
int esp_mqtt_client_get_outbox_size(esp_mqtt_client_handle_t);
int esp_mqtt_client_enqueue(esp_mqtt_client_handle_t,const char*,const char*,int,int,int,bool);
