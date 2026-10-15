# First-pass 433-band firmware pin assignments

XIAO ESP32-C6 + Ai-Thinker Ra-02, 3.3 V logic/power:

| XIAO | GPIO | Ra-02 |
|---|---|---|
| D8 | 19 | SCK pin 12 |
| D9 | 20 | MISO pin 13 |
| D10 | 18 | MOSI pin 14 |
| D5 | 23 | NSS pin 15 |
| D4 | 22 | RESET pin 4 |
| 3V3 | — | VDD pin 3 |
| GND | — | GND pins 1, 2, 9, 16 |

DIO0 is unconnected on the initial PCB; this driver polls radio IRQ registers.
Use the matching antenna. See `hardware/433/review/review.md` for unfinished
PCB connections, symbol/footprint discrepancies and power recommendations.
This map does not validate the PCB or select the 915 MHz radio. No bridge
battery ADC is implemented: the reported gate battery comes from gate INA219s.
