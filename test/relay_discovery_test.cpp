#include <assert.h>
#include <initializer_list>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cJSON.h"
#include "discovery.h"
static int remaining=-1;
static void* alloc(size_t n) { if (remaining==0) return nullptr; if (remaining>0) --remaining; return malloc(n); }
int main() {
  assert(!discovery::build_relay(nullptr,"bridge"));
  char* data=discovery::build_relay("lora-bridge-433-001122aabbcc","property/bridge/433/availability");
  assert(data);
  cJSON* root=cJSON_Parse(data); assert(root);
  cJSON* components=cJSON_GetObjectItemCaseSensitive(root,"components");
  assert(cJSON_GetArraySize(components)==10);
  for (const char* key : {"relay1","relay2"}) {
    cJSON* j=cJSON_GetObjectItemCaseSensitive(components,key); assert(j);
    assert(cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(j,"optimistic")));
    assert(cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(j,"retain")));
    assert(cJSON_GetArraySize(cJSON_GetObjectItemCaseSensitive(j,"availability"))==2);
  }
  auto temperature=cJSON_GetObjectItemCaseSensitive(components,"temperature");
  assert(cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(temperature,"enabled_by_default")));
  assert(!strcmp(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(temperature,"unit_of_measurement")),"°C"));
  auto refresh=cJSON_GetObjectItemCaseSensitive(components,"refresh");
  assert(cJSON_GetArraySize(cJSON_GetObjectItemCaseSensitive(refresh,"availability"))==1);
  cJSON_Delete(root); puts(data); cJSON_free(data);
  cJSON_Hooks hooks={alloc,free}; cJSON_InitHooks(&hooks);
  bool succeeded=false;
  for (int limit=0;limit<2000;++limit) {
    remaining=limit; char* trial=discovery::build_relay("bridge-id","bridge/availability");
    if (trial) { cJSON_free(trial); succeeded=true; break; }
  }
  cJSON_InitHooks(nullptr); assert(succeeded);
}
