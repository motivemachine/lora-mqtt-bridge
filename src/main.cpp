#include <atomic>
#include <initializer_list>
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
#include "relay_bridge.h"
#include "radio.h"
#include "display.h"
#include "discovery.h"
#include "mqtt_output.h"
#include "last_issued_command.h"
#include "bridge_config.h"
#include "bridge_ota.h"
#include "activity.h"

namespace {
const char* tag="bridge";
uint32_t now_ms() { return uint32_t(esp_timer_get_time()/1000); }
esp_mqtt_client_handle_t mqtt=nullptr;
QueueHandle_t commands=nullptr, relay_commands=nullptr;
relay_bridge::Node relay_node;
bool relay_refresh=false, last_tx_relay=false;
uint32_t relay_generation=0;
std::atomic<bool> connected{false}, refresh{false};
std::atomic<uint32_t> generation{0};
std::atomic<bool> discovery_requested{false};
uint32_t discovery_attempt_at=0;
bool discovery_attempted=false;
struct Request { uint8_t op; uint32_t at, generation; };
char bridge_availability[80],client_id[64],bridge_activity_topic[128];
char last_tx_description[40];
Radio radio;
BridgeConfig network_config;
Display display;
PacketLog packet_log;
LastIssuedCommand last_command;
uint8_t sequence=0;
bool seen=false, have_state=false, have_battery=false, voltage_valid=false;
uint32_t last_rx=0,last_battery=0,rx_count=0;
uint8_t position=2,motion=0,fault=0;
bool battery_low=false;
uint16_t battery_mv=0,gate_uptime=0;
int rssi=0; float snr=0;
bool recently_sent=false;
uint32_t sent_at=0;
constexpr uint32_t quiet_after_command_ms=35000; // never send a second motion during a normal stroke

void publish(const char* topic,const char* data,bool retain=false) {
  if (connected.load() && mqtt_output::state(mqtt,topic,data,retain)<0)
    ESP_LOGW(tag,"MQTT latest-state update failed for %s",topic);
}
using activity::Node;
const char* gateOp(uint8_t op) {
  switch (op) {
    case protocol::Open: return "OPEN";
    case protocol::Close: return "CLOSE";
    case protocol::Toggle: return "TOGGLE";
    case protocol::Status: return "STATUS";
    default: return "invalid";
  }
}
void describeRelay(char* out,size_t cap,const relay_bridge::Request& request) {
  if (request.op==relay::Status) {
    snprintf(out,cap,"STATUS");
  } else {
    snprintf(out,cap,"output %u %s",request.mask==1?1u:2u,request.values?"ON":"OFF");
  }
}
void result(const char* value) { publish(gateway::result,value); }
void rejectGate(const char* reason,uint8_t op=0) {
  if (op) activity::record(Node::Gate,"MQTT %s %s",gateOp(op),reason);
  else activity::record(Node::Gate,"MQTT %s",reason);
  result(reason);
}
void rejectRelay(const char* reason) {
  activity::record(Node::Relay,"MQTT %s",reason);
  publish(relay_bridge::command_result,reason);
}
void publishActivity() {
  for (bool gate_only : {false,true}) {
    char* data=activity::payload(gate_only);
    if (!data) continue; // The next periodic report retries.
    publish(gate_only?activity::gate_topic:bridge_activity_topic,data);
    cJSON_free(data);
  }
}
bool publishDiscovery(char* payload,const char* topic) {
  const bool queued=payload && esp_mqtt_client_enqueue(mqtt,topic,payload,0,1,true,true)>=0;
  cJSON_free(payload);
  return queued;
}
bool publishDeviceDiscovery() {
  char topic[160];
  // Create/refresh the bridge record before its routed devices use it.
  if (!discovery::bridge_topic(topic,sizeof(topic),client_id) ||
      !publishDiscovery(discovery::build_bridge(client_id,bridge_availability),topic)) return false;
  if (!discovery::topic(topic,sizeof(topic),client_id) ||
      !publishDiscovery(discovery::build(client_id,bridge_availability),topic)) return false;
  return discovery::topic(topic,sizeof(topic),"lora-relay-15") &&
      publishDiscovery(discovery::build_relay(client_id,bridge_availability),topic);
}
void reportRelay() {
  if (!connected.load() || !gateway::gate_enabled) return;
  const uint32_t now=now_ms();
  const bool alive=relay_node.alive(now,radio.healthy());
  publish(relay_bridge::availability,alive?"online":"offline",true);
  publish(relay_bridge::temperature_availability,
          relay_node.temperatureFresh(now,radio.healthy())?"online":"offline",true);
  publish(relay_bridge::command_result,relay_node.result);
  if (alive) {
    publish("property/relay/15/relay1/state",relay_node.states & 1 ? "ON":"OFF");
    publish("property/relay/15/relay2/state",relay_node.states & 2 ? "ON":"OFF");
  }
  if (relay_node.temperatureFresh(now,radio.healthy())) {
    char temperature[24]; snprintf(temperature,sizeof(temperature),"%.1f",relay_node.temperature_tenths/10.0);
    publish(relay_bridge::temperature,temperature);
  }
  cJSON* j=cJSON_CreateObject(); if (!j) return;
  cJSON_AddStringToObject(j,"state_basis","commanded_output");
  if (relay_node.seen) cJSON_AddNumberToObject(j,"last_seen_age_s",uint32_t(now-relay_node.last_rx)/1000);
  else cJSON_AddNullToObject(j,"last_seen_age_s");
  cJSON_AddNumberToObject(j,"received_packets",relay_node.rx_count);
  if (relay_node.rx_count) {
    cJSON_AddNumberToObject(j,"rssi",relay_node.rssi); cJSON_AddNumberToObject(j,"snr",relay_node.snr);
  } else { cJSON_AddNullToObject(j,"rssi"); cJSON_AddNullToObject(j,"snr"); }
  char* text=cJSON_PrintUnformatted(j);
  if (text) { publish(relay_bridge::telemetry,text); cJSON_free(text); }
  cJSON_Delete(j);
}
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
}
void mqtt_event(void*,esp_event_base_t,int32_t id,void* data) {
  auto e=static_cast<esp_mqtt_event_handle_t>(data);
  if (id==MQTT_EVENT_CONNECTED) {
    generation.fetch_add(1); mqtt_output::connection(true); connected=true;
    if (gateway::gate_enabled) {
      esp_mqtt_client_subscribe(mqtt,gateway::command,0);
      esp_mqtt_client_subscribe(mqtt,relay_bridge::status_command,0);
      esp_mqtt_client_subscribe(mqtt,relay_bridge::relay1_command,0);
      esp_mqtt_client_subscribe(mqtt,relay_bridge::relay2_command,0);
    }
    esp_mqtt_client_subscribe(mqtt,discovery::birth_topic,1);
    discovery_requested=true;
    refresh=true;
  } else if (id==MQTT_EVENT_DISCONNECTED) {
    connected=false; mqtt_output::connection(false); generation.fetch_add(1); xQueueReset(commands); xQueueReset(relay_commands);
  } else if (id==MQTT_EVENT_DATA && gateway::gate_enabled) {
    // HA birth causes metadata/state refresh only, never a LoRa command.
    if (discovery::online(e->topic,e->topic_len,e->data,e->data_len,e->total_data_len,e->current_data_offset)) {
      discovery_requested=true;
      mqtt_output::refresh();
      return;
    }
    if (relay_bridge::commandTopic(e->topic,e->topic_len)) {
      if (e->retain) { rejectRelay("rejected_retained"); return; }
      if (e->current_data_offset || e->data_len!=e->total_data_len) {
        rejectRelay("rejected_fragmented"); return;
      }
      relay_bridge::Request request;
      if (!relay_bridge::parse(e->topic,e->topic_len,e->data,e->data_len,request)) {
        rejectRelay("rejected_command"); return;
      }
      char action[24];
      describeRelay(action,sizeof(action),request);
      activity::record(Node::Relay,"MQTT RX %s",action);
      if (bridge_ota::commandsPaused()) {
        rejectRelay("rejected_busy"); return;
      }
      request.at=now_ms(); request.generation=generation.load();
      if (xQueueSend(relay_commands,&request,0)!=pdTRUE) rejectRelay("rejected_busy");
      return;
    }
    // Exact, single-fragment messages only; never truncate into a valid command.
    if (e->topic_len!=int(strlen(gateway::command)) ||
        memcmp(e->topic,gateway::command,e->topic_len)) return;
    if (e->retain) { rejectGate("rejected_retained"); return; }
    if (e->current_data_offset || e->data_len!=e->total_data_len) { rejectGate("rejected_fragmented"); return; }
    uint8_t op=0;
    if (e->data_len==4 && !memcmp(e->data,"OPEN",4)) op=protocol::Open;
    if (e->data_len==5 && !memcmp(e->data,"CLOSE",5)) op=protocol::Close;
    if (e->data_len==6 && !memcmp(e->data,"TOGGLE",6)) op=protocol::Toggle;
    if (e->data_len==6 && !memcmp(e->data,"STATUS",6)) op=protocol::Status;
    if (!op) { rejectGate("rejected_command"); return; }
    activity::record(Node::Gate,"MQTT RX %s",gateOp(op));
    if (bridge_ota::commandsPaused()) { rejectGate("rejected_busy",op); return; }
    Request request{op,now_ms(),generation.load()};
    if (xQueueSend(commands,&request,0)!=pdTRUE) rejectGate("rejected_busy",op);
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
  memcpy(wifi.sta.ssid, network_config.ssid, strlen(network_config.ssid));
  memcpy(wifi.sta.password, network_config.wifi_password, strlen(network_config.wifi_password));
  ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
  ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA,&wifi));
  ESP_ERROR_CHECK(esp_wifi_start());
  uint8_t mac[6]; ESP_ERROR_CHECK(esp_read_mac(mac,ESP_MAC_WIFI_STA));
  snprintf(client_id,sizeof(client_id),"lora-bridge-%d-%02x%02x%02x%02x%02x%02x",
           GATEWAY_BAND,mac[0],mac[1],mac[2],mac[3],mac[4],mac[5]);
  snprintf(bridge_availability,sizeof(bridge_availability),"property/bridge/%d/availability",GATEWAY_BAND);
  ESP_ERROR_CHECK(discovery::bridge_activity_topic(bridge_activity_topic,sizeof(bridge_activity_topic),client_id)
      ? ESP_OK : ESP_ERR_INVALID_SIZE);
  esp_mqtt_client_config_t cfg={};
  cfg.broker.address.hostname=network_config.mqtt_host; cfg.broker.address.port=network_config.mqtt_port;
  cfg.broker.address.transport=MQTT_TRANSPORT_OVER_TCP;
  cfg.credentials.client_id=client_id; cfg.credentials.username=network_config.mqtt_username[0]?network_config.mqtt_username:nullptr;
  cfg.credentials.authentication.password=network_config.mqtt_password[0]?network_config.mqtt_password:nullptr;
  cfg.session.protocol_ver=MQTT_PROTOCOL_V_3_1_1;
  cfg.session.disable_clean_session=false; cfg.session.keepalive=30;
  cfg.session.last_will.topic=bridge_availability; cfg.session.last_will.msg="offline";
  cfg.session.last_will.qos=1; cfg.session.last_will.retain=true;
  cfg.network.timeout_ms=3000;
  mqtt=esp_mqtt_client_init(&cfg);
  ESP_ERROR_CHECK(mqtt?ESP_OK:ESP_FAIL);
  mqtt_output::begin(mqtt);
  ESP_ERROR_CHECK(esp_mqtt_client_register_event(mqtt,MQTT_EVENT_ANY,mqtt_event,nullptr));
  ESP_ERROR_CHECK(esp_mqtt_client_start(mqtt));
}
bool send(uint8_t op) {
  if (!relay_node.canSend(now_ms())) return false;
  uint8_t bytes[protocol::max_frame];
  size_t n=protocol::encode(bytes,protocol::gate,protocol::bridge,sequence++,op);
  const bool started=radio.send(bytes,n);
  if (started) {
    last_tx_relay=false;
    snprintf(last_tx_description,sizeof(last_tx_description),"%s (#%u)",gateOp(op),unsigned(bytes[4]));
    ESP_LOG_BUFFER_HEX_LEVEL("lora_tx",bytes,n,ESP_LOG_INFO);
  }
  return started;
}
bool sendRelay(const relay_bridge::Request& request) {
  uint8_t bytes[relay::MaxFrame];
  const uint8_t seq=relay_node.next_sequence;
  const size_t n=relay::encodeCommand(bytes,relay_bridge::address,seq,request.op,request.mask,request.values);
  if (!n || !radio.send(bytes,n)) return false;
  ++relay_node.next_sequence; last_tx_relay=true; relay_refresh=false;
  char action[24];
  describeRelay(action,sizeof(action),request);
  snprintf(last_tx_description,sizeof(last_tx_description),"%s (#%u)",action,unsigned(seq));
  relay_node.sent(request,seq,now_ms());
  ESP_LOG_BUFFER_HEX_LEVEL("relay_tx",bytes,n,ESP_LOG_INFO);
  return true;
}
}
extern "C" void app_main() {
  bridge_ota::beginTrial();
  esp_err_t err=nvs_flash_init();
  if (err==ESP_ERR_NVS_NO_FREE_PAGES || err==ESP_ERR_NVS_NEW_VERSION_FOUND) {
    ESP_ERROR_CHECK(nvs_flash_erase()); err=nvs_flash_init();
  }
  ESP_ERROR_CHECK(err);
  commands=xQueueCreate(1,sizeof(Request)); configASSERT(commands);
  relay_commands=xQueueCreate(4,sizeof(relay_bridge::Request)); configASSERT(relay_commands);
  display.begin();
  if (gateway::gate_enabled) {
    if (!radio.begin()) ESP_LOGE(tag,"Heltec SX1262 initialization failed: gate commands disabled");
  } else ESP_LOGW(tag,"915 MHz transport not selected; no gate commands or radio TX");
  if (!loadBridgeConfig(network_config)) {
    ESP_LOGE(tag,"Provision bridge network settings over USB before connecting");
    // Keep servicing the rollback deadline if an update lost its configuration.
    while (bridge_ota::commandsPaused()) {
      vTaskDelay(pdMS_TO_TICKS(1000));
      bridge_ota::observeHealth(false);
    }
    return;
  }
  start_network();
  const bool ota_ready = bridge_ota::startServer(network_config.ota_public_key,
                                                network_config.ota_public_key_size);
  uint32_t reported=now_ms(), activity_reported=reported;
  for (;;) {
    if (relay_generation!=generation.load()) {
      relay_generation=generation.load(); relay_node.pending=false;
      relay_node.result="idle"; relay_refresh=false;
    }
    const bool was_pending=relay_node.pending;
    relay_node.tick(now_ms());
    if (was_pending && !relay_node.pending) {
      activity::record(Node::Relay,"LoRa reply timeout (#%u)",unsigned(relay_node.pending_sequence));
      reportRelay();
    }
    // Do not commit new retained discovery metadata during an unconfirmed OTA trial.
    if (connected.load() && !bridge_ota::commandsPaused() && discovery_requested.load() &&
        (!discovery_attempted || uint32_t(now_ms()-discovery_attempt_at)>=1000)) {
      // Exchange before building so a new birth during publication is not lost.
      discovery_requested.exchange(false);
      discovery_attempted=true; discovery_attempt_at=now_ms();
      if (!publishDeviceDiscovery()) {
        discovery_requested=true; // retry allocation/queue failures
        ESP_LOGW(tag,"MQTT discovery publication failed; retrying");
      } else {
        ESP_LOGI(tag,"Home Assistant discovery queued for %s",client_id);
        report(); reportRelay(); publishActivity();
      }
    }
    if (refresh.exchange(false)) {
      publish(bridge_availability,"online",true);
      report(); reportRelay(); relay_refresh=true;
      // Read-only refresh once after MQTT reconnect; never replay a motion command.
      if (gateway::gate_enabled && (!recently_sent || now_ms()-sent_at>=quiet_after_command_ms))
        send(protocol::Status);
    }
    if (gateway::gate_enabled) {
      uint8_t bytes[protocol::max_frame];
      int rx_rssi=0; float rx_snr=0;
      size_t n=radio.receive(bytes,sizeof(bytes),rx_rssi,rx_snr);
      uint8_t sent_op; bool sent_ok;
      if (radio.takeTxResult(sent_op,sent_ok)) {
        activity::record(last_tx_relay?Node::Relay:Node::Gate,"LoRa TX %s %s",
                         last_tx_description,sent_ok?"sent":"failed");
        if (last_tx_relay) {
          packet_log.add(sent_ok?"TX R15 OK":"TX R15 FAILED",now_ms());
          relay_node.txFinished(now_ms());
          if (!sent_ok) relay_node.txFailed();
          reportRelay();
        } else packet_log.tx(sent_op,sent_ok,now_ms());
      }
      if (n) ESP_LOG_BUFFER_HEX_LEVEL("lora_rx",bytes,n,ESP_LOG_INFO);
      if (n && relay_node.receive(bytes,n,now_ms(),rx_rssi,rx_snr)) {
        packet_log.add(bytes[5]==relay::Temperature?"RX R15 TEMPERATURE":
                       (relay_node.states==0?"RX R15 OFF/OFF":relay_node.states==1?"RX R15 ON/OFF":
                        relay_node.states==2?"RX R15 OFF/ON":"RX R15 ON/ON"),now_ms());
        if (bytes[5]==relay::Temperature) {
          activity::record(Node::Relay,"LoRa RX TEMPERATURE %.1f C (#%u)",
                           relay_node.temperature_tenths/10.0,unsigned(bytes[4]));
        } else {
          activity::record(Node::Relay,"LoRa RX %s (#%u), output 1 %s, output 2 %s",
                           bytes[5]==relay::State?"STATE":"EVENT",unsigned(bytes[4]),
                           relay_node.states&1?"ON":"OFF",relay_node.states&2?"ON":"OFF");
        }
        reportRelay();
      }
      protocol::Telemetry t;
      if (n && protocol::decode(bytes,n,t)) {
        rssi=rx_rssi; snr=rx_snr;
        packet_log.rx(t,now_ms());
        activity::record(Node::Gate,"LoRa %s (#%u)",packet_log.lines[PacketLog::rows-1],
                         unsigned(t.sequence));
        seen=true; last_rx=now_ms(); ++rx_count;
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
      if (!radio.busy() && relay_node.canSend(now_ms()) && xQueueReceive(commands,&request,0)==pdTRUE) {
        if (!connected.load() || request.generation!=generation.load() ||
            now_ms()-request.at>gateway::command_ttl_ms) rejectGate("rejected_expired",request.op);
        else if (bridge_ota::commandsPaused()) rejectGate("rejected_busy",request.op);
        else if (!radio.healthy()) rejectGate("rejected_radio_offline",request.op);
        else if (recently_sent && now_ms()-sent_at<quiet_after_command_ms) rejectGate("rejected_busy",request.op);
        else if (request.op!=protocol::Status && (!seen || now_ms()-last_rx>=gateway::stale_ms)) rejectGate("rejected_gate_offline",request.op);
        else if (send(request.op)) {
          last_command.accepted(request.op);
          publish(gateway::last_command,last_command.value());
          result("transmitted_unconfirmed");
          if (request.op!=protocol::Status) {
            recently_sent=true; sent_at=now_ms();
            have_state=false; position=2; motion=0; // wait for gate-reported outcome
            report();
          }
        } else rejectGate("rejected_radio_busy",request.op);
      }
      // Relay commands use their own queue, sequence and result state. Gate
      // motion cooldown never blocks relay OFF (or other relay requests).
      if (!radio.busy() && relay_node.canSend(now_ms())) {
        relay_bridge::Request request;
        if (xQueueReceive(relay_commands,&request,0)==pdTRUE) {
          if (!connected.load() || request.generation!=generation.load() ||
              uint32_t(now_ms()-request.at)>gateway::command_ttl_ms) relay_node.result="rejected_expired";
          else if (bridge_ota::commandsPaused()) relay_node.result="rejected_busy";
          else if (!radio.healthy()) relay_node.result="rejected_radio_offline";
          else if (!sendRelay(request)) relay_node.result="rejected_radio_busy";
          if (strcmp(relay_node.result,"transmitted_unconfirmed")) {
            char action[24];
            describeRelay(action,sizeof(action),request);
            activity::record(Node::Relay,"MQTT %s %s",action,relay_node.result);
          }
          reportRelay();
        } else if (relay_refresh && !bridge_ota::commandsPaused() && connected.load() && radio.healthy()) {
          relay_bridge::Request refresh_request={relay::Status,0,0,now_ms(),generation.load()};
          if (sendRelay(refresh_request)) { relay_refresh=false; reportRelay(); }
        }
      }
    }
    const uint32_t now=now_ms();
    const bool periodic=now-reported>=10000;
    if (periodic) { reported=now; report(); reportRelay(); }
    if (connected.load() && (periodic || now-activity_reported>=1000)) {
      const bool changed=activity::takeChanged();
      if (periodic || changed) { activity_reported=now; publishActivity(); }
    }
    display.service(packet_log,now_ms());
    bridge_ota::observeHealth(ota_ready && connected.load() && radio.healthy());
    bridge_ota::rebootWhenIdle(!radio.busy() && !relay_node.pending &&
        (!recently_sent || now_ms() - sent_at >= quiet_after_command_ms));
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}
