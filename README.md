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

This scaffold uses ESP-IDF C++ with the official PlatformIO Espressif platform.
It is not Arduino framework code. The shared source currently logs its selected
configuration only. Wi-Fi, MQTT discovery, LoRa drivers, packet parsing,
authentication and command handling are not implemented; no radio transmission occurs.

`gateway_433` deliberately selects **430000000 Hz** to match the supplied gate
controller v2 firmware. The environment name describes the module band, not the
exact operating frequency. `gateway_915` is reserved for a future custom LoRa
gateway and does not implement Meshtastic.

See `docs/` for hardware, MQTT and gate compatibility notes. Keep credentials
in ignored `include/secrets.h`, copied from `include/secrets.example.h`.

## Git and Gitea

The delivered local project is already initialized on branch `main` with a
first commit. Create an empty Gitea repository named `lora-mqtt-bridge` without
adding a README, license or gitignore. Then, from this folder:

```sh
git remote add origin http://localhost:3000/YOUR_USERNAME/lora-mqtt-bridge.git
git push -u origin main
```

Authenticate using your configured Git credential manager or a Gitea token
when prompted. Do not embed a token in the URL or commit credentials.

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
- [ ] Verify both PlatformIO builds and USB flashing on the XIAO ESP32-C6.
- [ ] Implement nonblocking radio transport for the selected modules.
- [ ] Implement and validate gate v2 packet decoding and command encoding.
- [ ] Implement Wi-Fi and MQTT connectivity, unique gateway identities and availability.
- [ ] Map readable MQTT commands to device-specific LoRa packets on the ESP32.
- [ ] Add Home Assistant discovery and state reporting that distinguishes inferred gate position.
- [ ] Reject malformed/unsupported commands and prevent retained or queued motion commands from replaying after reconnect.
- [ ] Validate end-to-end gate operation while preserving the controller's local protections.
- [ ] Add the 915 MHz device protocol handler once its intended devices are confirmed.

### Much later

- [ ] Add OTA firmware update configuration and support, including authenticated updates and recovery from failed updates. Deferred until much later, after basic bridge operation is working.
- [ ] Evaluate optional rolling-code security: authenticated LoRa commands with persistent counters to reject replayed packets. Requires coordinated bridge and gate firmware changes; defer until basic bridge operation is working.

## Hardware designs

The [433-band KiCad project](hardware/433/README.md) includes the initial schematic
and work-in-progress PCB. See its [electrical review](hardware/433/review/review.md)
for issues to resolve before fabrication. The 915 MHz design is pending.
