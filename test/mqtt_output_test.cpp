#include "mqtt_output.h"
#include <assert.h>
#include <string.h>
static int calls=0,queued=0,qos_value=-1,retain_value=-1;
static const char* queued_topic=nullptr;
static bool fail=false;
int esp_mqtt_client_enqueue(void* client,const char* topic,const char* data,int length,int qos,int retain,bool store) {
 assert(client && topic && data && length==0);
 ++calls;
 // ESP-IDF 5.4 mqtt_client.c: QoS 0 is not queued without the store flag.
 if ((qos==0 && !store) || fail) return -1;
 ++queued; qos_value=qos; retain_value=retain; queued_topic=topic; return 0;
}
int main() {
 void* client=reinterpret_cast<void*>(1);
 assert(esp_mqtt_client_enqueue(client,"old","online",0,0,1,false)==-1 && queued==0);
 assert(mqtt_output::state(client,"property/bridge/433/availability","online",true)==0);
 assert(queued==1 && qos_value==0 && retain_value==1);
 assert(!strcmp(queued_topic,"property/bridge/433/availability"));
 assert(mqtt_output::state(client,"property/gate/telemetry","{}")>=0 && queued==2 && retain_value==0);
 assert(mqtt_output::state(client,"property/gate/state","closed")>=0 && queued==3);
 assert(mqtt_output::state(client,"property/gate/command_result","transmitted_unconfirmed")>=0 && queued==4);
 fail=true; assert(mqtt_output::state(client,"property/gate/state","open")<0 && queued==4);
}
