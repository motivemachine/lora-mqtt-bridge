#include "discovery.h"
#include "relay_bridge.h"
#include "cJSON.h"
#include <stdio.h>
#include <initializer_list>
namespace {
struct Builder {
  bool ok=true;
  void text(cJSON* j,const char* k,const char* v) { if (!j || !cJSON_AddStringToObject(j,k,v)) ok=false; }
  void flag(cJSON* j,const char* k,bool v) { if (!j || !cJSON_AddBoolToObject(j,k,v)) ok=false; }
  cJSON* object(cJSON* parent,const char* key) {
    cJSON* j=cJSON_CreateObject();
    if (!parent || !j || !cJSON_AddItemToObject(parent,key,j)) { cJSON_Delete(j); ok=false; return nullptr; }
    return j;
  }
  void avail(cJSON* j,const char* bridge,const char* node) {
    cJSON* a=cJSON_CreateArray();
    if (!a || !j || !cJSON_AddItemToObject(j,"availability",a)) { cJSON_Delete(a); ok=false; return; }
    for (const char* t : {bridge,node}) if (t) {
      cJSON* v=cJSON_CreateObject();
      if (!v || !cJSON_AddItemToArray(a,v)) { cJSON_Delete(v); ok=false; continue; }
      text(v,"topic",t); text(v,"payload_available","online"); text(v,"payload_not_available","offline");
    }
    text(j,"availability_mode","all");
  }
  cJSON* entity(cJSON* parent,const char* id,const char* key,const char* platform,const char* name,
                const char* bridge,const char* extra) {
    cJSON* j=object(parent,key); char unique[160];
    const int n=snprintf(unique,sizeof(unique),"%s_%s",id,key);
    if (n<0 || n>=int(sizeof(unique))) ok=false;
    text(j,"platform",platform); text(j,"unique_id",unique); text(j,"name",name);
    avail(j,bridge,extra); return j;
  }
};
}
char* discovery::build_relay(const char* bridge_id,const char* bridge) {
  if (!bridge_id || !*bridge_id || !bridge || !*bridge) return nullptr;
  // Address is the stable device identity; moving to another bridge must not
  // create duplicate HA relay devices. All boards must have unique addresses.
  const char* id="lora-relay-15";
  Builder b; cJSON* root=cJSON_CreateObject(); if (!root) return nullptr;
  cJSON* device=b.object(root,"device");
  cJSON* ids=cJSON_CreateArray(); cJSON* identifier=cJSON_CreateString(id);
  if (!ids || !identifier || !cJSON_AddItemToArray(ids,identifier)) {
    cJSON_Delete(identifier); cJSON_Delete(ids); b.ok=false;
  } else if (!device || !cJSON_AddItemToObject(device,"identifiers",ids)) { cJSON_Delete(ids); b.ok=false; }
  b.text(device,"name","LoRa AC Relay 15"); b.text(device,"manufacturer","DIY");
  b.text(device,"model","AC Relay v1.1 / Arduino Nano"); b.text(device,"via_device",bridge_id);
  cJSON* origin=b.object(root,"origin"); b.text(origin,"name","LoRa MQTT Bridge");
  b.text(origin,"sw_version","heltec-relay-v1");
  cJSON* components=b.object(root,"components");
  for (unsigned i=1;i<=2;++i) {
    char key[16],name[32],state[100]; snprintf(key,sizeof(key),"relay%u",i);
    snprintf(name,sizeof(name),"Relay %u",i); snprintf(state,sizeof(state),"property/relay/15/relay%u/state",i);
    cJSON* j=b.entity(components,id,key,"switch",name,bridge,relay_bridge::availability);
    b.text(j,"command_topic",i==1?relay_bridge::relay1_command:relay_bridge::relay2_command);
    b.text(j,"state_topic",state); b.text(j,"payload_on","ON"); b.text(j,"payload_off","OFF");
    b.flag(j,"optimistic",false); b.flag(j,"retain",false);
  }
  cJSON* j=b.entity(components,id,"refresh","button","Refresh status",bridge,nullptr);
  b.text(j,"command_topic",relay_bridge::status_command); b.text(j,"payload_press","STATUS"); b.flag(j,"retain",false);
  j=b.entity(components,id,"link","binary_sensor","Link",bridge,nullptr);
  b.text(j,"state_topic",relay_bridge::availability); b.text(j,"device_class","connectivity");
  b.text(j,"payload_on","online"); b.text(j,"payload_off","offline"); b.text(j,"entity_category","diagnostic");
  struct Sensor { const char* key; const char* name; const char* value; const char* unit; const char* deviceClass; };
  const Sensor sensors[]={
    {"age","Last seen age","{{ value_json.last_seen_age_s }}","s","duration"},
    {"rssi","RSSI","{{ value_json.rssi }}","dBm","signal_strength"},
    {"snr","SNR","{{ value_json.snr }}","dB",nullptr},
    {"packets","Received packets","{{ value_json.received_packets }}",nullptr,nullptr}
  };
  for (const auto& s:sensors) {
    j=b.entity(components,id,s.key,"sensor",s.name,bridge,relay_bridge::availability);
    b.text(j,"state_topic",relay_bridge::telemetry); b.text(j,"value_template",s.value);
    if (s.unit) b.text(j,"unit_of_measurement",s.unit);
    if (s.deviceClass) b.text(j,"device_class",s.deviceClass);
    b.text(j,"entity_category","diagnostic");
  }
  j=b.entity(components,id,"command_result","sensor","Command result",bridge,nullptr);
  b.text(j,"state_topic",relay_bridge::command_result); b.text(j,"entity_category","diagnostic");
  j=b.entity(components,id,"temperature","sensor","Temperature",bridge,relay_bridge::temperature_availability);
  b.text(j,"state_topic",relay_bridge::temperature); b.text(j,"device_class","temperature");
  b.text(j,"unit_of_measurement","°C"); b.text(j,"state_class","measurement"); b.flag(j,"enabled_by_default",false);
  char* payload=b.ok?cJSON_PrintUnformatted(root):nullptr; cJSON_Delete(root); return payload;
}
