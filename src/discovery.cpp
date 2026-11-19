#include "discovery.h"
#include "gateway_config.h"
#include "cJSON.h"
#include <stdio.h>
namespace {
// Never publish a partial configuration if any allocation fails.
struct Builder {
  bool good=true;
  cJSON* object(cJSON* parent,const char* name) {
    cJSON* v=cJSON_CreateObject();
    if (!v || !parent || !cJSON_AddItemToObject(parent,name,v)) {
      cJSON_Delete(v); good=false; return nullptr;
    }
    return v;
  }
  void str(cJSON* j,const char* key,const char* value) {
    if (!j || !cJSON_AddStringToObject(j,key,value)) good=false;
  }
  void flag(cJSON* j,const char* key,bool value) {
    if (!j || !cJSON_AddBoolToObject(j,key,value)) good=false;
  }
  void num(cJSON* j,const char* key,int value) {
    if (!j || !cJSON_AddNumberToObject(j,key,value)) good=false;
  }
  void arrayString(cJSON* j,const char* key,const char* value) {
    cJSON* a=cJSON_CreateArray(); cJSON* v=cJSON_CreateString(value);
    if (!a || !v || !cJSON_AddItemToArray(a,v)) {
      cJSON_Delete(v); cJSON_Delete(a); good=false; return;
    }
    if (!j || !cJSON_AddItemToObject(j,key,a)) { cJSON_Delete(a); good=false; }
  }
  void availability(cJSON* j,const char* bridge,const char* extra) {
    cJSON* a=cJSON_CreateArray();
    if (!a || !j || !cJSON_AddItemToObject(j,"availability",a)) {
      cJSON_Delete(a); good=false; return;
    }
    const char* topics[]={bridge,extra};
    for (const char* t:topics) if (t) {
      cJSON* item=cJSON_CreateObject();
      if (!item || !cJSON_AddItemToArray(a,item)) { cJSON_Delete(item); good=false; continue; }
      str(item,"topic",t);
      str(item,"payload_available","online"); str(item,"payload_not_available","offline");
    }
    str(j,"availability_mode","all");
  }
  cJSON* entity(cJSON* components,const char* id,const char* key,const char* platform,
                const char* name,const char* bridge,const char* availability_topic) {
    cJSON* j=object(components,key); char unique[128];
    int n=snprintf(unique,sizeof(unique),"%s_%s",id,key);
    if (n<0 || n>=int(sizeof(unique))) good=false;
    str(j,"platform",platform); str(j,"unique_id",unique); str(j,"name",name);
    availability(j,bridge,availability_topic); num(j,"qos",0);
    return j;
  }
  cJSON* sensor(cJSON* components,const char* id,const char* key,const char* name,
               const char* bridge,const char* availability,const char* value_template,
               const char* unit=nullptr,const char* device_class=nullptr,bool diagnostic=true) {
    cJSON* j=entity(components,id,key,"sensor",name,bridge,availability);
    str(j,"state_topic",gateway::telemetry); str(j,"value_template",value_template);
    if (unit) str(j,"unit_of_measurement",unit);
    if (device_class) str(j,"device_class",device_class);
    if (diagnostic) str(j,"entity_category","diagnostic");
    return j;
  }
};
}
bool discovery::topic(char* out,size_t cap,const char* id) {
  int n=snprintf(out,cap,"%s/device/%s/config",prefix,id);
  return n>=0 && size_t(n)<cap;
}
char* discovery::build(const char* id,const char* bridge) {
  if (!id || !*id || !bridge || !*bridge) return nullptr;
  cJSON* root=cJSON_CreateObject(); if (!root) return nullptr;
  Builder b;
  cJSON* device=b.object(root,"device");
  b.arrayString(device,"identifiers",id);
  b.str(device,"name","Driveway Gate Bridge");
  b.str(device,"manufacturer","Heltec"); b.str(device,"model","WiFi LoRa 32 V3 / 433 MHz");
  b.str(device,"sw_version","heltec-discovery-v1");
  cJSON* origin=b.object(root,"origin");
  b.str(origin,"name","LoRa MQTT Bridge"); b.str(origin,"sw_version","heltec-discovery-v1");
  cJSON* components=b.object(root,"components");

  cJSON* j=b.entity(components,id,"gate","cover","Gate inferred",bridge,"property/gate/state/availability");
  b.str(j,"device_class","gate"); b.str(j,"command_topic",gateway::command);
  b.str(j,"state_topic",gateway::state); b.str(j,"payload_open","OPEN"); b.str(j,"payload_close","CLOSE");
  if (!j || !cJSON_AddNullToObject(j,"payload_stop")) b.good=false;
  b.flag(j,"optimistic",false); b.flag(j,"retain",false);
  b.str(j,"state_open","open"); b.str(j,"state_closed","closed");
  b.str(j,"state_opening","opening"); b.str(j,"state_closing","closing");

  // Explicit direction controls must remain usable with an unknown position.
  j=b.entity(components,id,"open","button","Gate open",bridge,gateway::availability);
  b.str(j,"command_topic",gateway::command); b.str(j,"payload_press","OPEN"); b.flag(j,"retain",false);
  b.str(j,"icon","mdi:gate-open");
  j=b.entity(components,id,"close","button","Gate close",bridge,gateway::availability);
  b.str(j,"command_topic",gateway::command); b.str(j,"payload_press","CLOSE"); b.flag(j,"retain",false);
  b.str(j,"icon","mdi:gate");
  j=b.entity(components,id,"toggle","button","Gate toggle",bridge,gateway::availability);
  b.str(j,"command_topic",gateway::command); b.str(j,"payload_press","TOGGLE"); b.flag(j,"retain",false);
  j=b.entity(components,id,"refresh","button","Gate refresh",bridge,nullptr);
  b.str(j,"command_topic",gateway::command); b.str(j,"payload_press","STATUS"); b.flag(j,"retain",false);

  j=b.sensor(components,id,"voltage","Gate battery voltage",bridge,gateway::battery_availability,
             "{{ value_json.battery_voltage }}","V","voltage",false);
  b.str(j,"state_class","measurement");
  j=b.entity(components,id,"low_battery","binary_sensor","Gate low battery",bridge,"property/gate/low_battery/availability");
  b.str(j,"device_class","battery"); b.str(j,"state_topic",gateway::telemetry);
  b.str(j,"value_template","{{ 'ON' if value_json.low_battery == true else 'OFF' }}");
  b.str(j,"payload_on","ON"); b.str(j,"payload_off","OFF");

  j=b.entity(components,id,"link","binary_sensor","Gate link",bridge,nullptr);
  b.str(j,"device_class","connectivity"); b.str(j,"state_topic",gateway::availability);
  b.str(j,"payload_on","online"); b.str(j,"payload_off","offline");
  b.str(j,"entity_category","diagnostic");

  b.sensor(components,id,"fault","Gate fault",bridge,gateway::availability,
           "{{ {0: 'none', 1: 'overcurrent', 2: 'low_drive_voltage', 3: 'sensor_missing'}.get(value_json.fault, 'unknown') }}");
  // Age remains useful after RF loss, but is unavailable before first reception.
  j=b.sensor(components,id,"age","Gate last seen age",bridge,nullptr,
           "{{ value_json.last_seen_age_s }}","s","duration");
  cJSON* valid_age=cJSON_CreateObject();
  cJSON* age_availability=j?cJSON_GetObjectItemCaseSensitive(j,"availability"):nullptr;
  if (!valid_age || !age_availability || !cJSON_AddItemToArray(age_availability,valid_age)) {
    cJSON_Delete(valid_age); b.good=false;
  } else {
    b.str(valid_age,"topic",gateway::telemetry);
    b.str(valid_age,"value_template","{{ 'online' if value_json.last_seen_age_s is not none else 'offline' }}");
  }
  b.sensor(components,id,"rssi","Gate RSSI",bridge,gateway::availability,
           "{{ value_json.rssi }}","dBm","signal_strength");
  b.sensor(components,id,"snr","Gate SNR",bridge,gateway::availability,
           "{{ value_json.snr }}","dB");
  b.sensor(components,id,"uptime","Gate uptime",bridge,gateway::battery_availability,
           "{{ value_json.gate_uptime_hours }}","h","duration");
  j=b.entity(components,id,"temperature","sensor","Gate temperature",bridge,
             "property/gate/environment/availability");
  b.str(j,"state_topic","property/gate/environment");
  b.str(j,"value_template","{{ value_json.temperature_c }}");
  b.str(j,"unit_of_measurement","°C"); b.str(j,"device_class","temperature");
  b.str(j,"state_class","measurement");
  j=b.entity(components,id,"humidity","sensor","Gate humidity",bridge,
             "property/gate/environment/availability");
  b.str(j,"state_topic","property/gate/environment");
  b.str(j,"value_template","{{ value_json.humidity }}");
  b.str(j,"unit_of_measurement","%"); b.str(j,"device_class","humidity");
  b.str(j,"state_class","measurement");
  j=b.sensor(components,id,"packets","Gate received packets",bridge,nullptr,
             "{{ value_json.received_packets }}");
  b.str(j,"icon","mdi:counter");
  j=b.entity(components,id,"command_result","sensor","Last issued command",bridge,nullptr);
  b.str(j,"state_topic",gateway::last_command); b.str(j,"entity_category","diagnostic");

  char* payload=b.good?cJSON_PrintUnformatted(root):nullptr;
  cJSON_Delete(root); return payload;
}
