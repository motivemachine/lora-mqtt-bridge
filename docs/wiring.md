# Heltec WiFi LoRa 32 V3 standalone pinout

Target is the actual V3 ESP32-S3 + SX1262 board (433 MHz hardware variant).
No external wiring is required beyond USB power and the matching LoRa antenna.

| Built-in function | ESP32-S3 GPIO | Firmware use |
|---|---|---|
| SX1262 NSS | 8 | SPI chip select |
| SX1262 SCK | 9 | SPI clock |
| SX1262 MOSI | 10 | SPI controller out |
| SX1262 MISO | 11 | SPI controller in |
| SX1262 reset | 12 | Radio reset |
| SX1262 BUSY | 13 | Radio command-ready handshake |
| SX1262 DIO1 | 14 | Polled RX/TX completion |
| OLED SDA / SCL | 17 / 18 | Onboard OLED, I2C 400 kHz, address 0x3C |
| OLED reset | 21 | Reset pulse during initialization |
| User LED | 35 | Held off |
| Vext control | 36 | Low = on for OLED; no external devices |
| UART0 TX / RX | 43 / 44 | Onboard CP2102 USB diagnostics/programming |

SX1262 DIO2 controls the onboard RF switch. DIO3 supplies the onboard TCXO
at 1.8 V. These are radio functions, not additional ESP32 GPIO allocations.
The radio's 3.3 V rail is separate from switched Vext. OLED inactivity uses
the SSD1306 display-off command, keeping its RAM and log history intact. The board is continuously awake for MQTT and LoRa reception.
The onboard battery connector/charger and ADC are not used by this application.

## References checked for this port

- [Heltec V3 product specifications](https://heltec.org/project/wifi-lora-32-v3/)
- [Heltec V3.1 schematic](https://resource.heltec.cn/download/WiFi_LoRa_32_V3/HTIT-WB32LA%28F%29_V3.1_Schematic_Diagram.pdf)
- [Espressif official Heltec V3 variant pin definitions](https://github.com/espressif/arduino-esp32/blob/master/variants/heltec_wifi_lora_32_V3/pins_arduino.h)
- [RadioLib 7.4.0 SX1262 API](https://github.com/jgromes/RadioLib/blob/7.4.0/src/modules/SX126x/SX1262.h)

The official variant calls GPIO14 `DIO0` for historical API naming; on the
SX1262 it is DIO1. This firmware uses the physical SX1262 name. Confirm the
silkscreen/model of the delivered unit: do not assume V1/V2/V4 or third-party
lookalikes use this exact power, oscillator, pin or RF configuration.
