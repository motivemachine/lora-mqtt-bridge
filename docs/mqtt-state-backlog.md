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

## Correction

- State reporting uses a fixed-capacity **32-topic latest-value mailbox plus two large activity mailboxes**, not a
  FIFO of every historical snapshot. Repeated unchanged values do not accumulate.
- A dedicated FreeRTOS task writes QoS-0 state publications directly with
  `esp_mqtt_client_publish`; it can drain several updated topics without waiting
  for the MQTT task's inbound poll between every state message.
- Radio/application code only updates the mailbox. A slow network write blocks
  the publishing task, never holds the mailbox mutex, and does not execute in
  the radio polling loop.
- If a network write fails, only the CURRENT value remains pending; an old failed
  ON snapshot cannot overwrite a newer OFF. An already in-flight socket write
  cannot be cancelled, but subsequent pending updates use latest state only.
- Pending state is discarded across connection generations. Main-loop reconnect
  reporting rebuilds current values. HA birth deliberately republishes the
  latest cached values even when unchanged, supporting HA restarts.
- Round-robin selection prevents a busy diagnostics topic starving output state.
  Topics up to 95 bytes and ordinary state payloads up to 511 bytes are accepted.
  The two activity topics have dedicated 16 KiB slots (up to 16,383 payload bytes),
  preserving the deployed 20-event JSON snapshots without consuming ordinary
  output slots. A 24 KiB publisher stack reserves room for these snapshots and
  transport calls. Oversize
  or excess-topic updates fail visibly rather than silently truncating.

Discovery metadata retains its existing low-volume QoS-1 enqueue behavior. This
change does not alter entity IDs, topics, discovery, LoRa frames, command queues,
relay hardware/firmware, gate protections, OTA layout, or automatic command retry
policy. Latest-state publication may coalesce a short-lived
`transmitted_unconfirmed` into `confirmed`; command-result is a current diagnostic
state, not a guaranteed event/audit stream.

## Verification and rollout

- ASan/UBSan native tests pass for 10,000 rapid ON/OFF changes collapsing to the
  latest OFF/OFF values, duplicate suppression, capacity/length checks, fairness,
  failed in-flight publication with a concurrent newer value, reconnect generation
  discard, and HA birth refresh.
- Existing relay/gate protocol, relay discovery, and Heltec radio tests pass.
- Full Heltec firmware build passes, preserving signed OTA and rollback support.
- The combined correction is on `fix/deployed-gate-relay-mqtt`, based on the exact
  deployed commit `c56eb40` / `feature/gate-device-activity`, now preserved on
  Gitea. Gate/bridge activity and discovery source files match that base exactly.
  It has NOT been deployed to the installed bridge.
- The earlier wrong-baseline candidate `2d20b82` was uploaded and did not complete
  its health trial; the bridge returned to c56eb40. Its trial failure cause is
  not established without runtime logs. This branch adds explicit startup-failure
  handling, removes assertion side effects, reserves transport/large-message stack,
  and tests large activity snapshots, but those checks do not replace a fresh
  on-device trial.

After updating the bridge, verify that (1) a manual STATUS request updates HA
promptly when RF is good, (2) rapid independent relay commands settle to the same
state on device/OLED/HA, (3) HA/broker reconnect restores current state without
old transitions, and (4) gate controls and availability remain intact. No relay
firmware reflash is required for this publishing-path correction.
