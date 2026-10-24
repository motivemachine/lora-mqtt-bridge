> Historical snapshot only. The current gate firmware and corrected Pro Mini
> build target live in [dual-swing-gate-control / ChatGPT_Refactors](http://localhost:3000/cale/dual-swing-gate-control/src/branch/ChatGPT_Refactors/software).
> Do not use the Pro Micro target below for the installed gate controller.

# Updated gate firmware (first pass)

Derived from the unchanged `../reference/GateController_v2_main.cpp` for the
existing ATmega32U4 Pro Micro relay controller. This is not ESP32 firmware.
Build with `pio run -d gate`; the provisional board profile is 5 V / 16 MHz
SparkFun Pro Micro. Confirm the actual board clock/voltage before uploading.
No upload was performed as part of implementation.

Adds hourly status + battery/uptime health packets, 10-minute battery sampling,
STATUS-request battery refresh, battery low/recovery hysteresis, explicit radio
parameters, and UNKNOWN position at boot. Existing relay/motor protections and
physical/HomeLink inputs are preserved. Both INA219 sensors were confirmed by
the user to measure the battery supply continuously. Their finite in-range
readings must agree within 1 V; otherwise battery telemetry is invalid.

Confirm the actual 0.1-ohm shunts, voltage calibration, thresholds and wiring.
Bench-test with actuator power disconnected first. A status response or timeout
completion does not establish physical position. No automatic motion retries,
rolling-code security, OTA, or independent gate watchdog recovery is included.
Radio status is deferred during motor operation as in the reference controller.
A missing heartbeat detects some hangs/power/link failures; it cannot distinguish
which occurred or prove all controller functions are healthy.
