# MQTT and Home Assistant first pass

For the complete human-readable inventory, see [available commands and fields](command-reference.md).

Configure ignored `include/secrets.h` from the example. Host must be the LAN
address of your broker, not localhost. This pass uses MQTT TCP/1883 on a trusted
local network; TLS, OTA and authenticated/replay-protected RF are future work.

Publish exactly `OPEN`, `CLOSE`, `TOGGLE`, or `STATUS` to `property/gate/set`.
Use QoS 0, retain false. Delete any old retained message from that topic before
use. Retained deliveries are rejected. A newly published retained command can
still reach a live subscriber as a normal message: configure publishers correctly.
Commands use clean sessions, a one-entry volatile queue, connection generations
and a two-second expiry; disconnect drops pending work. Nothing persists motion
commands across resets. The bridge requires recent gate telemetry before motion.
No broker ACLs are configured by firmware: restrict command publishers at the broker.

| Topic | Contents |
|---|---|
| property/bridge/433/availability | retained online; retained offline MQTT last will |
| property/gate/availability | retained online after valid RF; offline after 150 minutes without RF |
| property/gate/state/availability | offline also when inferred endpoint is unknown |
| property/gate/state | open, closed, unknown; position is inferred |
| property/gate/telemetry | JSON position, position_basis, motion, fault, battery_voltage, low_battery, last_seen_age_s, received_packets, rssi, snr, gate_uptime_hours |
| property/gate/battery/availability | online only for fresh valid voltage |
| property/gate/low_battery/availability | online for fresh battery indication, including legacy low-battery packet |
| property/gate/command_result | transmitted_unconfirmed or a rejection reason; never proof of actuation |

Telemetry/state are not retained. Availability is refreshed on connection;
Home Assistant must require both bridge and gate availability so retained gate
online cannot hide a disconnected bridge. Last-will detection takes the MQTT
keepalive timeout, not zero time. Telemetry publishes on RF reception and every
10 seconds, with packet age increasing between real gate receptions. Expired
battery readings become JSON null/unavailable, not zero or a fabricated healthy state.

[Automatic discovery](home-assistant/discovery.md) creates a single device with
gate controls, voltage/low-battery/link sensors and diagnostics. The bridge
publishes a retained QoS-1 device configuration on MQTT connect and Home
Assistant's default `homeassistant/status` birth message. Commands from the
created entities remain QoS 0 with retain off. Discovery refresh only sends
metadata/state; it does not command gate movement.

The [manual package](home-assistant/gate-package.yaml) is an alternative, not
required alongside discovery. Do not install its entity definitions as well.
Its warning automations can be adapted separately to the discovered entity IDs.
Discovery creates entities, not automations or a prebuilt dashboard.

Configure Home Assistant Recorder to retain battery-voltage history. Low voltage
and changes in trends can prompt inspection, but do not identify battery ageing,
cold, shading or charging failure by themselves. Thresholds are provisional:
12.0 V low / 12.4 V recovery in gate firmware, with hysteresis; adjust for actual
battery chemistry, nominal voltage and operating conditions before deployment.

With the old gate firmware, state/fault/legacy low-battery decoding works but
numeric voltage, health uptime and hourly check-ins require the updated gate.
This branch targets only the USB-powered Heltec V3 433 MHz board. The onboard OLED displays recent packets; the local
battery connector is unused. Reported battery voltage is the remote gate's
INA219 measurement, not a bridge battery. Use the canonical Pro Mini gate
firmware in `dual-swing-gate-control/ChatGPT_Refactors`; the historical `gate/`
snapshot in this repo is not the deployment source.

## Last issued command

`property/gate/last_issued_command` publishes `OPEN`, `CLOSE`, `TOGGLE`, or
`STATUS` after a command received over MQTT is accepted for radio transmission.
Home Assistant displays it as **Last issued command**. It is not an acknowledgement
or proof of completed movement. Rejected commands, automatic startup/reconnect
status requests, and local/HomeLink operation do not change this value.
It starts as `NONE` after bridge reboot and is repeated every ten seconds and
on reconnect/discovery refresh; it is not retained or saved to flash.
The existing `property/gate/command_result` topic remains available for technical
transmit/rejection diagnostics, but no longer drives the discovered sensor.
