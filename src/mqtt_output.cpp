#include "mqtt_output.h"
#include "latest_mqtt_state.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_log.h"
namespace {
LatestMqttState latest;
SemaphoreHandle_t mutex=nullptr;
TaskHandle_t worker=nullptr;
esp_mqtt_client_handle_t client=nullptr;
bool online=false;
void lock() { configASSERT(xSemaphoreTake(mutex,portMAX_DELAY)==pdTRUE); }
void unlock() { xSemaphoreGive(mutex); }
bool publishOne() {
  LatestMqttState::Message message;
  lock();
  const bool ready=online && latest.take(message);
  unlock();
  if (!ready) return false;
  lock(); const bool current=online && latest.current(message); unlock();
  if (!current) return true;
  // QoS 0 publish writes now; it does not store a historical outbox item.
  // A network stall affects only THIS task. Never hold our mutex during
  // MQTT calls: callbacks also update these latest-value mailboxes.
  if (esp_mqtt_client_publish(client,message.topic,message.data,0,0,message.retain)<0) {
    lock(); latest.retry(message); unlock();
    ESP_LOGW("mqtt_state","Publish failed; latest state remains pending");
    return false; // back off until next notification/tick, never spin
  }
  return true;
}
void publishTask(void*) {
  for (;;) {
    ulTaskNotifyTake(pdTRUE,pdMS_TO_TICKS(100));
    while (publishOne()) {}
  }
}
}
void mqtt_output::begin(esp_mqtt_client_handle_t handle) {
  configASSERT(handle && !client);
  client=handle; mutex=xSemaphoreCreateMutex(); configASSERT(mutex);
  configASSERT(xTaskCreate(publishTask,"mqtt_state",4096,nullptr,4,&worker)==pdPASS);
}
void mqtt_output::connection(bool connected) {
  lock(); online=connected; latest.clear(); unlock();
  if (connected) xTaskNotifyGive(worker);
}
void mqtt_output::refresh() {
  lock(); latest.refresh(); unlock(); xTaskNotifyGive(worker);
}
int mqtt_output::state(esp_mqtt_client_handle_t handle,const char* topic,const char* data,bool retain) {
  if (handle!=client || !mutex) return -1;
  lock(); const int result=online?latest.put(topic,data,retain):-1; unlock();
  if (result==0) xTaskNotifyGive(worker);
  return result;
}
