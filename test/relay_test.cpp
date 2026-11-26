#include <assert.h>
#include <stdio.h>
#include <vector>
#include "relay_bridge.h"
using namespace relay_bridge;
int main() {
  Request r;
  assert(parse(relay1_command,strlen(relay1_command),"ON",2,r) && r.mask==1 && r.values==1);
  assert(parse(relay2_command,strlen(relay2_command),"OFF",3,r) && r.mask==2 && r.values==0);
  assert(!parse(relay1_command,strlen(relay1_command),"ONjunk",6,r));
  assert(!parse(relay1_command,strlen(relay1_command),"TOGGLE",6,r));
  assert(!parse(relay1_command,strlen(relay1_command),"on",2,r));
  assert(!parse("property/gate/set",17,"STATUS",6,r));
  assert(parse(status_command,strlen(status_command),"STATUS",6,r) && r.op==relay::Status);
  Node node;
  assert(node.canSend(0)); node.txFinished(100);
  assert(!node.canSend(249) && node.canSend(250));
  node.txFinished(0xfffffff0u); assert(!node.canSend(20) && node.canSend(140));
  assert(!node.alive(0,true) && !node.temperatureFresh(0,true));
  r={relay::Set,1,1,0,0}; node.sent(r,1,100);
  uint8_t frame[8]; relay::encodeState(frame,address,1,1,relay::Event);
  assert(node.receive(frame,8,110,-90,4.5f) && node.pending); // event is not an ACK
  relay::encodeState(frame,address,1,1);
  assert(node.receive(frame,8,120,-91,3.0f) && !node.pending && !strcmp(node.result,"confirmed"));
  assert(node.alive(120,true) && !node.alive(120,false));
  assert(!node.alive(120+stale_ms,true));
  relay::encodeState(frame,address,2,2,relay::Event); // local or remote change
  assert(node.receive(frame,8,130,-92,2.0f) && node.states==2);
  relay::encodeState(frame,0x13,3,3,relay::Event);
  assert(!node.receive(frame,8,140,0,0) && node.states==2); // gate cannot overwrite relay
  relay::encodeState(frame,address,2,3); frame[7]^=1;
  assert(!node.receive(frame,8,140,0,0));
  node.sent(r,2,200); relay::encodeState(frame,address,1,1);
  assert(node.receive(frame,8,210,0,0) && node.pending); // old ACK
  node.tick(2200); assert(!node.pending && !strcmp(node.result,"timeout"));
  node.sent(r,3,2300); relay::encodeState(frame,address,3,0);
  assert(node.receive(frame,8,2400,0,0) && !strcmp(node.result,"state_mismatch"));
  node.sent(r,4,2500); node.txFailed(); assert(!strcmp(node.result,"tx_failed"));
  uint8_t temp[]={relay::Magic,relay::Version,relay::Bridge,address,0,relay::Temperature,250&255,250>>8,0};
  temp[8]=relay::crc(temp,8);
  Node no_state; assert(no_state.receive(temp,9,0,-90,2));
  assert(no_state.temperatureFresh(0,true) && !no_state.alive(0,true));
  puts("PASS: relay MQTT parsing, state routing, ACK correlation, local/remote state events, timeout, availability and temperature independence");
}
