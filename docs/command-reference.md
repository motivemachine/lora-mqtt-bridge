# Available MQTT and LoRa commands

This is the current interface for the Heltec implementation on `main`. It describes
implemented firmware, not hardware-tested guarantees. Update this document
when adding or changing commands, devices, topics or telemetry fields.

## What connects to what

Home Assistant → MQTT broker → USB-powered Heltec V3 bridge → LoRa → gate
controller. Gate reports travel back through the same path to Home Assistant.

The bridge handles Wi-Fi, MQTT and packet translation. The gate controller
handles the motors, HomeLink/buttons, current protection and battery sensing.
The gate controller's maintained firmware is in
[dual-swing-gate-control / ChatGPT_Refactors](http://localhost:3000/cale/dual-swing-gate-control/src/branch/ChatGPT_Refactors/software).

Only the gate is currently supported. Home Assistant device discovery is
implemented. The 915 MHz devices/protocol, arbitrary raw-packet forwarding and
OTA are not implemented.

## Commands Home Assistant can send

All four commands use MQTT topic **`property/gate/set`**, with an exact
uppercase text payload, QoS **0** and **retain off**. Send text, not JSON or hex.

| MQTT payload | Connected function | LoRa command | What the gate does |
|---|---|---|---|
| `OPEN` | Gate open control | `0x01` | Starts opening if idle and sensors permit operation; can deliberately retry after a fault. |
| `CLOSE` | Gate close control | `0x02` | Starts closing if idle and sensors permit operation; can deliberately retry after a fault. |
| `TOGGLE` | Gate toggle button | `0x03` | Chooses close if its inferred position is open, otherwise open. Ignored while moving or faulted. |
| `STATUS` | Gate refresh button | `0x04` | Requests status and, with updated gate firmware, battery health. Does not move the gate. |

For example, publishing `OPEN` to `property/gate/set` makes the bridge build
and transmit an addressed gate packet containing command `0x01`. The command
byte is a field inside a complete packet, not the whole LoRa transmission.
There is **no STOP command** and no percentage-position control.

### Delivery behavior

- A motion command requires a valid gate packet received within the last 150 minutes.
- After sending a motion command, the bridge rejects further requests for
  35 seconds, including STATUS. It does not queue them for later movement.
- Pending work expires after two seconds and is discarded across MQTT disconnects.
- The bridge does not automatically retry motion commands.
- Retained deliveries, unsupported payloads and fragmented commands are rejected.
  Publishers must still use retain off; see [MQTT setup](mqtt-topics.md).
- Sending a packet does not prove the gate accepted a command. Status reports
  are not a dedicated ACK/NACK or confirmation of a measured endpoint.

## Messages received from the gate

| LoRa message | Meaning | What Home Assistant receives |
|---|---|---|
| Status `0x80` | Inferred position, motion and fault code | State topic and JSON telemetry |
| Fault `0x81` | Fault code and inferred position | JSON fault/position and state availability |
| Legacy low battery `0x82` | Low-battery warning without a numeric voltage | Low-battery indication; voltage becomes unavailable |
| Health `0x83` | Battery millivolts, validity/low flags and controller uptime | Voltage in volts, low-battery flag and uptime in JSON |

The updated gate sends status/health at startup, hourly while idle and after
STATUS requests. Battery sampling and health reports also occur every ten
minutes while idle. Radio reports wait until motor movement finishes.

Position is **inferred**, not measured by limit sensors. The canonical gate
firmware assumes CLOSED after boot. A fault makes its position unknown. The
bridge clears its last position after transmitting a motion command and waits
for a gate report rather than guessing that movement succeeded.

## Topics published by the bridge

| MQTT topic | Contents / connection |
|---|---|
| `property/gate/state` | `open`, `closed`, `opening`, `closing` or `unknown`; feeds the HA cover. Current gate firmware defers radio TX while moving, so intermediate motion states normally are not observed. |
| `property/gate/telemetry` | JSON fields listed below; feeds sensors and diagnostics. |
| `property/gate/command_result` | Command accepted for transmission or rejected by the bridge; values below. |
| `property/bridge/433/availability` | Bridge MQTT connection: `online` / `offline`; retained last will on connection loss. |
| `property/gate/availability` | Recent gate RF reception: `online` / `offline`; offline after 150 minutes without a valid packet, or a radio failure. |
| `property/gate/state/availability` | Whether recent gate state is known enough to display; can be offline while the gate link remains online. |
| `property/gate/battery/availability` | Whether numeric gate voltage is valid and fresh. |
| `property/gate/low_battery/availability` | Whether the gate's low-battery indication is valid and fresh. |

All availability topics use `online` / `offline` and are retained. State,
telemetry and command results are not retained. HA entities must check bridge
availability as well as their individual availability topic.

### JSON fields on `property/gate/telemetry`

These are outgoing fields, not additional command inputs.

| Field | Meaning / units |
|---|---|
| `position` | Last inferred `open`, `closed` or `unknown`. Use availability to determine freshness. |
| `position_basis` | Always `inferred`; does not assert physical endpoint sensing. |
| `motion` | `idle`, `opening` or `closing`, from the last applicable report. |
| `fault` | Numeric fault code below, or `null` when no applicable state is held. |
| `battery_voltage` | **Remote gate battery** voltage in volts; `null` if invalid/stale. Not the Heltec battery connector. |
| `low_battery` | JSON `true` / `false`, or `null` if unknown/stale. |
| `last_seen_age_s` | Seconds since the last valid gate packet; `null` before the first packet. |
| `received_packets` | Number of valid gate packets received since this bridge boot. |
| `rssi` | Radio signal strength in dBm; not meaningful before reception. |
| `snr` | Radio signal-to-noise ratio in dB; not meaningful before reception. |
| `gate_uptime_hours` | Whole hours reported in a valid fresh health frame, or `null`; wraps at 65536 hours. |

Battery values expire after 150 minutes without a fresh battery indication.
Telemetry publishes on valid reception and every ten seconds; repeated MQTT
reports do not mean a new LoRa packet arrived. Fault/position/motion can remain
as historical values after RF loss: availability is the freshness indicator.
Current provisional battery thresholds are below 12.0 V for low, recovering
at 12.4 V or above. Confirm these for the installed battery chemistry.

### Fault codes

| Code | Meaning |
|---|---|
| `0` | No fault reported |
| `1` | Motor overcurrent |
| `2` | Drive voltage too low |
| `3` | Current sensor missing / unavailable at startup |

### Command results

| Value on `property/gate/command_result` | Meaning |
|---|---|
| `transmitted_unconfirmed` | Radio transmission was started; not a gate acknowledgement or proof of TX completion. |
| `rejected_command` | Payload is not one of the four exact commands. |
| `rejected_retained` | MQTT delivery was marked retained. |
| `rejected_fragmented` | Command was not delivered as one complete fragment. |
| `rejected_busy` | One-entry command queue was full, or the 35-second motion cooldown is active. |
| `rejected_expired` | Request is too old or belongs to an earlier/disconnected MQTT connection. |
| `rejected_radio_offline` | Radio initialization or operation has failed. |
| `rejected_gate_offline` | No sufficiently recent gate packet; motion is not sent. |
| `rejected_radio_busy` | Radio did not start transmission, for example because it was already transmitting. |

## What appears on the OLED

The latest five entries scroll upward, newest at the bottom. Examples include
`TX OPEN`, `RX CLOSED`, `RX BAT 12.67V`, `RX LOW BATTERY`, and
`RX FAULT OVERCURRENT`. A failed transmission adds `TX OPEN FAILED` or the
corresponding command. Unlike the MQTT result above, an OLED `TX OPEN` entry
is added after radio TX completion; it still does not prove gate acceptance.

The display sleeps after three minutes without logged LoRa activity. New
activity wakes it; history stays in RAM during sleep and clears on reboot.
Raw received frames and initiated transmit frames are also available over USB serial.

## Home Assistant discovery

The bridge publishes retained device configuration to
`homeassistant/device/<bridge-id>/config` and listens for `online` on
`homeassistant/status`. It creates gate controls, battery/link sensors and
diagnostics without entity YAML. See [setup and entity list](home-assistant/discovery.md).
Discovery/birth messages configure HA; they are not LoRa control commands.

## Planned additions

- Verify discovery and entity behavior on the installed HA/broker.
- Authenticated bridge OTA with rollback: allow future firmware to add MQTT
  commands, telemetry fields and device handlers over Wi-Fi. The current flash
  layout has one application slot and must be changed to support this.
- Additional devices/protocols and 915 MHz hardware, once selected.
- Optional authenticated rolling-code/replay protection, much later.

Bridge OTA will not update the Pro Mini gate controller. New remote-device
features or packet formats may require a separate gate/device firmware update.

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

## Explicit Home Assistant direction buttons

Discovery provides **Gate open** and **Gate close** button entities in addition
to the inferred cover, toggle and refresh controls. They publish non-retained
`OPEN` and `CLOSE` to `property/gate/set` at QoS 0. Availability depends on the
bridge and gate link, not on knowing the inferred position. Existing command
expiry, movement cooldown and gate protections still apply.

The gate's `ChatGPT_Refactors` firmware permits explicit direction commands even
if the assumed position already matches. This can recover a partial stroke or
incorrect assumption, but cannot guarantee a mechanical fault is cleared or
verify the actual endpoint: position remains inferred. Commands while the gate
is moving are ignored. No gate firmware change is required for these buttons.
