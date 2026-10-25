#pragma once
#include "gpio.h"
using spi_device_handle_t=void*;
constexpr int SPI2_HOST=2,SPI_DMA_DISABLED=0;
struct spi_bus_config_t { int sclk_io_num,miso_io_num,mosi_io_num,quadwp_io_num,quadhd_io_num,max_transfer_sz; };
struct spi_device_interface_config_t { int clock_speed_hz,spics_io_num,queue_size; };
struct spi_transaction_t { unsigned length; void* tx_buffer; void* rx_buffer; };
inline int spi_bus_initialize(int,spi_bus_config_t*,int) { return ESP_OK; }
inline int spi_bus_add_device(int,spi_device_interface_config_t*,void** handle) { *handle=reinterpret_cast<void*>(1); return ESP_OK; }
inline int spi_device_polling_transmit(void* handle,spi_transaction_t*) { assert(handle); return ESP_OK; }
inline int spi_bus_remove_device(void*) { return ESP_OK; }
inline int spi_bus_free(int) { return ESP_OK; }
