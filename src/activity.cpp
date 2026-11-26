#include "activity.h"

#include <atomic>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>

#include "cJSON.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"

namespace activity {
namespace {
constexpr unsigned capacity = 20;
struct Entry {
  uint64_t uptime_ms;
  char text[96];
};
struct History {
  Entry entries[capacity];
  unsigned count, next;

  void append(const Entry& entry) {
    entries[next] = entry;
    next = (next + 1) % capacity;
    if (count < capacity) ++count;
  }
};

History bridge_history{}, gate_history{};
portMUX_TYPE history_lock = portMUX_INITIALIZER_UNLOCKED;
std::atomic<bool> changed{false};
}

void record(Node node, const char* format, ...) {
  Entry entry{};
  const char* name = node == Node::Gate ? "Gate" : "Relay 15";
  const int prefix = snprintf(entry.text, sizeof(entry.text), "%s: ", name);
  va_list args;
  va_start(args, format);
  vsnprintf(entry.text + prefix, sizeof(entry.text) - prefix, format, args);
  va_end(args);

  portENTER_CRITICAL(&history_lock);
  entry.uptime_ms = uint64_t(esp_timer_get_time()) / 1000;
  bridge_history.append(entry);
  if (node == Node::Gate) gate_history.append(entry);
  portEXIT_CRITICAL(&history_lock);
  changed.store(true);
}

bool takeChanged() { return changed.exchange(false); }

char* payload(bool gate_only) {
  // Only the main loop serializes. Copy under the lock, then build JSON outside it.
  static History snapshot;
  portENTER_CRITICAL(&history_lock);
  snapshot = gate_only ? gate_history : bridge_history;
  portEXIT_CRITICAL(&history_lock);

  cJSON* root = cJSON_CreateObject();
  if (!root) return nullptr;
  const unsigned newest = (snapshot.next + capacity - 1) % capacity;
  const char* latest = snapshot.count ? snapshot.entries[newest].text : "No activity since boot";
  cJSON* events = cJSON_AddArrayToObject(root, "events");
  bool ok = events && cJSON_AddStringToObject(root, "latest", latest);
  for (unsigned i = 0; ok && i < snapshot.count; ++i) {
    const Entry& entry = snapshot.entries[(newest + capacity - i) % capacity];
    cJSON* event = cJSON_CreateObject();
    if (!event || !cJSON_AddItemToArray(events, event)) {
      cJSON_Delete(event);
      ok = false;
    } else {
      ok = cJSON_AddNumberToObject(event, "uptime_ms", double(entry.uptime_ms)) &&
          cJSON_AddStringToObject(event, "message", entry.text);
    }
  }
  char* result = ok ? cJSON_PrintUnformatted(root) : nullptr;
  cJSON_Delete(root);
  return result;
}
}
