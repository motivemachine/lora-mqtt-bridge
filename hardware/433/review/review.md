# Initial electrical/netlist review — 2026-10-13

Reviewed the supplied files without modifying their electrical design or layout.
KiCad 10.0.3 exported the netlist and ran ERC/DRC. Netlist pad assignments
were also compared with the PCB. This is a connection/rule review, not a
fabrication sign-off or a complete mechanical/antenna layout verification.

## Resolve before fabrication

1. **XIAO symbol/footprint mismatch.** The schematic contains U2 pads
   24–31, but the PCB footprint omits these eight pad numbers. These include
   31 (3V3), 27 (GND), 26 (CHIP_EN), and five debug/boot GPIO pads.
   All other schematic pad net assignments matched the PCB. Confirm against
   the exact module land pattern and align the symbol/footprint; do not assume
   the omitted pads can simply be discarded. The BAT pad 32 and GND pad 33
   are present. Check physical pad positions against the manufacturer drawing.
2. **Battery divider ratio.** R3 and R4 (200k each) are parallel between BAT
   and A0; R5 (200k) connects A0 to ground. Effective upper resistance is
   100k, giving A0 = BAT × 2/3 (2.8 V at 4.2 V BAT), not BAT / 2.
   If a half-voltage divider was intended, fit only one upper 200k resistor
   or revise the circuit. Otherwise use ×1.5 conversion and verify ADC range,
   attenuation, calibration and tolerance. Consider a small capacitor at A0
   for a stable reading with this high-impedance source.
3. **Radio DIO0 is unconnected.** SPI polling can work without it, but
   connecting DIO0 to a spare suitable GPIO would support interrupt-driven
   RX/TX completion and common radio-driver expectations. Choose the driver
   strategy before finalizing the PCB. DIO1–DIO5 can remain unused if the
   selected operating mode does not require them.
4. **Power decoupling.** C1 = 100 nF and C2 = 10 nF. Neither is a bulk
   reservoir. Consider 10–47 uF near Ra-02 VDD alongside the local 100 nF;
   verify the XIAO regulator can supply combined Wi-Fi and LoRa peaks using
   the actual module revision, and measure the rail during simultaneous activity.
5. **Finish board connections and outline.** DRC reports 50 rule violations
   plus 16 unconnected items: missing Edge.Cuts outline, one dangling MISO via,
   unfinished power/ground/chip-select/LED/header connections, and silk issues.
   These are expected WIP items, but must be resolved before fabrication.

## Connections that look consistent

| Signal | XIAO | Ra-02 |
|---|---|---|
| SCK | D8 / GPIO19 | pin 12 |
| MISO | D9 / GPIO20 | pin 13 |
| MOSI | D10 / GPIO18 | pin 14 |
| NSS | D5 / GPIO23 | pin 15 |
| RESET | D4 / GPIO22 | pin 4 |

Ra-02 VDD connects to 3.3 V and all four radio GND pins connect to schematic
GND. Battery J1 connects to XIAO BAT and GND; confirm a suitable single-cell
rechargeable lithium battery, polarity, protection and charger compatibility.
Both indicator LEDs have 470-ohm series resistors. Their GPIO16/17 use is
reasonable if hardware UART on D6/D7 is not also required.

## Cleanup and useful improvements

- ERC reports 15 errors: 13 unconnected pins and two power-not-driven checks.
  Add no-connect markers only to deliberately unused pins. The XIAO symbol
  models all pins as passive, so supply-drive errors are partly an ERC modeling
  issue, not evidence of physically disconnected power. Use appropriate power
  pin types or justified PWR_FLAGs after confirming the supply path.
- Label J2's three GPIO pins and add accessible GND/3V3 for external connections.
- Add battery polarity and connector function markings; consider a keyed connector.
- Consider a pull-up on NSS so the radio remains deselected during MCU reset.
- Provide test points for power, GND and radio control; preserve USB/BOOT/RESET access.
- Keep a continuous ground return and short decoupling loops; check XIAO antenna
  keepout and U.FL/cable clearance against manufacturer guidance.
- Package custom libraries locally. Their library identifiers currently refer
  to RF_Module even for the custom XIAO footprint; avoid modifying global stock
  libraries and use project-specific library names/tables.

## Sources

- [Seeed XIAO ESP32-C6 pinout, power and battery divider guidance](https://wiki.seeedstudio.com/xiao_esp32c6_getting_started/)
- [Ai-Thinker Ra-02 specification](https://docs.ai-thinker.com/_media/lora/docs/c048ps01a1_ra-02_product_specification_v1.1.pdf)
- `erc.rpt` and `drc.rpt` alongside this review contain the exact check findings.
