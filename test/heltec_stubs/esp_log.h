#pragma once
inline void fake_log(const char*,const char*,const char*,int) {}
#define ESP_LOGE(a,b,c,d) fake_log(a,b,c,d)
