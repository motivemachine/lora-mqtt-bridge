#pragma once
#include <stddef.h>
#include <string.h>
namespace discovery {
constexpr const char* prefix="homeassistant";
constexpr const char* birth_topic="homeassistant/status";
// The caller owns the returned cJSON-allocated string (release with cJSON_free).
char* build(const char* bridge_id,const char* bridge_availability);
char* build_bridge(const char* bridge_id,const char* bridge_availability);
bool bridge_topic(char* out,size_t capacity,const char* bridge_id);
bool bridge_activity_topic(char* out,size_t capacity,const char* bridge_id);
char* build_relay(const char* bridge_id,const char* bridge_availability);
bool topic(char* out,size_t capacity,const char* bridge_id);
inline bool online(const char* topic,int topic_len,const char* data,int length,int total,int offset) {
  return topic && data && topic_len==int(strlen(birth_topic)) &&
    !memcmp(topic,birth_topic,topic_len) && offset==0 && length==total &&
    length==6 && !memcmp(data,"online",6);
}
}
