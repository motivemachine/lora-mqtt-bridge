#pragma once
#include <RadioLib.h>
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "gateway_config.h"

// ESP-IDF SPI/GPIO adapter. RadioLib's example uses original-ESP32 registers;
// this adapter uses public IDF APIs so it also works on the ESP32-S3.
class RadioHal final : public RadioLibHal {
 public:
  RadioHal() : RadioLibHal(0,1,0,1,GPIO_INTR_POSEDGE,GPIO_INTR_NEGEDGE) {}
  // RadioLib calls init()/term(), not spiBegin()/spiEnd() directly.
  void init() override { spiBegin(); }
  void term() override { spiEnd(); }
  void pinMode(uint32_t pin,uint32_t mode) override {
    if (pin==RADIOLIB_NC) return;
    gpio_config_t cfg={}; cfg.pin_bit_mask=1ULL<<pin;
    cfg.mode=mode?GPIO_MODE_OUTPUT:GPIO_MODE_INPUT;
    ESP_ERROR_CHECK(gpio_config(&cfg));
  }
  void digitalWrite(uint32_t pin,uint32_t value) override {
    if (pin!=RADIOLIB_NC) ESP_ERROR_CHECK(gpio_set_level(gpio_num_t(pin),value));
  }
  uint32_t digitalRead(uint32_t pin) override {
    return pin==RADIOLIB_NC?0:gpio_get_level(gpio_num_t(pin));
  }
  void attachInterrupt(uint32_t pin,void (*callback)(),uint32_t mode) override {
    if (pin==RADIOLIB_NC) return;
    auto err=gpio_install_isr_service(0);
    ESP_ERROR_CHECK(err==ESP_ERR_INVALID_STATE?ESP_OK:err);
    callbacks_[pin]=callback;
    ESP_ERROR_CHECK(gpio_set_intr_type(gpio_num_t(pin),gpio_int_type_t(mode)));
    ESP_ERROR_CHECK(gpio_isr_handler_add(gpio_num_t(pin),interrupt,&callbacks_[pin]));
  }
  void detachInterrupt(uint32_t pin) override {
    if (pin==RADIOLIB_NC) return;
    gpio_isr_handler_remove(gpio_num_t(pin));
    gpio_set_intr_type(gpio_num_t(pin),GPIO_INTR_DISABLE);
    callbacks_[pin]=nullptr;
  }
  void delay(RadioLibTime_t ms) override {
    if (ms) vTaskDelay(pdMS_TO_TICKS(ms)+1);
  }
  void delayMicroseconds(RadioLibTime_t us) override { esp_rom_delay_us(us); }
  RadioLibTime_t millis() override { return esp_timer_get_time()/1000; }
  RadioLibTime_t micros() override { return esp_timer_get_time(); }
  void yield() override { taskYIELD(); }
  long pulseIn(uint32_t pin,uint32_t state,RadioLibTime_t timeout) override {
    const int64_t deadline=esp_timer_get_time()+timeout;
    while (digitalRead(pin)==state) if (esp_timer_get_time()>=deadline) return 0;
    while (digitalRead(pin)!=state) if (esp_timer_get_time()>=deadline) return 0;
    const int64_t start=esp_timer_get_time();
    while (digitalRead(pin)==state) if (esp_timer_get_time()>=deadline) return 0;
    return esp_timer_get_time()-start;
  }
  void spiBegin() override {
    if (device_) return; // safe if the radio initialization path runs twice
    spi_bus_config_t bus={}; bus.sclk_io_num=gateway::sck;
    bus.miso_io_num=gateway::miso; bus.mosi_io_num=gateway::mosi;
    bus.quadwp_io_num=-1; bus.quadhd_io_num=-1; bus.max_transfer_sz=512;
    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST,&bus,SPI_DMA_DISABLED));
    spi_device_interface_config_t cfg={}; cfg.clock_speed_hz=2000000;
    cfg.spics_io_num=-1; cfg.queue_size=1; // RadioLib controls NSS around complete commands
    ESP_ERROR_CHECK(spi_bus_add_device(SPI2_HOST,&cfg,&device_));
  }
  void spiBeginTransaction() override {}
  void spiTransfer(uint8_t* out,size_t n,uint8_t* in) override {
    spi_transaction_t t={}; t.length=n*8; t.tx_buffer=out; t.rx_buffer=in;
    ESP_ERROR_CHECK(spi_device_polling_transmit(device_,&t));
  }
  void spiEndTransaction() override {}
  void spiEnd() override {
    if (device_) { spi_bus_remove_device(device_); device_=nullptr; spi_bus_free(SPI2_HOST); }
  }
 private:
  static void interrupt(void* context) {
    auto cb=*static_cast<void (**)()>(context);
    if (cb) cb();
  }
  void (*callbacks_[49])()={};
  spi_device_handle_t device_=nullptr;
};
