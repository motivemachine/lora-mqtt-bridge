# Heltec bridge firmware updates

Use the Heltec WiFi LoRa 32 V3 with 8 MB flash and the 433 MHz hardware. The
OTA branches support bridge application updates. The gate and relay controllers
keep their own firmware and update procedures.

Build maintained Heltec firmware from `main`. For the field-verified application image, use the [heltec-ota-2026-11-26 release](http://localhost:3000/cale/LoRa-MQTT-Bridge/releases/tag/heltec-ota-2026-11-26). It corresponds to source `ca57379` and contains the application for a bridge already provisioned for signed OTA. Use a build from the matching source tag when the full USB bootstrap binaries are needed.

The separate gate-device and activity build at `c56eb40` was the last firmware before the MQTT publisher changes. Its source is preserved on `feature/gate-device-activity` for recovery. After any update, verify HA entity availability and broker logs after the health trial, since discovery traffic begins after confirmation.

| Region | Offset | Size | Purpose |
| --- | --- | --- | --- |
| `nvs` | `0x9000` | 24 KiB | Existing default ESP settings |
| `phy_init` | `0xf000` | 4 KiB | Existing PHY location |
| `ota_0` | `0x10000` | 3 MiB | USB bootstrap application and OTA slot |
| `otadata` | `0x310000` | 8 KiB | Redundant boot selection records |
| `bridge_cfg` | `0x312000` | 56 KiB | Network credentials and OTA public key |
| `ota_1` | `0x320000` | 3 MiB | Other OTA slot |

## USB bootstrap

The old partition table has one factory application and cannot accept an OTA
update. Use USB to install the rollback capable bootloader, partition table,
application, blank OTA data and device configuration together. Keep the right
433 MHz antenna attached. The first boot selects `ota_0` and initializes its
boot record. The commands below target esptool 4.x, bundled with the project's
PlatformIO target.

1. From this repository, generate the OTA key and the device configuration.
   Store the private key in a directory only you can read. The bridge gets
   the public key, Wi-Fi credentials and broker credentials through USB.
   Provision a separate key per bridge if maintaining more than one.

   ```sh
   python3 -m pip install esp-idf-nvs-partition-gen
   umask 077
   openssl ecparam -name prime256v1 -genkey -noout -out bridge-ota-key.pem
   openssl ec -in bridge-ota-key.pem -pubout -out bridge-ota-public.pem
   python3 tools/bridge_ota.py provision bridge-ota-public.pem bridge-config.bin
   ```

   Enter the broker's LAN hostname or IP. The command prompts for passwords
   without echoing them. Keep `bridge-config.bin` private because it contains
   plaintext network credentials. Run these commands from a private directory
   with the path to `tools/bridge_ota.py` if you want the keys and configuration
   outside the repository.

2. Use a supplied firmware bundle, or run `pio run -e heltec_v3_433` on the
   desired OTA branch and use the four binaries from
   `.pio/build/heltec_v3_433/`. If an existing checkout has a generated
   `sdkconfig.heltec_v3_433` from before OTA, back it up and move it out of the
   project before building so PlatformIO applies the new defaults. The build
   requires `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y`.
3. Run the following from the directory containing the four build binaries and
   your device configuration. Replace the serial port with your bridge's port
   and use full file paths where needed.

   ```sh
   esptool.py --chip esp32s3 --port /dev/cu.YOUR_HELTEC write_flash \
     --flash_mode dio --flash_freq 80m --flash_size 8MB \
     0x0 bootloader.bin 0x8000 partitions.bin 0x10000 firmware.bin \
     0x310000 ota_data_initial.bin 0x312000 bridge-config.bin
   ```

4. Watch the bridge's USB serial log at 115200 baud. Confirm the SX1262 starts,
   the bridge joins Wi-Fi and its broker, and the status command shows
   `running: ota_0` and `state: running`. The bridge IP can be found in the
   router's DHCP list or Wi-Fi/IP log.

Provisioned settings override `include/secrets.h` when present. Existing builds
can still use the ignored header. Remove any real `include/secrets.h` from the
build directory before making firmware you intend to share.

## Upload over Wi-Fi

Use the bridge IP or its known local DNS name from the management LAN. The
uploader signs the bridge's one-use challenge and the SHA-256 of the app image
with your P-256 key. The bridge checks the signature before writing and
checks the digest and ESP image before selecting the other slot. The signing
key stays on your computer. HTTP port 8080 does not encrypt traffic or
authenticate the bridge to the uploader. Restrict this port to your trusted
management LAN and keep credentials out of uploaded binaries.

```sh
python3 tools/bridge_ota.py status BRIDGE_IP
python3 tools/bridge_ota.py upload BRIDGE_IP /path/to/new/firmware.bin /path/to/bridge-ota-key.pem
python3 tools/bridge_ota.py status BRIDGE_IP
```

Use the **application image** `firmware.bin`. An HTTP 202 response means the
image was staged. The bridge stops accepting control requests before rebooting,
waits for radio TX and any gate motion cooldown to finish, then starts the
other slot. The combined build also waits for any pending relay reply or its
timeout. It rejects incoming control requests during the trial.

Allow up to two minutes for confirmation after reboot. The candidate must
keep the radio healthy and MQTT connected for 15 seconds, with its OTA server
running. A gate or relay packet is optional, so a sleeping node or weak RF path
does not by itself invalidate the bridge. Confirm that `running` changed slots
and `state` returned to `running`. Save the status output before and after each
update. The ELF digest helps identify the installed build. Serial logs report
trial, confirmation and rollback.

## Recovery

- If upload is interrupted or rejected, the running slot remains selected.
  Check status and start a fresh upload, which obtains a new challenge.
- If the candidate crashes, restarts before confirmation, or misses the
  health deadline, the rollback enabled bootloader selects the previous
  confirmed slot. A broker outage can cause a trial to roll back. Restore
  broker access before trying again.
- If neither slot boots or your signing key is lost, use USB to repeat the
  bootstrap with a known good bundle. To keep existing network credentials
  and key, omit `0x312000 bridge-config.bin`. Keep the
  `0x310000 ota_data_initial.bin` write to reset the boot selection. To change
  credentials or the signing key, create a fresh config image and write
  it at `0x312000`.
- To return to the factory partition layout, write a matching pre-OTA
  bootloader, partition table and application together via USB. If needed,
  use the Heltec BOOT and RESET buttons to enter the serial downloader.

For a bench check, use the two different bridge builds to confirm slot change
and application identity on an isolated setup. Try a wrong signing key and
confirm the slot stays the same. Stage an update with Wi-Fi available and
the test broker unreachable to check that the previous slot returns after
the trial deadline. Restore the broker and check that the same upload can
then confirm. Leave actuators disconnected while commissioning.
