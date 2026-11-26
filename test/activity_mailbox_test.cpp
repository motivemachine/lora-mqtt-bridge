#include "activity.h"
#include "latest_mqtt_state.h"
#include "cJSON.h"
#include <assert.h>
#include <initializer_list>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
int64_t activity_time=0;
int main() {
  // Fill both real deployed activity rings with long/escaped entries.
  for (int i=0;i<50;++i) {
    activity_time+=1000000;
    activity::record(i%2?activity::Node::Gate:activity::Node::Relay,
      "event %d \"long status with enough detail to exercise snapshot sizes and escaping\"",i);
  }
  LatestMqttActivity latest;
  for (bool gate : {false,true}) {
    char* text=activity::payload(gate); assert(text && strlen(text)>512);
    cJSON* json=cJSON_Parse(text); assert(json);
    assert(cJSON_GetArraySize(cJSON_GetObjectItemCaseSensitive(json,"events"))==20);
    const char* topic=gate?"property/gate/activity":"property/bridge/lora-bridge-433-001122aabbcc/activity";
    assert(latest.put(topic,text,false)==0);
    LatestMqttActivity::Message out; assert(latest.take(out));
    assert(!strcmp(out.data,text));
    cJSON_Delete(json); cJSON_free(text);
  }
  puts("PASS: both real 20-event activity feeds fit and preserve every serialized event");
}
