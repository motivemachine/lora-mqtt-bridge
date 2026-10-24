> Historical XIAO baseline validation. For the current Heltec branch see
> [Heltec validation](heltec-validation.md). The canonical gate firmware and
> corrected Pro Mini target are in dual-swing-gate-control/ChatGPT_Refactors.

# First-pass validation

## Automated checks

- ESP32-C6 PlatformIO builds: gateway_433 and gateway_915 both passed with
  temporary dummy credentials to link the full Wi-Fi/MQTT implementation.
  433 image: 990243 bytes; 915 placeholder: 956471 bytes. The temporary
  credential fixture was removed; no real credentials are tracked.
  The current default 1 MiB application partition has limited headroom; revise
  the 4 MiB flash partition layout before expanding features or adding OTA.
- Shared protocol tests: CRC-8 reference vector, command framing, direction,
  packet lengths, corrupted packets, invalid enums/flags, health validity,
  and compatibility with original status/fault/low-battery frames.
- Host gate simulation: initial unknown position, idle STATUS handling, health
  voltage encoding, low/recovery hysteresis, invalid/disagreeing sensors,
  corrupted commands, duplicate TOGGLE, explicit fault recovery, relay-off
  fault handling and hourly schedule.
- Host tests run with address/undefined-behavior sanitizers. Stubs replace
  hardware; they cannot validate electrical behavior, radio interoperability,
  actual I2C failures, timing or physical motor safety.
- The Pro Micro target build was attempted but the installed AVR compiler fails
  with `Bad CPU type in executable` (Intel-only compiler on this Mac). Until
  compiled with a working AVR toolchain, the gate target build is unverified.
- Home Assistant YAML syntax parsing passed. Actual HA configuration validation and a
  broker integration test remain to be done. No credentials or live broker were used.

Host tests (from project root, with a working C++11 compiler):

```sh
c++ -std=c++11 -Wall -Wextra -Werror -fsanitize=address,undefined -Iinclude test/protocol_test.cpp -o /tmp/bridge-protocol-test
/tmp/bridge-protocol-test
c++ -std=c++11 -Wall -Wextra -Werror -fsanitize=address,undefined -Itest/stubs -Iinclude test/gate_test.cpp -o /tmp/bridge-gate-test
/tmp/bridge-gate-test
```

## Bench work before installation

1. Confirm Pro Micro clock/voltage, existing relay wiring and actual INA219
   shunts. Compile the gate target, then start with actuator supply disconnected.
2. Configure local credentials and broker ACLs. Clear retained gate commands.
   Confirm OPEN/CLOSE/TOGGLE map to exactly one RF transmission; arbitrary,
   retained, fragmented and reconnect-stale commands must not move the gate.
3. Verify radio frequency/modem parameters and both frame directions with two
   real radios. Check packet loss, busy rejection and lack of automatic retries.
4. Compare reported voltage to a meter, confirm sensor agreement, set battery
   thresholds for the installed chemistry and test recovery hysteresis.
5. Confirm hourly health/status, ten-minute battery reports, requested refresh,
   independent stale-battery handling and the 150-minute gate offline timeout.
   Test bridge loss, gate power loss and RF loss separately in Home Assistant.
6. Reconnect/reboot MQTT, Wi-Fi, HA and both controllers. Verify no delayed
   movement and no false closed indication at boot. HA startup/reload while
   already low/offline should be tested; example `for` timers restart on HA restart.
7. With mechanical precautions, verify local buttons/HomeLink, overcurrent,
   missing sensors and motion timeout before remote actuation. These controls
   do not provide measured limit/obstacle detection. No STOP command exists.

Periodic telemetry can reveal a stalled telemetry path, but there is no
independent watchdog recovery or battery capacity/solar charging diagnosis.
Telemetry and transport remain unauthenticated over RF; rolling-code security
and OTA are explicitly deferred.
