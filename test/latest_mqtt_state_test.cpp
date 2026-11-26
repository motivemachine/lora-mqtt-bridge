#include "latest_mqtt_state.h"
#include <assert.h>
#include <stdio.h>
#include <string>
int main() {
  LatestMqttState latest;
  LatestMqttState::Message m;
  assert(!latest.take(m));
  assert(latest.put("r1","ON",false)==0);
  assert(latest.put("r1","OFF",false)==0);
  assert(latest.take(m) && !strcmp(m.data,"OFF") && latest.current(m));
  latest.put("r1","ON",false); assert(!latest.current(m)); latest.retry(m);
  assert(latest.take(m) && !strcmp(m.data,"ON"));
  latest.clear(); latest.retry(m); assert(!latest.take(m));
  assert(latest.put(nullptr,"OFF",false)<0);
  assert(latest.put("x",nullptr,false)<0);
  assert(latest.put("", "OFF",false)<0);
  assert(latest.put(std::string(LatestMqttState::topic_capacity,'a').c_str(),"x",false)<0);
  assert(latest.put("x",std::string(LatestMqttState::data_capacity,'a').c_str(),false)<0);
  // Simulate a minute's rapid relay/state refresh activity without a consumer:
  // retained historical FIFO grows; latest-value table remains two topics.
  for (unsigned i=0;i<10000;++i) {
    assert(latest.put("r1",i%2?"OFF":"ON",false)==0);
    assert(latest.put("r2",i%2?"OFF":"ON",false)==0);
  }
  unsigned count=0;
  while (latest.take(m)) { ++count; assert(!strcmp(m.data,"OFF")); }
  assert(count==2);
  // Bounded storage and round-robin fairness under a hot topic.
  latest.clear();
  for (unsigned i=0;i<LatestMqttState::capacity;++i) {
    char topic[32]; snprintf(topic,sizeof(topic),"topic/%u",i); assert(latest.put(topic,"0",false)==0);
  }
  assert(latest.put("overflow","1",false)<0);
  bool last_seen=false;
  for (unsigned i=0;i<LatestMqttState::capacity;++i) {
    assert(latest.take(m)); if (!strcmp(m.topic,"topic/31")) last_seen=true;
    latest.put("topic/0",i%2?"0":"1",false);
  }
  assert(last_seen);
  puts("PASS: bounded latest-state cache, 10000 rapid changes collapse to OFF/OFF, stale epochs, limits and fairness");
}
