#pragma once

namespace activity {
enum class Node { Gate, Relay };
inline constexpr char gate_topic[] = "property/gate/activity";

void record(Node node, const char* format, ...) __attribute__((format(printf, 2, 3)));
bool takeChanged();
// Called by the main loop. Release the result with cJSON_free.
char* payload(bool gate_only);
}
