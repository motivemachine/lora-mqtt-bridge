#pragma once
#include <stdio.h>
#include <string.h>
#include "gate_protocol.h"

class PacketLog {
 public:
  static constexpr unsigned rows=5,columns=21;
  static constexpr uint32_t timeout_ms=180000;
  void add(const char* text,uint32_t now) {
    for (unsigned i=0;i<rows-1;++i) memcpy(lines[i],lines[i+1],columns+1);
    snprintf(lines[rows-1],columns+1,"%s",text);
    last_activity=now; active=true; ++revision;
  }
  void tx(uint8_t op,bool success,uint32_t now) {
    const char* name=op==protocol::Open?"OPEN":op==protocol::Close?"CLOSE":
                     op==protocol::Toggle?"TOGGLE":op==protocol::Status?"STATUS":"UNKNOWN";
    char text[columns+1]; snprintf(text,sizeof(text),"TX %s%s",name,success?"":" FAILED"); add(text,now);
  }
  void rx(const protocol::Telemetry& t,uint32_t now) {
    char text[columns+1];
    if (t.opcode==protocol::Health) {
      if (t.battery_valid) snprintf(text,sizeof(text),"RX BAT %u.%02uV%s",t.battery_mv/1000,
                                   (t.battery_mv%1000)/10,t.battery_low?" LOW":"");
      else snprintf(text,sizeof(text),"RX BAT UNKNOWN");
    } else if (t.opcode==protocol::Environment) snprintf(text,sizeof(text),"RX ENV T%d H%u",
                    t.temperature_tenths_c,t.humidity_tenths_pct);
    else if (t.opcode==protocol::LowBattery) snprintf(text,sizeof(text),"RX LOW BATTERY");
    else if (t.opcode==protocol::Fault || t.fault) {
      const char* name=t.fault==1?"OVERCURRENT":t.fault==2?"LOW DRIVE":t.fault==3?"SENSOR":"UNKNOWN";
      snprintf(text,sizeof(text),"RX FAULT %s",name);
    } else snprintf(text,sizeof(text),"RX %s",t.motion==1?"OPENING":t.motion==2?"CLOSING":
                    t.position==0?"CLOSED":t.position==1?"OPEN":"STATE UNKNOWN");
    add(text,now);
  }
  bool awake(uint32_t now) const { return active && uint32_t(now-last_activity)<timeout_ms; }
  char lines[rows][columns+1]={};
  uint32_t revision=0;
 private:
  uint32_t last_activity=0;
  bool active=false;
};
