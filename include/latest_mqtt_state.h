#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// Bounded latest-value mailbox, NOT a history queue. Caller synchronizes access.
// One slot per topic; intermediate values are replaced before publication.
class LatestMqttState {
 public:
  static constexpr size_t capacity=32, topic_capacity=96, data_capacity=512;
  struct Message {
    char topic[topic_capacity],data[data_capacity];
    bool retain;
    uint32_t epoch;
    size_t slot;
  };
  int put(const char* topic,const char* data,bool retain) {
    if (!topic || !data || !*topic || strlen(topic)>=topic_capacity || strlen(data)>=data_capacity) return -1;
    size_t free=capacity;
    for (size_t i=0;i<capacity;++i) {
      if (!entries[i].used) { if (free==capacity) free=i; continue; }
      if (!strcmp(entries[i].topic,topic)) {
        if (!strcmp(entries[i].data,data) && entries[i].retain==retain) return 0;
        strcpy(entries[i].data,data); entries[i].retain=retain; entries[i].dirty=true; return 0;
      }
    }
    if (free==capacity) return -1;
    Entry& e=entries[free]; e.used=true; e.dirty=true; e.retain=retain;
    strcpy(e.topic,topic); strcpy(e.data,data); return 0;
  }
  bool take(Message& out) {
    for (size_t count=0;count<capacity;++count) {
      const size_t slot=(cursor+count)%capacity;
      Entry& e=entries[slot];
      if (!e.used || !e.dirty) continue;
      strcpy(out.topic,e.topic); strcpy(out.data,e.data);
      out.retain=e.retain; out.slot=slot; out.epoch=epoch;
      e.dirty=false; cursor=(slot+1)%capacity; return true;
    }
    return false;
  }
  bool current(const Message& message) const {
    return message.epoch==epoch && message.slot<capacity && entries[message.slot].used &&
      !strcmp(entries[message.slot].topic,message.topic) &&
      !strcmp(entries[message.slot].data,message.data) && entries[message.slot].retain==message.retain;
  }
  void retry(const Message& message) {
    // Retry CURRENT STATE only; never overwrite a newer state with this snapshot.
    if (message.epoch==epoch && message.slot<capacity && entries[message.slot].used)
      entries[message.slot].dirty=true;
  }
  void refresh() { for (auto& e:entries) if (e.used) e.dirty=true; }
  void clear() { for (auto& e:entries) e.used=e.dirty=false; ++epoch; cursor=0; }
 private:
  struct Entry {
    char topic[topic_capacity]={},data[data_capacity]={};
    bool used=false,dirty=false,retain=false;
  } entries[capacity];
  uint32_t epoch=0;
  size_t cursor=0;
};
