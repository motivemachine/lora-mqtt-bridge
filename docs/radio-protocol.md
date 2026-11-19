# Gate protocol v2 with health extension

Commands remain compatible with the supplied v2 gate reference. Canonical gate firmware is in `dual-swing-gate-control/ChatGPT_Refactors/software`;
the uploaded reference here remains unchanged.

Every frame: `A7 02 DEST SRC SEQ OPCODE PAYLOAD... CRC8`.
CRC-8/ATM covers all preceding bytes (poly 0x07, init/xorout 0, no reflection).
Gate address = 0x13, bridge = 0x25. CRC and fixed addresses provide no authentication.

| Opcode | Meaning | Payload |
|---|---|---|
| 01 | OPEN | none |
| 02 | CLOSE | none |
| 03 | TOGGLE | none |
| 04 | STATUS | none |
| 80 | status | position, motion, fault (3 bytes) |
| 81 | fault | fault, position (2 bytes) |
| 82 | legacy low battery | position (1 byte); no numeric voltage |
| 83 | health extension | battery_mV LE16, flags, uptime_hours LE16 (5 bytes) |
| 84 | environmental telemetry | signed temperature tenths °C LE16, relative humidity tenths % LE16 (4 bytes) |

Position: 0 closed, 1 open, 2 unknown. Motion: 0 idle, 1 opening, 2 closing.
Fault: 0 none, 1 overcurrent, 2 low drive voltage, 3 sensor missing.
Health flags: bit 0 battery valid, bit 1 battery low; others must be zero.
Invalid voltage is encoded as zero with flags zero. Uptime hours wraps at 65536.
Health proves firmware progressed to the idle telemetry path, not that the
mechanism, sensors, or solar charger are fully functional. CRC8 detects common
corruption, but neither it nor the 8-bit sequence protects against replay.

After a status response, an available AHT30 is sent in a separate 0x84 frame.
Temperature is signed two's-complement tenths °C; humidity is tenths %. The
bridge decodes this independently, so lost environmental frames do not refresh
gate status availability.

Radio: 430 MHz, SF7, BW125 kHz, CR4/5, explicit headers, preamble 8,
sync word 0x12, normal IQ, hardware packet CRC off; software CRC8 always on.
Both ends explicitly configure these settings. The Ra-02 is not a 915 MHz radio.
Heltec bridge uses SX1262/RadioLib, polling its onboard DIO1. SX1278 private
sync word 0x12 maps to SX1262 register value 0x1424 (handled by RadioLib).

Gate sends status and health at boot, hourly while idle, and in response to STATUS.
Battery is sampled every ten minutes while idle; health also reports those samples.
A moving gate defers radio transmission until idle, preserving the reference
controller's RF scheduling. A status reply is not a dedicated acceptance ACK;
there is no STOP command. Motor completion remains inferred. The canonical gate
assumes CLOSED on boot; this is not a measured endpoint. Motion protections/local controls are retained.

Bridge never automatically retries motion commands. It rejects another request
for 35 seconds after transmitting a motion command and never declares success
merely because a radio packet was sent. The gate retains its basic last-command
10-second duplicate suppression; this is not a general exactly-once protocol.
