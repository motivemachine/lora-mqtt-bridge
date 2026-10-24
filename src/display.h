#pragma once
#include "packet_log.h"
class Display {
 public:
  void begin();
  void service(const PacketLog& log,uint32_t now);
 private:
  bool write(const uint8_t* bytes,size_t length);
  void render(const PacketLog& log);
  void text(unsigned y,const char* value);
  bool ready_=false,on_=false,updating_=false;
  unsigned page_=0;
  uint32_t revision_=0;
  uint8_t frame_[1024]={};
};
