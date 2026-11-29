# Heltec LoRa–MQTT gate bridge

## Deployed Heltec release

The deployed bridge uses the **433 MHz hardware version of the Heltec WiFi LoRa
32 V3** (ESP32-S3 + SX1262). The `heltec_v3_433` build transmits at **430 MHz**
to match the deployed gate and relay radios. The hardware band and the configured
channel are separate settings.

For a **915 MHz** or other regional band, use a Heltec board and antenna rated
for that band. Create a matching PlatformIO environment and set
`LORA_FREQUENCY_HZ` in [`platformio.ini`](platformio.ini). The gate, relay, and
any other LoRa peers must use the same frequency and compatible radio settings.
The 433 MHz configuration is the one verified in the field.

The field-verified bridge is `heltec-ota-2026-11-26`, built from `ca57379`. The release contains the exact application image installed over signed OTA. The bridge passed its health trial on 2026-11-26. Home Assistant reported all 26 enabled MQTT entities available after the gate's health telemetry arrived. Rapid relay ON/OFF and gate open/close worked on the installed system.

Use `main` for maintained Heltec firmware. The release tag identifies the running code, while `main` also carries deployment documentation. The separate Driveway Gate device, the gate and bridge activity feeds, and Relay 15 are part of the deployed release. See [MQTT diagnosis and field verification](docs/mqtt-state-backlog.md) and the [OTA and recovery guide](docs/bridge-ota.md).

The original XIAO ESP32-C6/Ra-02 implementation and custom PCB work are preserved on `XIAO-Bridge` for reference. The custom PCB is on hold. The AHT30 environmental telemetry additions remain on `feature/aht30-environment`.

The firmware targets the **Heltec WiFi LoRa 32 V3, ESP32-S3 + SX1262**, in its
433 MHz hardware version. It is a standalone USB-powered MQTT/LoRa bridge.
No external peripherals or battery are required. The onboard OLED shows a
five-entry human-readable LoRa log; the user LED stays off.
V1/V2 boards and V4 boards are not covered by this pinout/build.

The bridge maps MQTT OPEN/CLOSE/TOGGLE/STATUS commands to the gate's binary
LoRa protocol, and publishes inferred state, faults, voltage, low battery and
link freshness back to Home Assistant. MQTT topics and the gate packet format
remain compatible with the XIAO implementation on `XIAO-Bridge`. The Heltec implementation replaces
the XIAO/Ra-02 build with one Heltec build; there is no 915 MHz build yet.

## AC relay support

The deployed Heltec serves the driveway gate and the first **v1.1 AC relay board at fixed address 0x15**. See the [entity and command walkthrough, recorded quiz choices, and bench checklist](docs/relay-ac.md).

Home Assistant discovers a separate **LoRa AC Relay 15** device with ten entities:
Relay 1, Relay 2, Refresh status, Link, Last seen age, RSSI, SNR, Received packets,
Command result, and **Temperature (disabled by default; TMP36 not populated)**.
States follow controller reports, including momentary switches A4→relay 1 and
A5→relay 2 or enrolled remotes. Check-ins are every 15 minutes, expiring after
45 minutes. No relay command uses the gate's motion cooldown.

The relay's node address is hardcoded in its `relay_config.h`. **Manually change
it for each new board and extend bridge registration before commissioning it.**
DIP switches are unused. D4 requests status; bridge loss holds existing outputs.
Radio settings keep 430 MHz and hardware payload CRC OFF, matching the gate.

- [x] Add first-node binary protocol, MQTT command routing, confirmed output state,
      independent freshness, and HA device discovery.
- [x] Build Nano and full network-enabled Heltec targets and run native tests.
- [x] Verify Relay 15 status and rapid ON/OFF in Home Assistant and confirm gate open/close on the same bridge (2026-11-26).
- [ ] Evaluate bounded retries and/or a dedicated ACK/NACK protocol. **No automatic
      retries are enabled now**; existing state replies provide confirmation only.
- [ ] Populate and implement/calibrate the relay TMP36/A1 firmware later, then
      enable the disabled temperature entity.
- [ ] Add additional relay-node registrations as boards are deployed.

## Setup and USB build/upload

For OTA firmware, follow the [USB bootstrap and update guide](docs/bridge-ota.md).
It covers provisioning, signed application updates, and recovery.

1. Use the actual **433 MHz version** with a suitable LoRa antenna attached.
   Firmware remains at **430 MHz** to match the gate. Confirm your supplied RF
   variant supports that frequency; changing firmware does not change its RF hardware.
2. Copy `include/secrets.example.h` to ignored `include/secrets.h`; enter Wi-Fi
   and broker credentials. Broker address is its LAN address, not localhost.
3. Connect USB-C, select `heltec_v3_433` in PlatformIO, then build/upload.
4. Configure Home Assistant's MQTT integration to use the same broker, with
   discovery enabled. The bridge creates its device/entities automatically; see
   [discovery setup](docs/home-assistant/discovery.md). No entity YAML is required.

```sh
pio run -e heltec_v3_433
pio run -e heltec_v3_433 -t upload --upload-port /dev/cu.YOUR_HELTEC
pio device monitor --port /dev/cu.YOUR_HELTEC --baud 115200
```

Diagnostics use UART0 through the onboard CP2102 USB-to-UART converter. No
serial monitor or computer connection is required after flashing: a USB supply
is sufficient. The OLED uses its built-in I2C wiring; no local battery ADC or external I/O is initialized.
Place the unit where Wi-Fi and the LoRa antenna have a usable RF path.

The driver uses pinned RadioLib 7.4.0 with a project ESP-IDF SPI/GPIO adapter,
DIO3-controlled 1.8 V TCXO and DIO2 RF-switch control. It polls DIO1 in the
main task; receive/transmit processing does not run in an interrupt. A stuck
transmit fails closed without retrying the command. See the
[pinout and source references](docs/wiring.md).

- [Available commands, fields and connected devices](docs/command-reference.md)
- [Automatic Home Assistant discovery setup](docs/home-assistant/discovery.md)
- [MQTT topics and Home Assistant setup](docs/mqtt-topics.md)
- [Gate protocol and health packets](docs/radio-protocol.md)
- [Heltec validation and bench checklist](docs/heltec-validation.md)
- [Canonical gate controller firmware](http://localhost:3000/cale/dual-swing-gate-control/src/branch/ChatGPT_Refactors/software)

The canonical gate firmware is in `dual-swing-gate-control/ChatGPT_Refactors`,
using the Pro Mini 3.3 V / 8 MHz. `gate/` and `reference/` here are historical
snapshots, not the gate deployment source. Do not use their old Pro Micro build
profile. Gate position is inferred; the canonical gate assumes CLOSED at boot.
Numeric battery readings require the gate health extension. No hardware was
flashed or actuated while preparing this port. Rolling-code security remains deferred.

## Heltec port checklist

- [x] Select Heltec V3 ESP32-S3 board, UART diagnostics and 8 MB flash profile.
- [x] Replace SX1278 register driver with SX1262/RadioLib transport.
- [x] Configure built-in SPI pins, BUSY/DIO1, TCXO and RF switch.
- [x] Add five-line OLED RX/TX log with three-minute idle timeout and traffic wake; keep user LED off.
- [x] Keep MQTT command validation, expiring queue, no retries and telemetry topics.
- [x] Add driver simulations for packet/error/timeout behavior.
- [x] Verify integration with the installed 433-band Heltec and gate radio (2026-11-26).
- [ ] Test USB-only boot, network reconnect, RF loss and extended uptime.

## Project TODO

Keep this checklist updated as project decisions are confirmed and work is
completed. Checked items record completed decisions or deliverables.

### Original custom-board hardware (retained for reference)

- [x] Select Seeed Studio XIAO ESP32-C6 as the controller for both versions.
- [x] Select Ai-Thinker Ra-02 as the 433-band radio module.
- [ ] Select the 915 MHz radio module and confirm the devices/protocol it will support.
- [ ] Confirm radio wiring, GPIO assignments, power requirements and antenna connections.
- [x] Add initial KiCad schematic for the 433-band board; review corrections remain.
- [ ] Complete the 433-band KiCad PCB layout (initial work-in-progress layout committed).
- [ ] Produce the KiCad schematic for the 915 MHz board.
- [ ] Produce the KiCad PCB layout for the 915 MHz board.
- [ ] Assemble and bring up both board versions.

The 433-band gate configuration currently uses **430 MHz** to match the supplied
gate firmware; the board's band name does not specify its exact operating frequency.

### Existing bridge and gate work

- [x] Create shared firmware scaffold with separate 433-band and 915 MHz build configurations.
- [x] Compile both ESP32 PlatformIO environments with configured network code paths.
- [ ] Verify USB flashing and RF/MQTT behavior on the XIAO ESP32-C6 hardware.
- [x] Implement first-pass polling Ra-02 transport; hardware validation and 915 transport remain.
- [x] Implement gate v2 packet encoding/decoding with host tests; RF bench validation remains.
- [x] Implement first-pass Wi-Fi/MQTT, unique bridge IDs, last will and gate freshness reporting.
- [x] Map OPEN/CLOSE/TOGGLE/STATUS MQTT commands to gate LoRa packets.
- [x] Add manual Home Assistant package with inferred state, battery history and low-battery/link warnings.
- [x] Add automatic Home Assistant device discovery with stable IDs, startup/reconnect refresh and per-entity availability.
- [x] Verify separate gate, bridge and relay discovery in the installed Home Assistant instance (2026-11-26).
- [x] Add updated gate firmware with hourly health/status and battery telemetry.
- [ ] Confirm battery thresholds/calibration and verify the gate target build and hardware.
- [x] Add command validation, retained-delivery rejection, volatile expiring commands and no motion retries; broker/publisher configuration and bench testing remain.
- [ ] Validate end-to-end gate operation while preserving the controller's local protections.
- [ ] Add the 915 MHz device protocol handler once its intended devices are confirmed.

### Much later

- [x] Add signed bridge application OTA with two slots and failed-update rollback.
- [x] Observe a successful signed OTA slot change and an earlier failed trial returning to its previous slot on the installed Heltec (2026-11-26).
- [ ] Run the controlled OTA failure scenarios from the bench guide.
- [ ] Evaluate optional rolling-code security: authenticated LoRa commands with persistent counters to reject replayed packets. Requires coordinated bridge and gate firmware changes; defer until basic bridge operation is working.

## Historical custom hardware designs

The [433-band KiCad project](hardware/433/README.md) includes the initial schematic
and work-in-progress PCB. See its [electrical review](hardware/433/review/review.md)
for issues to resolve before fabrication. The 915 MHz design is pending.

## OLED packet log

The newest entry appears at the bottom; the previous four move up. Examples:
`RX CLOSED`, `RX BAT 12.67V`, `TX OPEN`, `RX FAULT OVERCURRENT`.
The screen sleeps after **three minutes without LoRa activity** and wakes for
the next logged packet. Recent entries stay in RAM during sleep and clear on
reboot. MQTT traffic alone does not wake the screen. No packets means the screen
stays off after boot.

`TX OPEN` means radio transmission finished, not that the gate accepted the
command or reached its endpoint. `TX OPEN FAILED` marks a transmit failure.
Decoded status, battery and fault packets are logged only after protocol validation;
raw RX packets and initiated TX frames are also logged over USB serial. Position
remains inferred. I2C errors disable the display without disabling the bridge.
The display updates one page per loop pass to limit delays to radio polling.

## Home Assistant refinements

- [x] Replace discovered command-result display with **Last issued command**.
- [x] Document a [large dashboard toggle showing gate state](docs/home-assistant/dashboard-toggle.md).

- [x] Discover dedicated **Gate open** and **Gate close** buttons, independent of inferred-position availability.

## Reserved LoRa node addresses

| Device | Address |
| --- | --- |
| Driveway gate | `0x13` |
| First AC relay board | `0x15` |
| Heltec MQTT bridge | `0x25` |
| Existing motion sensor | `0x28` |
| Future handheld remote 1 | `0x30` |
| Future handheld remote 2 | `0x31` |
| Future handheld remote 3 | `0x32` |
| Future handheld remote 4 | `0x33` |

The four handheld addresses are reserved for future hardware. Each remote must
use its own source address and the destination device's binary protocol. The AC
relay firmware accepts these sources with independent sequence/duplicate tracking
and reports output changes to the bridge. This address reservation does not
change the gate controller's current sender validation or implement handheld
firmware. CRC and source-address filtering are not authentication.
