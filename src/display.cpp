#include "display.h"
#include "gateway_config.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
namespace {
i2c_master_bus_handle_t bus=nullptr;
i2c_master_dev_handle_t oled=nullptr;
// Five column, seven pixel uppercase glyphs. Bit zero is the top pixel.
const uint8_t letters[][5]={
 {126,17,17,17,126},{127,73,73,73,54},{62,65,65,65,34},{127,65,65,34,28},
 {127,73,73,73,65},{127,9,9,9,1},{62,65,73,73,122},{127,8,8,8,127},
 {0,65,127,65,0},{32,64,65,63,1},{127,8,20,34,65},{127,64,64,64,64},
 {127,2,12,2,127},{127,4,8,16,127},{62,65,65,65,62},{127,9,9,9,6},
 {62,65,81,33,94},{127,9,25,41,70},{38,73,73,73,50},{1,1,127,1,1},
 {63,64,64,64,63},{31,32,64,32,31},{63,64,56,64,63},{99,20,8,20,99},
 {7,8,112,8,7},{97,81,73,69,67}};
const uint8_t digits[][5]={
 {62,81,73,69,62},{0,66,127,64,0},{98,81,73,73,70},{34,65,73,73,54},
 {24,20,18,127,16},{39,69,69,69,57},{62,73,73,73,50},{1,113,9,5,3},
 {54,73,73,73,54},{38,73,73,73,62}};
uint8_t glyph(char c,unsigned col) {
 if (c>='A' && c<='Z') return letters[c-'A'][col];
 if (c>='0' && c<='9') return digits[c-'0'][col];
 if (c=='.') return col==2?64:0;
 return 0;
}
}
bool Display::write(const uint8_t* bytes,size_t length) {
  if (i2c_master_transmit(oled,bytes,length,10)==ESP_OK) return true;
  ESP_LOGW("oled","Display disabled after I2C error; bridge remains active");
  ready_=false;
  gpio_set_level(gpio_num_t(gateway::vext),1);
  return false;
}
void Display::begin() {
  gpio_set_direction(gpio_num_t(gateway::vext),GPIO_MODE_OUTPUT);
  gpio_set_level(gpio_num_t(gateway::vext),0);
  gpio_set_direction(gpio_num_t(gateway::oled_reset),GPIO_MODE_OUTPUT);
  gpio_set_level(gpio_num_t(gateway::oled_reset),0); vTaskDelay(pdMS_TO_TICKS(10));
  gpio_set_level(gpio_num_t(gateway::oled_reset),1); vTaskDelay(pdMS_TO_TICKS(20));
  i2c_master_bus_config_t cfg={}; cfg.i2c_port=I2C_NUM_0;
  cfg.sda_io_num=GPIO_NUM_17; cfg.scl_io_num=GPIO_NUM_18;
  cfg.clk_source=I2C_CLK_SRC_DEFAULT; cfg.glitch_ignore_cnt=7;
  cfg.flags.enable_internal_pullup=true;
  if (i2c_new_master_bus(&cfg,&bus)!=ESP_OK) { gpio_set_level(gpio_num_t(gateway::vext),1); return; }
  i2c_device_config_t dev={}; dev.dev_addr_length=I2C_ADDR_BIT_LEN_7;
  dev.device_address=0x3c; dev.scl_speed_hz=400000;
  if (i2c_master_bus_add_device(bus,&dev,&oled)!=ESP_OK) { gpio_set_level(gpio_num_t(gateway::vext),1); return; }
  // SSD1306 128x64; page addressing; modest contrast; initially asleep.
  const uint8_t init[]={0,0xae,0xd5,0x80,0xa8,63,0xd3,0,0x40,0x8d,0x14,
                        0x20,2,0xa1,0xc8,0xda,0x12,0x81,0x40,0xd9,0xf1,
                        0xdb,0x40,0xa4,0xa6,0x2e};
  ready_=write(init,sizeof(init));
}
void Display::text(unsigned y,const char* value) {
  for (unsigned i=0;value[i] && i<PacketLog::columns;++i)
    for (unsigned col=0;col<5;++col) {
      uint8_t bits=glyph(value[i],col);
      for (unsigned bit=0;bit<7;++bit) if (bits&(1<<bit)) {
        unsigned py=y+bit; frame_[(py/8)*128+i*6+col] |= 1<<(py%8);
      }
    }
}
void Display::render(const PacketLog& log) {
  memset(frame_,0,sizeof(frame_)); text(0,"LORA PACKETS");
  for (unsigned i=0;i<PacketLog::rows;++i) text(14+i*10,log.lines[i]);
}
void Display::service(const PacketLog& log,uint32_t now) {
  if (!ready_) return;
  if (!log.awake(now)) {
    if (on_) { const uint8_t cmd[]={0,0xae}; write(cmd,sizeof(cmd)); on_=false; }
    updating_=false; return;
  }
  if (!updating_ && revision_!=log.revision) {
    render(log); revision_=log.revision; page_=0; updating_=true;
  }
  if (!updating_) return;
  const uint8_t address[]={0,uint8_t(0xb0+page_),0,0x10};
  uint8_t data[129]; data[0]=0x40; memcpy(data+1,frame_+page_*128,128);
  // One page per main-loop pass keeps display work short (~3 ms at 400 kHz).
  if (!write(address,sizeof(address)) || !write(data,sizeof(data))) return;
  if (++page_==8) {
    updating_=false;
    if (!on_) { const uint8_t cmd[]={0,0xaf}; if (write(cmd,sizeof(cmd))) on_=true; }
  }
}
