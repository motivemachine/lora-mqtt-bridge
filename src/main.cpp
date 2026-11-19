#include <atomic>
#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "mqtt_client.h"
#include "nvs_flash.h"
#include "cJSON.h"
#include "gateway_config.h"
#include "gate_protocol.h"
#include "radio.h"
#include "display.h"
#include "discovery.h"
#include "mqtt_output.h"
#include "last_issued_command.h"
#if __has_include("secrets.h")
#include "secrets.h"
#else
#include "secrets.example.h"
#endif

namespace {
const char* tag="bridge";
uint32_t now_ms() { return uint32_t(esp_timer_get_time()/1000); }
esp_mqtt_client_handle_t mqtt=nullptr;
QueueHandle_t commands=nullptr;
std::atomic<bool> connected{false}, refresh{false};
std::atomic<uint32_t> generation{0};
std::atomic<bool> discovery_requested{false};
uint32_t discovery_attempt_at=0;
bool discovery_attempted=false;
struct Request { uint8_t op; uint32_t at, generation; };
char bridge_availability[80],client_id[64];
Radio radio;
Display display;
PacketLog packet_log;
LastIssuedCommand last_command;
uint8_t sequence=0;
bool seen=false, have_state=false, have_battery=false, voltage_valid=false;
bool have_environment=false;
uint32_t last_rx=0,last_battery=0,last_environment=0,rx_count=0;
uint8_t position=2,motion=0,fault=0;
bool battery_low=false;
uint16_t battery_mv=0,gate_uptime=0;
int16_t temperature_tenths_c=0;
uint16_t humidity_tenths_pct=0;
int rssi=0; float snr=0;
bool recently_sent=false;
uint32_t sent_at=0;
constexpr uint32_t quiet_after_command_ms=35000; // never send a second motion during a normal stroke

void publish(const char* topic,const char* data,bool retain=false) {
  if (connected.load() && mqtt_output::state(mqtt,topic,data,retain)<0)
    ESP_LOGW(tag,"MQTT state queue failed for %s",topic);
}
void result(const char* value) { publish(gateway::result,value); }
void report() {
  if (!connected.load() || !gateway::gate_enabled) return;
  publish(gateway::last_command,last_command.value());
  const uint32_t age=now_ms()-last_rx;
  const bool alive=radio.healthy() && seen && age<gateway::stale_ms;
  const bool battery_fresh=alive && have_battery && now_ms()-last_battery<gateway::stale_ms;
  publish(gateway::availability,alive?"online":"offline",true);
  publish("property/gate/state/availability",alive && have_state &&
          (position!=2 || motion!=0)?"online":"offline",true);
  publish(gateway::battery_availability,battery_fresh && voltage_valid?"online":"offline",true);
  publish("property/gate/low_battery/availability",battery_fresh?"online":"offline",true);
  const bool environment_fresh=radio.healthy() && have_environment && now_ms()-last_environment<gateway::stale_ms;
  publish("property/gate/environment/availability",environment_fresh?"online":"offline",true);
  if (alive && have_state) {
    const char* state=motion==1?"opening":motion==2?"closing":
                       position==1?"open":position==0?"closed":"unknown";
    publish(gateway::state,state);
  }
  cJSON* j=cJSON_CreateObject();
  if (!j) return;
  cJSON_AddStringToObject(j,"position_basis","inferred");
  cJSON_AddStringToObject(j,"position",have_state?(position==0?"closed":position==1?"open":"unknown"):"unknown");
  cJSON_AddStringToObject(j,"motion",motion==1?"opening":motion==2?"closing":"idle");
  if (have_state) cJSON_AddNumberToObject(j,"fault",fault); else cJSON_AddNullToObject(j,"fault");
  if (seen) cJSON_AddNumberToObject(j,"last_seen_age_s",age/1000); else cJSON_AddNullToObject(j,"last_seen_age_s");
  cJSON_AddNumberToObject(j,"received_packets",rx_count);
  cJSON_AddNumberToObject(j,"rssi",rssi); cJSON_AddNumberToObject(j,"snr",snr);
  if (battery_fresh && voltage_valid) cJSON_AddNumberToObject(j,"battery_voltage",battery_mv/1000.0);
  else cJSON_AddNullToObject(j,"battery_voltage");
  if (battery_fresh) cJSON_AddBoolToObject(j,"low_battery",battery_low);
  else cJSON_AddNullToObject(j,"low_battery");
  if (battery_fresh && voltage_valid) cJSON_AddNumberToObject(j,"gate_uptime_hours",gate_uptime);
  else cJSON_AddNullToObject(j,"gate_uptime_hours");
  char* text=cJSON_PrintUnformatted(j);
  if (text) { publish(gateway::telemetry,text); cJSON_free(text); }
  cJSON_Delete(j);
  if (environment_fresh) {
    cJSON* env=cJSON_CreateObject();
    if (env) {
      cJSON_AddNumberToObject(env,"temperature_c",temperature_tenths_c/10.0);
      cJSON_AddNumberToObject(env,"humidity",humidity_tenths_pct/10.0);
      char* payload=cJSON_PrintUnformatted(env);
      if (payload) { publish("property/gate/environment",payload); cJSON_free(payload); }
      cJSON_Delete(env);
    }
  }
}
void mqtt_event(void*,esp_event_base_t,int32_t id,void* data) {
  auto e=static_cast<esp_mqtt_event_handle_t>(data);
  if (id==MQTT_EVENT_CONNECTED) {
    generation.fetch_add(1); connected=true;
    if (gateway::gate_enabled) esp_mqtt_client_subscribe(mqtt,gateway::command,0);
    esp_mqtt_client_subscribe(mqtt,discovery::birth_topic,1);
    discovery_requested=true;
    refresh=true;
  } else if (id==MQTT_EVENT_DISCONNECTED) {
    connected=false; generation.fetch_add(1); xQueueReset(commands);
  } else if (id==MQTT_EVENT_DATA && gateway::gate_enabled) {
    // HA birth causes metadata/state refresh only, never a LoRa command.
    if (discovery::online(e->topic,e->topic_len,e->data,e->data_len,e->total_data_len,e->current_data_offset)) {
      discovery_requested=true;
      return;
    }
    // Exact, single-fragment messages only; never truncate into a valid command.
    if (e->topic_len!=int(strlen(gateway::command)) ||
        memcmp(e->topic,gateway::command,e->topic_len)) return;
    if (e->retain) { result("rejected_retained"); return; }
    if (e->current_data_offset || e->data_len!=e->total_data_len) { result("rejected_fragmented"); return; }
    uint8_t op=0;
    if (e->data_len==4 && !memcmp(e->data,"OPEN",4)) op=protocol::Open;
    if (e->data_len==5 && !memcmp(e->data,"CLOSE",5)) op=protocol::Close;
    if (e->data_len==6 && !memcmp(e->data,"TOGGLE",6)) op=protocol::Toggle;
    if (e->data_len==6 && !memcmp(e->data,"STATUS",6)) op=protocol::Status;
    if (!op) { result("rejected_command"); return; }
    Request request{op,now_ms(),generation.load()};
    if (xQueueSend(commands,&request,0)!=pdTRUE) result("rejected_busy");
  }
}
void wifi_event(void*,esp_event_base_t base,int32_t id,void*) {
  if (base==WIFI_EVENT && (id==WIFI_EVENT_STA_START || id==WIFI_EVENT_STA_DISCONNECTED))
    esp_wifi_connect();
}
void start_network() {
  ESP_ERROR_CHECK(esp_netif_init()); ESP_ERROR_CHECK(esp_event_loop_create_default());
  esp_netif_create_default_wifi_sta();
  wifi_init_config_t init=WIFI_INIT_CONFIG_DEFAULT(); ESP_ERROR_CHECK(esp_wifi_init(&init));
  ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT,ESP_EVENT_ANY_ID,wifi_event,nullptr));
  wifi_config_t wifi={};
  snprintf(reinterpret_cast<char*>(wifi.sta.ssid),sizeof(wifi.sta.ssid),"%s",WIFI_SSID);
  snprintf(reinterpret_cast<char*>(wifi.sta.password),sizeof(wifi.sta.password),"%s",WIFI_PASSWORD);
  ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
  ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA,&wifi));
  ESP_ERROR_CHECK(esp_wifi_start());
  uint8_t mac[6]; ESP_ERROR_CHECK(esp_read_mac(mac,ESP_MAC_WIFI_STA));
  snprintf(client_id,sizeof(client_id),"lora-bridge-%d-%02x%02x%02x%02x%02x%02x",
           GATEWAY_BAND,mac[0],mac[1],mac[2],mac[3],mac[4],mac[5]);
  snprintf(bridge_availability,sizeof(bridge_availability),"property/bridge/%d/availability",GATEWAY_BAND);
  esp_mqtt_client_config_t cfg={};
  cfg.broker.address.hostname=MQTT_HOST; cfg.broker.address.port=MQTT_PORT;
  cfg.broker.address.transport=MQTT_TRANSPORT_OVER_TCP;
  cfg.credentials.client_id=client_id; cfg.credentials.username=MQTT_USERNAME;
  cfg.credentials.authentication.password=MQTT_PASSWORD;
  cfg.session.protocol_ver=MQTT_PROTOCOL_V_3_1_1;
  cfg.session.disable_clean_session=false; cfg.session.keepalive=30;
  cfg.session.last_will.topic=bridge_availability; cfg.session.last_will.msg="offline";
  cfg.session.last_will.qos=1; cfg.session.last_will.retain=true;
  cfg.network.timeout_ms=3000;
  mqtt=esp_mqtt_client_init(&cfg);
  ESP_ERROR_CHECK(mqtt?ESP_OK:ESP_FAIL);
  ESP_ERROR_CHECK(esp_mqtt_client_register_event(mqtt,MQTT_EVENT_ANY,mqtt_event,nullptr));
  ESP_ERROR_CHECK(esp_mqtt_client_start(mqtt));
}
bool send(uint8_t op) {
  uint8_t bytes[protocol::max_frame];
  size_t n=protocol::encode(bytes,protocol::gate,protocol::bridge,sequence++,op);
  const bool started=radio.send(bytes,n);
  if (started) ESP_LOG_BUFFER_HEX_LEVEL("lora_tx",bytes,n,ESP_LOG_INFO);
  return started;
}
}
extern "C" void app_main() {
  esp_err_t err=nvs_flash_init();
  if (err==ESP_ERR_NVS_NO_FREE_PAGES || err==ESP_ERR_NVS_NEW_VERSION_FOUND) {
    ESP_ERROR_CHECK(nvs_flash_erase()); err=nvs_flash_init();
  }
  ESP_ERROR_CHECK(err);
  commands=xQueueCreate(1,sizeof(Request)); configASSERT(commands);
  display.begin();
  if (gateway::gate_enabled) {
    if (!radio.begin()) ESP_LOGE(tag,"Heltec SX1262 initialization failed: gate commands disabled");
  } else ESP_LOGW(tag,"915 MHz transport not selected; no gate commands or radio TX");
  if (!strcmp(WIFI_SSID,"CHANGE_ME")) {
    ESP_LOGE(tag,"Configure ignored include/secrets.h before connecting");
    return;
  }
  start_network();
  uint32_t reported=now_ms();
  for (;;) {
    if (connected.load() && discovery_requested.load() &&
        (!discovery_attempted || uint32_t(now_ms()-discovery_attempt_at)>=1000)) {
      // Exchange before building so a new birth during publication is not lost.
      discovery_requested.exchange(false);
      discovery_attempted=true; discovery_attempt_at=now_ms();
      char topic[160];
      char* payload=discovery::build(client_id,bridge_availability);
      const bool queued=payload && discovery::topic(topic,sizeof(topic),client_id) &&
        esp_mqtt_client_enqueue(mqtt,topic,payload,0,1,true,true)>=0;
      if (payload) cJSON_free(payload);
      if (!queued) {
        discovery_requested=true; // retry allocation/queue failures
        ESP_LOGW(tag,"MQTT discovery publication failed; retrying");
      } else {
        ESP_LOGI(tag,"Home Assistant discovery queued for %s",client_id);
        report();
      }
    }
    if (refresh.exchange(false)) {
      publish(bridge_availability,"online",true);
      report();
      // Read-only refresh once after MQTT reconnect; never replay a motion command.
      if (gateway::gate_enabled && (!recently_sent || now_ms()-sent_at>=quiet_after_command_ms))
        send(protocol::Status);
    }
    if (gateway::gate_enabled) {
      uint8_t bytes[protocol::max_frame];
      size_t n=radio.receive(bytes,sizeof(bytes),rssi,snr);
      uint8_t sent_op; bool sent_ok;
      if (radio.takeTxResult(sent_op,sent_ok)) packet_log.tx(sent_op,sent_ok,now_ms());
      if (n) ESP_LOG_BUFFER_HEX_LEVEL("lora_rx",bytes,n,ESP_LOG_INFO);
      protocol::Telemetry t;
      if (n && protocol::decode(bytes,n,t)) {
        packet_log.rx(t,now_ms());
        ++rx_count;
        if (t.opcode!=protocol::Environment) { seen=true; last_rx=now_ms(); }
        if (t.opcode==protocol::Environment) {
          have_environment=true; last_environment=now_ms();
          temperature_tenths_c=t.temperature_tenths_c;
          humidity_tenths_pct=t.humidity_tenths_pct;
        }
        if (t.opcode==protocol::State || t.opcode==protocol::Fault) {
          have_state=true; position=t.position; motion=t.motion; fault=t.fault;
        }
        if (t.opcode==protocol::Health) {
          have_battery=t.battery_valid; voltage_valid=t.battery_valid;
          battery_mv=t.battery_mv; battery_low=t.battery_low;
          gate_uptime=t.uptime_hours; last_battery=now_ms();
        } else if (t.opcode==protocol::LowBattery) {
          have_battery=true; voltage_valid=false; battery_low=true; last_battery=now_ms();
        }
        report();
      }
      Request request;
      if (xQueueReceive(commands,&request,0)==pdTRUE) {
        if (!connected.load() || request.generation!=generation.load() ||
            now_ms()-request.at>gateway::command_ttl_ms) result("rejected_expired");
        else if (!radio.healthy()) result("rejected_radio_offline");
        else if (recently_sent && now_ms()-sent_at<quiet_after_command_ms) result("rejected_busy");
        else if (request.op!=protocol::Status && (!seen || now_ms()-last_rx>=gateway::stale_ms)) result("rejected_gate_offline");
        else if (send(request.op)) {
          last_command.accepted(request.op);
          publish(gateway::last_command,last_command.value());
          result("transmitted_unconfirmed");
          if (request.op!=protocol::Status) {
            recently_sent=true; sent_at=now_ms();
            have_state=false; position=2; motion=0; // wait for gate-reported outcome
            report();
          }
        } else result("rejected_radio_busy");
      }
    }
    if (now_ms()-reported>=10000) { reported=now_ms(); report(); }
    display.service(packet_log,now_ms());
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}
