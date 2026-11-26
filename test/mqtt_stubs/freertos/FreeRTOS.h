#pragma once
#include <assert.h>
#include <stdint.h>
#define configASSERT(v) assert(v)
#define pdTRUE 1
#define pdPASS 1
#define portMAX_DELAY 0xffffffffu
#define pdMS_TO_TICKS(v) (v)
