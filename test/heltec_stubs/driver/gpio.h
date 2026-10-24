#pragma once
#include <stdint.h>
#include <assert.h>
using gpio_num_t=int; using gpio_int_type_t=int;
constexpr int GPIO_INTR_POSEDGE=1,GPIO_INTR_NEGEDGE=2,GPIO_INTR_DISABLE=0;
constexpr int GPIO_MODE_OUTPUT=1,GPIO_MODE_INPUT=0,ESP_OK=0,ESP_ERR_INVALID_STATE=1;
#define ESP_ERROR_CHECK(x) assert((x)==ESP_OK)
struct gpio_config_t { uint64_t pin_bit_mask; int mode; };
extern int fake_pins[49];
inline int gpio_config(gpio_config_t*) { return ESP_OK; }
inline int gpio_set_level(int pin,int value) { fake_pins[pin]=value; return ESP_OK; }
inline int gpio_get_level(int pin) { return fake_pins[pin]; }
inline int gpio_install_isr_service(int) { return ESP_OK; }
inline int gpio_set_intr_type(int,int) { return ESP_OK; }
inline int gpio_isr_handler_add(int,void (*)(void*),void*) { return ESP_OK; }
inline int gpio_isr_handler_remove(int) { return ESP_OK; }
