#include "mqtt_output.h"
#include <stdlib.h>
#include "latest_mqtt_state.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_log.h"
namespace {
LatestMqttState latest;
LatestMqttActivity activities;
bool prefer_activity=false;
SemaphoreHandle_t mutex=nullptr;
TaskHandle_t worker=nullptr;
esp_mqtt_client_handle_t client=nullptr;
bool online=false;
constexpr unsigned PublisherStackBytes=24576;
constexpr unsigned OutboxCheckMs=25;
static_assert(PublisherStackBytes>=sizeof(LatestMqttActivity::Message)+6144,
              "Publisher requires activity snapshot plus transport stack headroom");
void lock() { const BaseType_t taken=xSemaphoreTake(mutex,portMAX_DELAY); if (taken!=pdTRUE) abort(); }
void unlock() { xSemaphoreGive(mutex); }
bool publishOne() {
  // Defer while ESP-MQTT owns a packet (including discovery). Only this
  // worker admits state packets, so at most one state snapshot is queued.
  if (esp_mqtt_client_get_outbox_size(client)!=0) return false;
  LatestMqttActivity::Message message;
  bool activity_message=false;
  lock();
  bool ready=false;
  if (online) {
    if (prefer_activity && activities.take(message)) { activity_message=true; ready=true; }
    else if (latest.take(message)) ready=true;
    else if (activities.take(message)) { activity_message=true; ready=true; }
  }
  if (ready) prefer_activity=!activity_message;
  unlock();
  if (!ready) return false;
  lock(); const bool current=online && (activity_message?activities.current(message):latest.current(message)); unlock();
  if (!current) return true;
  // Use the same queued encoder as discovery. ESP-MQTT assembles complete
  // MQTT packets in its outbox, including payloads larger than its buffer.
  // No mailbox lock is held across the call into the MQTT client.
  if (esp_mqtt_client_enqueue(client,message.topic,message.data,0,0,message.retain,true)<0) {
    lock(); if (activity_message) activities.retry(message); else latest.retry(message); unlock();
    ESP_LOGW("mqtt_state","Publish failed; latest state remains pending");
    return false; // back off until next notification/tick, never spin
  }
  return true;
}
void publishTask(void*) {
  for (;;) {
    ulTaskNotifyTake(pdTRUE,pdMS_TO_TICKS(OutboxCheckMs));
    while (publishOne()) {}
  }
}
}
void mqtt_output::begin(esp_mqtt_client_handle_t handle) {
  if (!handle || client) abort();
  client=handle; mutex=xSemaphoreCreateMutex(); if (!mutex) abort();
  // ESP-MQTT may fragment large activity JSON; reserve stack for the 16 KiB
  // snapshot plus transport calls. Do not hide task creation in an assertion.
  const BaseType_t created=xTaskCreate(publishTask,"mqtt_state",PublisherStackBytes,nullptr,4,&worker);
  if (created!=pdPASS) abort();
}
void mqtt_output::connection(bool connected) {
  lock(); online=connected; latest.clear(); activities.clear(); unlock();
  if (connected) xTaskNotifyGive(worker);
}
void mqtt_output::refresh() {
  lock(); latest.refresh(); activities.refresh(); unlock(); xTaskNotifyGive(worker);
}
int mqtt_output::state(esp_mqtt_client_handle_t handle,const char* topic,const char* data,bool retain) {
  if (handle!=client || !mutex) return -1;
  const bool activity_topic=topic && (!strcmp(topic,"property/gate/activity") ||
      (strlen(topic)>25 && !strncmp(topic,"property/bridge/",16) &&
       !strcmp(topic+strlen(topic)-9,"/activity")));
  lock(); const int result=!online?-1:activity_topic?activities.put(topic,data,retain):latest.put(topic,data,retain); unlock();
  if (result==0) xTaskNotifyGive(worker);
  return result;
}
