#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cJSON.h"
#include "discovery.h"
static int remaining=-1;
static void* limited_alloc(size_t n) {
 if (remaining==0) return nullptr;
 if (remaining>0) --remaining;
 return malloc(n);
}
int main() {
 const char* id="lora-bridge-433-001122aabbcc";
 char topic[160]; assert(discovery::topic(topic,sizeof(topic),id));
 assert(!strcmp(topic,"homeassistant/device/lora-bridge-433-001122aabbcc/config"));
 char small[8]; assert(!discovery::topic(small,sizeof(small),id));
 assert(discovery::online("homeassistant/status",20,"online",6,6,0));
 assert(!discovery::online("homeassistant/status",20,"offline",7,7,0));
 assert(!discovery::online("homeassistant/status",20,"online",6,7,0));
 assert(!discovery::online("homeassistant/status",20,"online",6,6,1));
 assert(!discovery::online("property/gate/set",17,"OPEN",4,4,0));
 assert(!discovery::online(nullptr,20,"online",6,6,0));
 assert(!discovery::build("","availability"));
 char* payload=discovery::build(id,"property/bridge/433/availability"); assert(payload);
 cJSON* root=cJSON_Parse(payload); assert(root);
 auto components=cJSON_GetObjectItemCaseSensitive(root,"components"); assert(cJSON_GetArraySize(components)==17);
 auto gate=cJSON_GetObjectItemCaseSensitive(components,"gate");
 assert(cJSON_IsNull(cJSON_GetObjectItemCaseSensitive(gate,"payload_stop")));
 assert(cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(gate,"retain")));
 assert(cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(gate,"optimistic")));
 auto temperature=cJSON_GetObjectItemCaseSensitive(components,"temperature");
 auto humidity=cJSON_GetObjectItemCaseSensitive(components,"humidity");
 assert(!strcmp(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(temperature,"device_class")),"temperature"));
 assert(!strcmp(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(temperature,"unit_of_measurement")),"°C"));
 assert(!strcmp(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(humidity,"device_class")),"humidity"));
 assert(!strcmp(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(humidity,"unit_of_measurement")),"%"));
 assert(!strcmp(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(temperature,"state_class")),"measurement"));
 assert(!strcmp(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(humidity,"state_class")),"measurement"));
 cJSON_Delete(root);
 char* again=discovery::build(id,"property/bridge/433/availability");
 assert(again && !strcmp(payload,again)); cJSON_free(again);
 char* other=discovery::build("lora-bridge-433-ffeeddccbbaa","property/bridge/433/availability");
 assert(other && strcmp(other,payload)); cJSON_free(other);
 // Emit the actual firmware-generated payload for independent JSON assertions.
 puts(payload); cJSON_free(payload);
 // Any allocation failure must fail the whole build, not publish a partial device.
 cJSON_Hooks hooks={limited_alloc,free}; cJSON_InitHooks(&hooks);
 bool succeeded=false;
 for(int limit=0;limit<2000;++limit) {
   remaining=limit;
   char* trial=discovery::build(id,"property/bridge/433/availability");
   if(trial) { cJSON_free(trial); succeeded=true; break; }
 }
 cJSON_InitHooks(nullptr); assert(succeeded);
}
