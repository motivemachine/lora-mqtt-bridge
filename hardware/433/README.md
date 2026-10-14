# 433-band bridge hardware

Work-in-progress KiCad project for XIAO ESP32-C6 and Ai-Thinker Ra-02.
Open `LoRaMQTTWiFi_Bridge.kicad_pro` in KiCad. The four supplied project
files are preserved as provided, including the requested local preferences
`.kicad_prl`. Future local preference changes need not be committed.

This design is not ready for fabrication. See [review](review/review.md).
The 915 MHz hardware will have its own `hardware/915/` folder once supplied.

Custom XIAO symbols/footprints and the Ra-02 footprint are not bundled.
Schematic symbols and PCB footprints are embedded in the design files, but
editing/updating from libraries may require the original libraries. Package
these in project-local libraries before treating this as a portable project.
