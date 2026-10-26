# Heltec port validation — 2026-10-23

## Automated checks

- Host driver simulations exercise pin selection, private-network modem
  configuration, TCXO voltage, RF-switch control, RX rearming,
  size limits, corrupted-frame handling, TX completion, TX timeout without
  retries and radio initialization failure. Address/undefined-behavior sanitizers
  are enabled. These use a fake RadioLib/HAL, not a physical radio.
- Shared protocol tests cover the existing gate frame format and health extension.
- ESP-IDF 5.4 / PlatformIO `heltec_v3_433` target build passed, including the
  full Wi-Fi/MQTT path using temporary dummy credentials (removed afterward).
  Image size: 950660 bytes / 3145728-byte application partition; static RAM:
  37336 bytes / 327680. No compiler warnings were present in the final build.
- Generated partition binary was decoded and verified: 8 MB flash profile,
  3 MiB factory app, NVS and PHY data; no OTA partitions. Generated console
  configuration confirms UART0/115200 and no secondary USB console.
- Protocol and driver simulations passed with sanitizers. Driver tests also
  require reception to be frozen before checking/reading packet length, so
  another incoming frame cannot invalidate the buffer bounds check.
- No USB upload, live broker connection or gate actuation is performed by these checks.

Host driver test from project root:

```sh
c++ -std=c++11 -Wall -Wextra -Werror -fsanitize=address,undefined -DGATEWAY_BAND=433 -DLORA_FREQUENCY_HZ=430000000 -Itest/heltec_stubs -Iinclude test/heltec_radio_test.cpp -o /tmp/heltec-radio-test
/tmp/heltec-radio-test
```

## Required hardware validation

1. Confirm Heltec WiFi LoRa 32 **V3**, its low-band RF variant and antenna.
   Match 430 MHz, SF7, BW125 kHz, CR4/5, explicit header, preamble 8, private
   sync, normal IQ and disabled hardware CRC to the gate. Software CRC8 remains.
2. Configure ignored credentials, compile, and upload over USB. Check 115200-baud
   diagnostics; confirm OLED logging wakes for traffic, sleeps after three minutes, the
   user LED stays off and radio initialization succeeds.
3. Verify STATUS and gate voltage/health packets first. Use the canonical gate
   firmware in `dual-swing-gate-control/ChatGPT_Refactors`, not this repo's old snapshot.
4. With actuator power disconnected, verify OPEN/CLOSE/TOGGLE packet decoding
   and command rejection. Then follow the canonical gate's commissioning procedure.
5. Verify Wi-Fi/broker reconnect and gate/bridge availability in HA. Check low
   battery, stale voltage and missed-heartbeat behavior with simulated RF/power loss.
6. Power only from a USB supply, without an attached computer, and run an
   extended test in the intended installation location. Keep the antenna out
   of metal shielding and confirm both RF paths there.

The 3 MiB factory application partition provides room for this port and has no
OTA slots. OTA configuration remains deferred. Long-term reliability and
cross-chip radio interoperability require bench validation even after compilation.

## OLED log update

Host tests cover five-entry scrolling, truncation, status/fault/battery formatting,
three-minute inactivity, wake on new packets, wraparound timing, TX completion
consumption and explicit failed-transmit events. A rendered 128x64 font/layout
preview was visually checked. Physical OLED/I2C operation still needs testing.

On hardware, verify that a STATUS reply and its battery packet produce separate
entries, an OPEN transmission produces one TX entry, rejected MQTT commands do
not create TX entries, and frequent MQTT telemetry publications do not prevent
the three-minute sleep. Verify a later RX or TX wakes the screen with retained
history. Disconnecting/failing the OLED must not stop MQTT/radio operation.

OLED update full-network target build passed: 970216 bytes of flash and 38568
bytes static RAM. Temporary dummy credentials were removed after compilation.
No compiler warnings were present. No hardware was flashed.

## MQTT discovery update

The actual C++ discovery builder is host-tested using the ESP-IDF cJSON source
with address/undefined-behavior sanitizers. Tests cover stable/repeated IDs,
different board IDs, device grouping, no STOP/optimistic cover, command retain
settings, birth-message filtering and failure of each allocation point without
publishing a partial configuration. Python checks the generated 13-entity JSON;
Jinja renders voltage, low-battery, fault, age and null-state templates.

These checks do not replace HA schema validation or a live broker integration
test. Follow `docs/home-assistant/discovery.md` on actual hardware to verify
creation, HA restart, MQTT reconnect and availability transitions. No device
was flashed and no discovery data was published to a live broker during development.

The finalized discovery firmware build passed without compiler warnings, using
974860 bytes / 3145728-byte application partition and 38576 bytes static RAM.
Temporary compile-only credentials were removed. The discovery builder produced
6723 bytes of JSON, sent as one retained QoS-1 MQTT message (ESP-MQTT handles
transport fragmentation).

## First hardware boot: SPI lifecycle correction — 2026-10-25

The first supplied hardware log showed a repeating abort in
`RadioHal::spiTransfer`: ESP-IDF reported `invalid dev handle` before network
startup. RadioLib `Module::init()` calls the HAL's virtual `init()` method;
the adapter had only implemented `spiBegin()`, leaving the SPI handle null.

The adapter now overrides `init()` / `term()` to initialize/release SPI, and
repeated initialization is idempotent. The new lifecycle test calls those hooks
through the base interface, then performs a transfer with a mock that rejects
null handles. It reproduces the old adapter failure and passes with the fix.
The existing radio simulations also pass, and the Heltec target compiles.
Previous modem simulations did not exercise this lifecycle, so their passing
results did not establish successful hardware startup. Re-upload and verify
actual startup on the board; no hardware was flashed during this correction.

## First HA connection: QoS-0 state publishing correction — 2026-10-25

Hardware feedback showed successful LoRa battery reception and HA device
creation, but all entities were unavailable. Discovery used QoS 1 with outbox
storage; the shared state publisher used QoS 0 with `store=false`.
ESP-IDF 5.4's `esp_mqtt_client_enqueue()` explicitly does not enqueue QoS-0
messages unless `store=true`, even when connected. As a result, bridge online,
gate availability, telemetry, state and command results were discarded.

The shared outbound state helper now queues QoS-0 messages with `store=true`
and reports queue failures in USB diagnostics. Retain flags are preserved;
commands and the incoming motion queue are unchanged. The regression test
reproduces the SDK's old drop behavior and checks availability, telemetry,
state and command-result queuing plus error propagation. Target compilation
passes; verify live HA availability/data after pulling and re-uploading.

## Last issued MQTT command

Native sanitizer tests cover initial `NONE`, all four accepted command values,
invalid opcode handling and reboot reset. Discovery JSON and template tests
confirm the existing 13 stable component IDs and new sensor name/state topic.
Call-site review confirms the history changes only after the queued MQTT request
passes rejection checks and `send(request.op)` succeeds; automatic STATUS and RX
paths do not update it. Full Heltec V3 433 build uses dummy network configuration.
Hardware flashing and dashboard operation remain to be checked on the installed unit.

## Discrete direction buttons

Discovery now has 15 components. Sanitized native tests exercise actual JSON
construction, allocation failures, unique IDs and the OPEN/CLOSE button payloads.
Both buttons require bridge and gate-link availability but do not require known
position. Existing discovery template checks and the Heltec V3 433 build pass.
No live MQTT command, gate movement or hardware upload was performed.
