#pragma once
#include "FreeRTOS.h"
using SemaphoreHandle_t=void*;
extern int locked;
inline SemaphoreHandle_t xSemaphoreCreateMutex() { return reinterpret_cast<void*>(1); }
inline int xSemaphoreTake(SemaphoreHandle_t,uint32_t) { assert(!locked); ++locked; return pdTRUE; }
inline void xSemaphoreGive(SemaphoreHandle_t) { assert(locked==1); --locked; }
