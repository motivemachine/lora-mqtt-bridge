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

## Next work

Confirm the radio module and pin wiring, add a nonblocking radio transport,
implement gate v2 decoding, then Wi-Fi/MQTT with gateway availability and
Home Assistant discovery. Keep the existing controller's local protections intact.
