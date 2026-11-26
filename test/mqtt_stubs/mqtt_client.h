#pragma once
using esp_mqtt_client_handle_t=void*;
int esp_mqtt_client_publish(esp_mqtt_client_handle_t,const char*,const char*,int,int,int);
