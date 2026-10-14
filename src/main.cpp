#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "gateway_config.h"

extern "C" void app_main(void) {
    ESP_LOGI("bridge", "Gateway band %d, configured radio frequency %ld Hz", GATEWAY_BAND, static_cast<long>(LORA_FREQUENCY_HZ));
    ESP_LOGI("bridge", "Scaffold ready; MQTT and radio transport are not implemented.");
    for (;;) { vTaskDelay(pdMS_TO_TICKS(1000)); }
}
