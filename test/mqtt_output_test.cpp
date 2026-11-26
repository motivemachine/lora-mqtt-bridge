#include <assert.h>
#include <string.h>
#include <string>
#include <vector>
#include <stdio.h>
#include "../src/mqtt_output.cpp"
int locked=0;
void (*task_function)(void*)=nullptr;
struct Sent { std::string topic,data; bool retain; };
std::vector<Sent> sent;
int outbox_bytes=0;
bool hold_outbox=false;
bool fail=false,update_during_publish=false,disconnect_during_publish=false;
int esp_mqtt_client_get_outbox_size(void*) { return outbox_bytes; }
int esp_mqtt_client_enqueue(void* handle,const char* topic,const char* data,int length,int qos,int retain,bool store) {
  assert(handle && topic && data && length==0 && qos==0 && store);
  if (hold_outbox && !fail) outbox_bytes=int(strlen(data))+1;
  assert(!locked); // never hold mailbox mutex across a blocking MQTT call
  if (update_during_publish) {
    update_during_publish=false;
    assert(mqtt_output::state(handle,topic,"OFF",retain)==0);
  }
  if (disconnect_during_publish) {
    disconnect_during_publish=false; mqtt_output::connection(false);
  }
  if (fail) return -1;
  sent.push_back({topic,data,bool(retain)}); return 0;
}
int main() {
  void* handle=reinterpret_cast<void*>(1);
  mqtt_output::begin(handle); assert(task_function && worker);
  assert(mqtt_output::state(handle,"state","ON")<0); // disconnected
  mqtt_output::connection(true);
  assert(mqtt_output::state(handle,"availability","online",true)==0);
  assert(mqtt_output::state(handle,"r1","ON")==0);
  assert(mqtt_output::state(handle,"r1","OFF")==0);
  assert(mqtt_output::state(handle,"r1","OFF")==0);
  assert(mqtt_output::state(handle,"result","transmitted_unconfirmed")==0);
  assert(mqtt_output::state(handle,"result","confirmed")==0);
  while (publishOne()) {}
  assert(sent.size()==3);
  assert(sent[0].retain && sent[0].data=="online");
  assert(sent[1].topic=="r1" && sent[1].data=="OFF");
  assert(sent[2].data=="confirmed");
  // Periodic/repeated identical reports must not fill an outbox.
  for (int i=0;i<10000;++i) assert(mqtt_output::state(handle,"r1","OFF")==0);
  assert(!publishOne() && sent.size()==3);
  // Refresh after HA birth deliberately republishes the current snapshot.
  mqtt_output::refresh(); while (publishOne()) {} assert(sent.size()==6);
  // A failed in-flight ON cannot overwrite an OFF produced during the stall.
  assert(mqtt_output::state(handle,"r1","ON")==0);
  fail=true; update_during_publish=true; assert(!publishOne());
  fail=false; assert(publishOne()); assert(sent.back().data=="OFF");
  assert(!publishOne());
  // Connection loss discards pending old state and fails stale retries.
  mqtt_output::state(handle,"r1","ON"); fail=true; disconnect_during_publish=true;
  assert(!publishOne()); fail=false;
  mqtt_output::connection(true); assert(!publishOne());
  mqtt_output::state(handle,"r1","OFF"); assert(publishOne() && sent.back().data=="OFF");
  assert(mqtt_output::state(reinterpret_cast<void*>(2),"r1","ON")<0);
  // Activity snapshots must retain all 20 events, not fail at 512 bytes.
  std::string activity_payload(12000,'x');
  assert(mqtt_output::state(handle,"property/gate/activity",activity_payload.c_str())==0);
  assert(mqtt_output::state(handle,"property/bridge/lora-bridge-433-001122aabbcc/activity",activity_payload.c_str())==0);
  mqtt_output::state(handle,"r1","ON"); mqtt_output::state(handle,"r2","ON");
  while (publishOne()) {}
  bool activity_seen=false,r1=false,r2=false;
  for (auto const& value:sent) {
    if (value.topic=="property/gate/activity") { activity_seen=true; assert(value.data==activity_payload); }
    if (value.topic=="r1" && value.data=="ON") r1=true;
    if (value.topic=="r2" && value.data=="ON") r2=true;
  }
  assert(activity_seen && r1 && r2);
  // Simulate a stalled broker with one packet already in the SDK outbox.
  hold_outbox=true;
  assert(mqtt_output::state(handle,"r1","OFF")==0 && publishOne());
  const auto waiting=sent.size();
  for (int i=0;i<1000;++i) {
    assert(mqtt_output::state(handle,"r2",i%2 ? "OFF" : "ON")==0);
    assert(!publishOne());
  }
  assert(sent.size()==waiting);
  outbox_bytes=0;
  assert(publishOne() && sent.back().topic=="r2" && sent.back().data=="OFF");
  outbox_bytes=0;
  assert(!publishOne());
  puts("PASS: worker isolation, latest ON/OFF only, duplicate suppression, HA refresh, network failure, disconnect generation");
}
