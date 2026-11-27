# MQTT state backlog correction — 2026-11-26

## Observed behavior

The user reported that the relay's actual outputs and Heltec OLED agreed, but
Home Assistant switches could revert to an old indicated state after rapid
commands. Refresh status appeared on the OLED immediately while HA updates were
delayed by nearly a minute. A later `confirmed` command result did not synchronize
the two HA switches.

Read-only HA activity review for LoRa AC Relay 15 showed, among other entries:
- 15:50:14: `transmitted_unconfirmed`.
- 15:50:34/35: both light entities changed to ON.
- 15:50:53: another `transmitted_unconfirmed`.
- 15:51:09: `confirmed`.
- 15:51:39: Interior Lights changed to OFF, while Floodlight still showed ON.

These are HA event timestamps, not measured radio timing. No physical relay
commands were issued during investigation. The user's independently observed
OLED/device state was both OFF.

## Cause in source

The old `mqtt_output::state` stored every QoS-0 state snapshot in ESP-MQTT's FIFO
outbox using `esp_mqtt_client_enqueue(..., store=true)`. In the bundled ESP-IDF
5.4 client, the MQTT task processes one QUEUED outbox message per loop, then
normally waits up to the default 1000 ms for inbound traffic. Enqueuing state
messages does not wake that transport read wait. Inbound MQTT traffic can shorten
the wait, so drain rate varies rather than always being exactly one per second.

Periodic gate+relay reporting alone generates roughly 12–13 publications every
ten seconds when the relay is online, before per-command, TX-result, STATE, EVENT
and discovery bursts. That can exceed the idle drain rate indefinitely. The
OLED reads decoded radio state directly; HA consumes delayed MQTT publications.
Command results and the two switches are separate queued messages, so delivery
of `confirmed` does not imply the following/latest output states have arrived.

This source defect strongly explains the observed delay and outdated HA state;
it was not diagnosed as a malfunctioning relay or an RF failure. The correction
still needs validation on the running installation.

## Disconnect regression and correction

Home Assistant MCP showed all 26 enabled MQTT entities unavailable after the
`613e7b1` deployment. Mosquitto repeatedly accepted the bridge login and then
closed its connection with `oversize packet`. All 26 entities use the same
bridge availability topic. The broker did not identify the offending publish.
The OTA trial checks radio health and MQTT connection before discovery is sent,
so successful confirmation alone cannot validate post-trial MQTT traffic.

- State reports use a bounded latest-value cache. Repeated or superseded reports
  do not accumulate while MQTT is busy.
- Discovery and state use the ESP-MQTT outbox encoder. Only the publisher worker
  admits state packets and it waits for an empty outbox before admitting one.
  ESP-MQTT's read poll interval is 25 ms so the outbox can drain promptly.
- The state cache is reset on disconnect and rebuilt on reconnect. Home Assistant
  birth requests a fresh snapshot. An already queued packet is owned by ESP-MQTT
  until it is sent or expires.
- The two activity topics have dedicated 16 KiB slots, preserving the 20-event
  JSON snapshots. The publishing task has room for a snapshot and SDK calls.

The gate and relay discovery, topics, entity IDs, control protocols, and signed
OTA layout are preserved. Command result is a diagnostic state. A quick
`confirmed` can supersede a pending `transmitted_unconfirmed` for the same topic.

## Verification and rollout

- ASan/UBSan native tests pass for 10,000 rapid ON/OFF changes collapsing to the
  latest OFF/OFF values, duplicate suppression, capacity/length checks, fairness,
  failed in-flight publication with a concurrent newer value, reconnect generation
  discard, and HA birth refresh.
- Existing relay/gate protocol, relay discovery, and Heltec radio tests pass.
- Full Heltec firmware build passes, preserving signed OTA and rollback support.
- The [deployed release](http://localhost:3000/cale/LoRa-MQTT-Bridge/releases/tag/heltec-ota-2026-11-26) pins source `ca57379`. On 2026-11-26 the verified ELF digest was `6a12ae1aaeb1211ee3d38371b89d48da9add1f824bf4c7ff361c2ce071c54605`. The signed image booted in `ota_1` and passed the health trial.
- Home Assistant MCP confirmed both relay status replies and a rapid ON/OFF pair with recorded changes about 200 ms apart. Gate position and health telemetry resumed. The owner confirmed relay operation and gate open/close. At the release check, all 26 enabled MQTT entities were available and Mosquitto had logged no disconnect since the updated bridge connected.

After updating the bridge, verify that (1) a manual STATUS request updates HA
promptly when RF is good, (2) rapid independent relay commands settle to the same
state on device/OLED/HA, (3) HA/broker reconnect restores current state without
old transitions, and (4) gate controls and availability remain intact. No relay
firmware reflash is required for this publishing-path correction.
