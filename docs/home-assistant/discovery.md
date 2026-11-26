# Automatic Home Assistant setup

This Heltec firmware publishes MQTT device discovery. You do not need to copy
entity YAML into Home Assistant. Discovery does not require changes to the gate.
See the [bridge OTA guide](../bridge-ota.md) for USB bootstrap and updating an
existing OTA installation.

## First setup

1. Have a working MQTT broker and add/configure Home Assistant's MQTT integration
   to connect to it. Keep discovery enabled with the default `homeassistant`
   prefix and birth topic `homeassistant/status` / payload `online`.
2. Put the broker's LAN address, device login and Wi-Fi credentials in ignored
   `include/secrets.h`. If broker ACLs are enabled, allow the bridge to publish
   `homeassistant/device/<bridge-id>/config`, `homeassistant/device/<bridge-id>-monitor/config`,
   and the [relay discovery topic](../relay-ac.md). Allow the existing state and
   availability topics, plus `property/gate/activity` and
   `property/bridge/<bridge-id>/activity`. Keep the existing MQTT subscriptions.
3. Build and flash `heltec_v3_433`, attach the correct antenna, and power the board.
4. In Home Assistant, open Settings → Devices & services → MQTT → Devices.
   Look for **Driveway Gate**, **Driveway Gate Bridge** (or the bridge's existing
   custom name), and **LoRa AC Relay 15**. Assign the gate and relay their own
   areas as needed. Network/gate-dependent entities can remain
   unavailable until the bridge receives valid gate telemetry. The refresh button
   can request STATUS once the bridge is connected and radio is ready.
5. Wait up to ten seconds for periodic telemetry after entity creation. Add the
   desired entities to a dashboard. Adjust entity names/area in HA as desired.

No previous YAML entities need migration for a fresh installation. The existing
`gate-package.yaml` is an alternative manual setup; do not add its MQTT entities
alongside discovery. Its notification automations are separate examples and can
be adapted using the actual entity IDs assigned by your HA installation.

## Created entities

The **Driveway Gate** device has these entities:

| Entity | Role |
|---|---|
| Gate inferred | Cover with OPEN/CLOSE, no STOP or percentage-position control |
| Gate open | Explicit OPEN command button; usable when inferred position is unknown |
| Gate close | Explicit CLOSE command button; usable when inferred position is unknown |
| Gate toggle | TOGGLE command button |
| Gate refresh | Read-only STATUS request button |
| Gate battery voltage | Remote gate voltage, suitable for HA history |
| Gate low battery | Remote gate low-battery indicator |
| Gate link | Recent RF reception / link status |
| Gate fault | Text: none, overcurrent, low_drive_voltage, sensor_missing or unknown |
| Gate last seen age | Seconds since a valid gate packet; unavailable before first reception |
| Gate RSSI | Last gate signal strength, dBm |
| Gate SNR | Last gate signal-to-noise ratio, dB |
| Gate uptime | Whole hours reported by a valid fresh health frame |
| Gate received packets | Valid packets received since this bridge boot |
| Last issued command | Last MQTT command accepted for transmission; not an actuation acknowledgement |
| Activity | Gate-only MQTT commands and rejections, LoRa sends and received gate telemetry |

Diagnostic entities may appear in the device's diagnostics area. Uptime currently
shares battery-health validity, matching the existing telemetry implementation.
Entity IDs are chosen by HA; use those shown in the UI for automations.
The bridge receives firmware updates through its dedicated OTA tool.

## Activity monitors

Open **Activity** under either device's diagnostics. The sensor state is the
latest event. The `events` attribute contains the last 20 entries for that
monitor, newest first, with milliseconds since the bridge boot and event text.
The bridge monitor includes gate and relay activity. The gate monitor only
includes the gate, with its own 20-entry history. Transmit events describe the
local radio result. Received packets and the relay's reply timeout have their
own entries. History is in memory and starts fresh each bridge boot.

To show the gate history in a Home Assistant dashboard, add a Markdown card and
replace the example entity ID with the one shown under the gate's Diagnostics.
Use the bridge's Activity entity ID for the combined view.

```yaml
type: markdown
title: Gate activity
content: |
  {% for event in state_attr('sensor.driveway_gate_activity', 'events') or [] %}
  - {{ (event.uptime_ms / 1000) | round(1) }} s after boot · {{ event.message }}
  {% else %}
  No events reported.
  {% endfor %}
```

## Identity, refresh and availability

The gate keeps the original discovery topic `homeassistant/device/<bridge-id>/config`.
The 15 existing component keys and bridge-derived entity unique IDs stay the same.
The payload now assigns those entities to device identifier `lora-gate-13`,
linked through `via_device` to the existing bridge identifier. The bridge
announces its Activity entity on `homeassistant/device/<bridge-id>-monitor/config`
with the original bridge identifier, preserving its device name override and
area. The relay keeps its existing discovery topic and device identifier.
Replacing the physical bridge still changes the bridge-derived unique IDs.

On upgrade, let MQTT discovery update in place. Assign **Driveway Gate** its
area in Home Assistant and confirm the existing entity IDs still work. Review
automations and dashboard cards that target a device ID or the Office area.
Existing entity-specific area overrides may need adjustment.

The full configuration is retained and published at QoS 1. MQTT reconnection or
HA's `online` birth message requests a refresh; repeated requests coalesce and
queue/allocation failures retry. Configuration/state refresh does not transmit a
LoRa command. The bridge's existing MQTT-reconnect STATUS poll remains read-only.
State is refreshed periodically, so a late HA subscription catches the next report.

Every entity requires bridge availability. Cover, battery and radio diagnostics
also use their appropriate gate/state/battery availability, all combined with
`availability_mode: all`. A live bridge cannot make expired gate voltage healthy.
Unknown boot/command-pending position is unavailable; reported closed/open is
still inferred. The canonical gate assumes CLOSED at startup without endpoint
sensors. Discovery does not change the 150-minute gate/battery expiry thresholds.

## Updating or removing discovery

Future firmware can update retained configuration under the same device topic
and stable component IDs. For component removal, follow HA's device-discovery
removal sequence (publish the retired component with only its platform, then
omit it in the next complete configuration); do not silently change its unique ID.

Keep the original retained gate discovery topic during migration. Clearing it
removes the gate entities and can lose registry settings. The bridge publishes
the new discovery after OTA trial confirmation, so an automatic trial rollback
does not leave these new configs behind.

For a deliberate return to older firmware after a confirmed upgrade, let the
older bridge republish its complete payload on the original topic. Verify the
existing entities have moved back under the bridge. If the gate Activity still
appears, remove only that entity from its device in Home Assistant after the
older complete payload is retained. Then clear the separate retained
`homeassistant/device/<bridge-id>-monitor/config` with an empty retained
payload, once the new firmware is no longer publishing. Keep the original gate
topic and relay discovery intact.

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
