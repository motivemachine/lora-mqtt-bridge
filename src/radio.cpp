#include "radio.h"
#include "gateway_config.h"
#include "driver/gpio.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

uint8_t Radio::read(uint8_t address) {
  uint8_t tx[2]={uint8_t(address&0x7f),0}, rx[2]={};
  spi_transaction_t t={}; t.length=16; t.tx_buffer=tx; t.rx_buffer=rx;
  if (spi_device_polling_transmit(device_,&t)!=ESP_OK) ok_=false;
  return rx[1];
}
void Radio::write(uint8_t address,uint8_t value) {
  uint8_t bytes[2]={uint8_t(address|0x80),value};
  spi_transaction_t t={}; t.length=16; t.tx_buffer=bytes;
  if (spi_device_polling_transmit(device_,&t)!=ESP_OK) ok_=false;
}
void Radio::listen() { write(0x01,0x85); }
bool Radio::begin() {
  gpio_set_direction(gpio_num_t(gateway::reset),GPIO_MODE_OUTPUT);
  gpio_set_level(gpio_num_t(gateway::reset),0);
  vTaskDelay(pdMS_TO_TICKS(10));
  gpio_set_level(gpio_num_t(gateway::reset),1);
  vTaskDelay(pdMS_TO_TICKS(10));
  spi_bus_config_t bus={}; bus.mosi_io_num=gateway::mosi; bus.miso_io_num=gateway::miso;
  bus.sclk_io_num=gateway::sck; bus.quadwp_io_num=-1; bus.quadhd_io_num=-1;
  if (spi_bus_initialize(SPI2_HOST,&bus,SPI_DMA_DISABLED)!=ESP_OK) return false;
  spi_device_interface_config_t cfg={}; cfg.clock_speed_hz=4000000;
  cfg.spics_io_num=gateway::cs; cfg.queue_size=1;
  if (spi_bus_add_device(SPI2_HOST,&cfg,&device_)!=ESP_OK) return false;
  ok_=true;
  if (read(0x42)!=0x12) { ok_=false; return false; }
  write(0x01,0x80); // LoRa sleep; defaults compatible with existing gate library
  const uint64_t frf=(uint64_t(gateway::frequency)<<19)/32000000;
  write(0x06,uint8_t(frf>>16)); write(0x07,uint8_t(frf>>8)); write(0x08,uint8_t(frf));
  write(0x0e,0); write(0x0f,0); // FIFO bases
  write(0x1d,0x72); // 125 kHz, CR 4/5, explicit header
  write(0x1e,0x70); // SF7; hardware CRC off (protocol has CRC8)
  write(0x26,0x04); // AGC, low-data-rate optimization off
  write(0x20,0); write(0x21,8); write(0x39,0x12);
  write(0x0c,read(0x0c)|3);
  write(0x09,0x8f); write(0x4d,0x84); write(0x0b,0x2b); // PA_BOOST 17dBm, OCP 100mA
  write(0x12,0xff); listen(); return ok_;
}
bool Radio::send(const uint8_t* bytes,size_t n) {
  if (!ok_ || transmitting_ || n==0 || n>12) return false;
  write(0x01,0x81); write(0x12,0xff); write(0x0d,0);
  for (size_t i=0;i<n;++i) write(0x00,bytes[i]);
  write(0x22,n);
  if (!ok_) return false;
  write(0x01,0x83); transmitting_=true; tx_at_=esp_timer_get_time();
  return ok_;
}
size_t Radio::receive(uint8_t* out,size_t cap,int& rssi,float& snr) {
  if (!ok_) return 0;
  const uint8_t irq=read(0x12);
  if (transmitting_) {
    if (irq&8) { write(0x12,8); transmitting_=false; listen(); }
    else if (esp_timer_get_time()-tx_at_>2000000) {
      // Fail closed after a stuck transmitter; no automatic command retransmission.
      write(0x01,0x81); transmitting_=false; ok_=false;
    }
    return 0;
  }
  if (!(irq&0x40)) { if (irq) write(0x12,irq); return 0; }
  write(0x01,0x81);
  size_t n=read(0x13);
  if ((irq&0x20) || n>cap) n=0;
  else {
    write(0x0d,read(0x10));
    for (size_t i=0;i<n;++i) out[i]=read(0x00);
    snr=int8_t(read(0x19))*0.25f;
    rssi=int(read(0x1a))-164;
  }
  write(0x12,0xff); listen(); return ok_?n:0;
}
