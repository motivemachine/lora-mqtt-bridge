#pragma once

#include <stddef.h>
#include <stdint.h>

namespace bridge_ota {
void beginTrial();
bool startServer(const uint8_t* key, size_t key_size);
void observeHealth(bool ready);
bool commandsPaused();
void rebootWhenIdle(bool idle);
}
