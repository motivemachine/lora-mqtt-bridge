# Automatic Home Assistant setup

This Heltec firmware publishes MQTT device discovery. You do not need to copy
entity YAML into Home Assistant. Discovery does not require changes to the gate.
The firmware must still be configured, flashed and tested on the real hardware.

## First setup

1. Have a working MQTT broker and add/configure Home Assistant's MQTT integration
   to connect to it. Keep discovery enabled with the default `homeassistant`
   prefix and birth topic `homeassistant/status` / payload `online`.
2. Put the broker's LAN address, device login and Wi-Fi credentials in ignored
   `include/secrets.h`. If broker ACLs are enabled, allow the bridge to publish
   its `homeassistant/device/<bridge-id>/config`, publish its existing state and
   availability topics, and subscribe to `property/gate/set` and `homeassistant/status`.
3. Build and flash `heltec_v3_433`, attach the correct antenna, and power the board.
4. In Home Assistant, open Settings → Devices & services → MQTT → Devices.
   Look for **Driveway Gate Bridge**. Network/gate-dependent entities can remain
   unavailable until the bridge receives valid gate telemetry. The refresh button
   can request STATUS once the bridge is connected and radio is ready.
5. Wait up to ten seconds for periodic telemetry after entity creation. Add the
   desired entities to a dashboard. Adjust entity names/area in HA as desired.

No previous YAML entities need migration for a fresh installation. The existing
`gate-package.yaml` is an alternative manual setup; do not add its MQTT entities
alongside discovery. Its notification automations are separate examples and can
be adapted using the actual entity IDs assigned by your HA installation.

## Created entities

All 17 entities are grouped under one device:

| Entity | Role |
|---|---|
| Gate inferred | Cover with OPEN/CLOSE, no STOP or percentage-position control |
| Gate open | Explicit OPEN command button; usable when inferred position is unknown |
| Gate close | Explicit CLOSE command button; usable when inferred position is unknown |
| Gate toggle | TOGGLE command button |
| Gate refresh | Read-only STATUS request button |
| Gate battery voltage | Remote gate voltage, suitable for HA history |
| Gate temperature | Remote AHT30 temperature in °C; Home Assistant can display °F using its temperature unit preference |
| Gate humidity | Remote AHT30 relative humidity in % |
| Gate low battery | Remote gate low-battery indicator |
| Gate link | Recent RF reception / link status |
| Gate fault | Text: none, overcurrent, low_drive_voltage, sensor_missing or unknown |
| Gate last seen age | Seconds since a valid gate packet; unavailable before first reception |
| Gate RSSI | Last gate signal strength, dBm |
| Gate SNR | Last gate signal-to-noise ratio, dB |
| Gate uptime | Whole hours reported by a valid fresh health frame |
| Gate received packets | Valid packets received since this bridge boot |
| Last issued command | Last MQTT command accepted for transmission; not an actuation acknowledgement |

Diagnostic entities may appear in the device's diagnostics area. Uptime currently
shares battery-health validity, matching the existing telemetry implementation.
Entity IDs are chosen by HA; use those shown in the UI for automations.
The device does not expose firmware-update/OTA controls, because OTA is deferred.

## Identity, refresh and availability

The discovery topic is `homeassistant/device/<bridge-id>/config`, where the
bridge ID includes its Wi-Fi MAC address. Each component gets that stable ID
plus a fixed component key. Reboots and firmware updates keep identities;
replacing the physical bridge changes them. MQTT command/state topics remain
unchanged. This installation currently assumes one active bridge for this gate.

The full configuration is retained and published at QoS 1. MQTT reconnection or
HA's `online` birth message requests a refresh; repeated requests coalesce and
queue/allocation failures retry. Configuration/state refresh does not transmit a
LoRa command. The bridge's existing MQTT-reconnect STATUS poll remains read-only.
State is refreshed periodically, so a late HA subscription catches the next report.

Every entity requires bridge availability. Cover, battery and radio diagnostics
also use their appropriate gate/state/battery availability, all combined with
`availability_mode: all`. A live bridge cannot make expired gate voltage healthy.
Temperature and humidity additionally use their own environmental packet
freshness topic. Environmental packet loss therefore marks only those two
entities unavailable and does not make gate status offline.
Unknown boot/command-pending position is unavailable; reported closed/open is
still inferred. The canonical gate assumes CLOSED at startup without endpoint
sensors. Discovery does not change the 150-minute gate/battery expiry thresholds.

## Updating or removing discovery

Future firmware can update retained configuration under the same device topic
and stable component IDs. For component removal, follow HA's device-discovery
removal sequence (publish the retired component with only its platform, then
omit it in the next complete configuration); do not silently change its unique ID.

To remove this whole discovered device, first stop the bridge (otherwise it
will announce again on reconnect/HA startup), then use the MQTT integration's
publish tool to send an **empty payload with retain enabled** to its exact
`homeassistant/device/<bridge-id>/config` topic. This is metadata cleanup; it
must not be sent to `property/gate/set`. No removal was performed during development.

## Verification still needed on your system

Check initial creation, HA restart, broker reconnect, invalid/expired voltage,
RF loss and bridge power loss. Confirm no STOP control appears, commands use
retain off and QoS 0, entity counts stay stable after refresh, and HA restart
never sends a movement command. No live broker/HA installation or gate was used
to implement this feature.

References: [HA MQTT discovery](https://www.home-assistant.io/integrations/mqtt/#mqtt-discovery),
[MQTT cover](https://www.home-assistant.io/integrations/cover.mqtt/),
[MQTT sensors](https://www.home-assistant.io/integrations/sensor.mqtt/).

The last-command sensor preserves its existing `command_result` component/unique
ID while changing its name and state topic. Its entity ID may therefore still end
in `gate_command_result`; custom names may need manual adjustment in HA.
See [dashboard toggle setup](dashboard-toggle.md).
