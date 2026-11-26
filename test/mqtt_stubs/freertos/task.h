#pragma once
#include "FreeRTOS.h"
using TaskHandle_t=void*;
extern void (*task_function)(void*);
inline int xTaskCreate(void (*task)(void*),const char*,unsigned,void*,unsigned,TaskHandle_t* handle) {
  task_function=task; *handle=reinterpret_cast<void*>(1); return pdPASS;
}
inline void xTaskNotifyGive(TaskHandle_t) {}
inline uint32_t ulTaskNotifyTake(int,uint32_t) { return 0; }
