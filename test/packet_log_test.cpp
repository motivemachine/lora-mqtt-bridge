#include <assert.h>
#include <string.h>
#include "packet_log.h"
int main() {
 PacketLog log;
 assert(!log.awake(0));
 for(unsigned i=0;i<6;++i) { char text[16]; snprintf(text,sizeof(text),"ROW %u",i); log.add(text,i); }
 assert(!strcmp(log.lines[0],"ROW 1") && !strcmp(log.lines[3],"ROW 4") && !strcmp(log.lines[4],"ROW 5"));
 assert(log.awake(180004) && !log.awake(180005));
 protocol::Telemetry t; t.opcode=protocol::Health; t.battery_valid=true;t.battery_mv=12670;
 log.rx(t,200000); assert(log.awake(200000) && !strcmp(log.lines[4],"RX BAT 12.67V"));
 t.battery_low=true; log.rx(t,200001); assert(!strcmp(log.lines[4],"RX BAT 12.67V LOW"));
 t.battery_valid=false; log.rx(t,200002); assert(!strcmp(log.lines[4],"RX BAT UNKNOWN"));
 t.opcode=protocol::State;t.position=0;log.rx(t,200003);assert(!strcmp(log.lines[4],"RX CLOSED"));
 t.opcode=protocol::Fault;t.fault=1;log.rx(t,200004);assert(!strcmp(log.lines[4],"RX FAULT OVERCURRENT"));
 log.tx(protocol::Toggle,false,200005);assert(!strcmp(log.lines[4],"TX TOGGLE FAILED"));
 log.add("ABCDEFGHIJKLMNOPQRSTUVWXYZ",200006);assert(strlen(log.lines[4])==21);
 log.add("RX OPEN",0xfffffff0);assert(log.awake(100));assert(!log.awake(uint32_t(0xfffffff0+180000)));
}
