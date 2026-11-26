#pragma once
#include <stdint.h>
extern int64_t activity_time;
inline int64_t esp_timer_get_time() { return activity_time; }
