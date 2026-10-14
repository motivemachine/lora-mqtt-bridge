# Supplied gate v2 compatibility

Reference: `reference/GateController_v2_main.cpp`, unchanged uploaded source.
The controller uses 430000000 Hz, magic 0xA7, version 0x02, local address 0x13,
remote address 0x25, and a maximum frame size of 12 bytes.

Commands declared by that firmware: OPEN 0x01, CLOSE 0x02, TOGGLE 0x03,
STATUS 0x04. There is no STOP command in its declared command enum.

This is a binary v2 protocol, not an ASCII legacy protocol. The full frame
layout and receive validation must be extracted from the reference before
implementing a gateway encoder. No encoder is included yet. Radio settings
must match the controller. Position is inferred, and its boot assumption is CLOSED.
