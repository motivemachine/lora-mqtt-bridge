#include <assert.h>
#include <string.h>
#include "gate_protocol.h"
using namespace protocol;
int main() {
  const uint8_t check[]={'1','2','3','4','5','6','7','8','9'};
  assert(crc(check,9)==0xf4); // independent CRC-8/ATM check vector
  uint8_t frame[12]; Telemetry t;
  size_t n=encode(frame,gate,bridge,42,Toggle);
  assert(n==7 && frame[2]==0x13 && frame[3]==0x25 && frame[4]==42 && frame[5]==3);
  assert(!decode(frame,n,t)); // inbound direction must not accept our own commands
  uint8_t status[]={1,0,0};
  n=encode(frame,bridge,gate,42,State,status,3);
  assert(decode(frame,n,t) && t.position==1 && t.motion==0 && t.sequence==42);
  uint8_t saved[12]; memcpy(saved,frame,n);
  for (size_t i=0;i<n;++i) {
    frame[i]^=1; assert(!decode(frame,n,t)); memcpy(frame,saved,n);
  }
  for (size_t len=0;len<n;++len) assert(!decode(frame,len,t));
  uint8_t health[]={0xb0,0x36,1,2,0}; // 14000 mV, valid, 2 hours
  n=encode(frame,bridge,gate,0,Health,health,5);
  assert(n==12 && decode(frame,n,t) && t.battery_valid && !t.battery_low && t.battery_mv==14000 && t.uptime_hours==2);
  health[2]=3; n=encode(frame,bridge,gate,0,Health,health,5);
  assert(decode(frame,n,t) && t.battery_low);
  health[2]=0; n=encode(frame,bridge,gate,0,Health,health,5);
  assert(!decode(frame,n,t)); // invalid must not carry a fabricated voltage
  health[0]=health[1]=0; n=encode(frame,bridge,gate,0,Health,health,5);
  assert(decode(frame,n,t) && !t.battery_valid);
  health[2]=2; n=encode(frame,bridge,gate,0,Health,health,5); assert(!decode(frame,n,t));
  health[2]=5; n=encode(frame,bridge,gate,0,Health,health,5); assert(!decode(frame,n,t));
  status[0]=3; n=encode(frame,bridge,gate,1,State,status,3); assert(!decode(frame,n,t));
  uint8_t fault[]={2,2}; n=encode(frame,bridge,gate,1,Fault,fault,2);
  assert(decode(frame,n,t) && t.fault==2 && t.position==2);
  uint8_t low[]={0}; n=encode(frame,bridge,gate,1,LowBattery,low,1);
  assert(decode(frame,n,t) && t.battery_low && !t.battery_valid);
  uint8_t env[]={0x9c,0xff,0x6d,0x02}; // -10.0 C, 62.1 %
  n=encode(frame,bridge,gate,9,Environment,env,4);
  assert(n==11 && decode(frame,n,t) && t.temperature_tenths_c==-100 && t.humidity_tenths_pct==621);
  env[0]=0x5e; env[1]=0x01; // 35.0 C
  n=encode(frame,bridge,gate,10,Environment,env,4); assert(decode(frame,n,t) && t.temperature_tenths_c==350);
  env[2]=0xe9; env[3]=0x03; n=encode(frame,bridge,gate,10,Environment,env,4);
  assert(!decode(frame,n,t)); // invalid humidity
  env[2]=0; env[3]=0; n=encode(frame,bridge,gate,10,Environment,env,4); assert(decode(frame,n,t));
  n=encode(frame,bridge,gate,1,0xff); assert(!decode(frame,n,t));
  assert(encode(frame,bridge,gate,1,Health,health,6)==0);
  assert(encode(frame,bridge,gate,1,Health,nullptr,1)==0);
}
