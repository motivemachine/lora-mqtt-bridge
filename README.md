# LoRa–MQTT Bridge

Shared firmware scaffold for a Seeed Studio XIAO ESP32-C6 property gateway.
One source tree, two PlatformIO environments: `gateway_433` and `gateway_915`.

## Open and build

1. Extract this folder and open it in VS Code.
2. Install the recommended PlatformIO IDE extension.
3. Select `gateway_433` in PlatformIO and run Build.
4. Connect the XIAO by USB, run Upload, then Monitor (115200 baud).

CLI equivalents:

```sh
pio run -e gateway_433
pio run -e gateway_915
pio run -e gateway_433 -t upload
pio device monitor -b 115200
```

This first pass uses ESP-IDF C++ on the XIAO ESP32-C6. The `gateway_433`
build implements Wi-Fi/MQTT commands and polling SPI I/O for the Ai-Thinker
Ra-02. `gateway_915` builds a Wi-Fi/MQTT placeholder with RF disabled until
its module and device protocol are selected. A project-local board profile
and pinned PlatformIO/CMake packages support reproducible ESP32 builds.

Copy `include/secrets.example.h` to ignored `include/secrets.h`, then set your
Wi-Fi and broker credentials. Without configured credentials the bridge logs
an instruction and does not connect. USB flashing is manual; OTA remains deferred.

`gateway_433` deliberately uses **430000000 Hz**, matching the supplied gate
controller; 433 is the module-band label, not the exact operating frequency.
SPI pins follow the initial hardware: GPIO19 SCK, GPIO20 MISO, GPIO18 MOSI,
GPIO23 NSS and GPIO22 radio reset. DIO0 is not required by this polling driver.

- [MQTT topics and Home Assistant setup](docs/mqtt-topics.md)
- [Home Assistant package example](docs/home-assistant/gate-package.yaml)
- [Gate protocol and hourly health packets](docs/radio-protocol.md)
- [Updated Pro Micro gate firmware](gate/README.md)
- [Validation and bench checklist](docs/validation.md)

The original uploaded gate source remains unchanged in `reference/`. The
updated gate project in `gate/` adds battery telemetry and hourly check-ins;
build it separately with `pio run -d gate`. Numeric battery readings require
that updated gate firmware. Position is inferred, never sensor-confirmed.
No hardware has been flashed or actuators exercised by this implementation.

## Git and Gitea

The project is tracked on `main` at
[cale/LoRa-MQTT-Bridge](http://localhost:3000/cale/LoRa-MQTT-Bridge).
Use your existing credential helper; never embed tokens in URLs or commit secrets.

## Project TODO

Keep this checklist updated as project decisions are confirmed and work is
completed. Checked items record completed decisions or deliverables.

### Hardware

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

### Firmware and Home Assistant

- [x] Create shared firmware scaffold with separate 433-band and 915 MHz build configurations.
- [x] Compile both ESP32 PlatformIO environments with configured network code paths.
- [ ] Verify USB flashing and RF/MQTT behavior on the XIAO ESP32-C6 hardware.
- [x] Implement first-pass polling Ra-02 transport; hardware validation and 915 transport remain.
- [x] Implement gate v2 packet encoding/decoding with host tests; RF bench validation remains.
- [x] Implement first-pass Wi-Fi/MQTT, unique bridge IDs, last will and gate freshness reporting.
- [x] Map OPEN/CLOSE/TOGGLE/STATUS MQTT commands to gate LoRa packets.
- [x] Add manual Home Assistant package with inferred state, battery history and low-battery/link warnings.
- [ ] Add automatic Home Assistant discovery.
- [x] Add updated gate firmware with hourly health/status and battery telemetry.
- [ ] Confirm battery thresholds/calibration and verify the gate target build and hardware.
- [x] Add command validation, retained-delivery rejection, volatile expiring commands and no motion retries; broker/publisher configuration and bench testing remain.
- [ ] Validate end-to-end gate operation while preserving the controller's local protections.
- [ ] Add the 915 MHz device protocol handler once its intended devices are confirmed.

### Much later

- [ ] Add OTA firmware update configuration and support, including authenticated updates and recovery from failed updates. Deferred until much later, after basic bridge operation is working.
- [ ] Evaluate optional rolling-code security: authenticated LoRa commands with persistent counters to reject replayed packets. Requires coordinated bridge and gate firmware changes; defer until basic bridge operation is working.

## Hardware designs

The [433-band KiCad project](hardware/433/README.md) includes the initial schematic
and work-in-progress PCB. See its [electrical review](hardware/433/review/review.md)
for issues to resolve before fabrication. The 915 MHz design is pending.
