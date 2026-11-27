# AC relay integration

The [field-verified Heltec release](http://localhost:3000/cale/LoRa-MQTT-Bridge/releases/tag/heltec-ota-2026-11-26) serves the first v1.1 Nano/SX1278 AC relay board at **0x15** alongside the driveway gate. Home Assistant groups them as separate devices. The AHT30 feature and original XIAO implementation remain on their own branches.

## Entities under LoRa AC Relay 15

| Entity | Type | Behavior |
| --- | --- | --- |
| Relay 1 | Switch | ON/OFF of A3 output; local A4 toggles it |
| Relay 2 | Switch | ON/OFF of A2 output; local A5 toggles it |
| Refresh status | Button | Sends STATUS without changing outputs; usable even if node is unavailable |
| Link | Diagnostic connectivity binary sensor | Online after a valid state packet; offline after 45 minutes or bridge-radio failure |
| Last seen age | Diagnostic sensor | Seconds since last state report; unavailable before first state report and while node offline |
| RSSI | Diagnostic sensor | Strength of this node's most recently decoded report, dBm |
| SNR | Diagnostic sensor | Signal/noise of this node's most recently decoded report, dB |
| Received packets | Diagnostic sensor | Decoded reports from this node since bridge restart |
| Command result | Diagnostic sensor | Latest command outcome below; has no output-control function |
| Temperature | Sensor, DISABLED by default | Future TMP36/A1 readings, °C; unavailable until a real temperature packet arrives |

The relay device has address-derived stable unique IDs and a `via_device` link
to the existing bridge. Its discovery uses a device identity separate from the driveway gate.
Changing bridge hardware does not intentionally create another copy of the relay.
Only one node at 0x15 may be commissioned on this network. Home Assistant names
can be customized after discovery without changing firmware addresses.

Switches are non-optimistic: MQTT transmission is never treated as output state.
A valid STATE reply or EVENT updates both switches, including changes from local
buttons or an enrolled handheld. These are **commanded output states**, not
contact/current measurements. Every entity requires bridge availability; switches
and RF diagnostics also require this node's own freshness. Temperature uses a
separate availability topic. Its absence does not take the relays offline.

## Assigning locations in Home Assistant

The bridge can remain in the Office area. After discovery, edit the separate
**LoRa AC Relay 15** device under Settings → Devices & services → Devices and
assign the board's actual area. For outputs serving different areas, edit each
switch entity, disable **Use device area**, and assign its own area. A bridge
routing relationship does not require grouping remote entities into its device.
The Driveway Gate is a separate device assigned to Outside. The bridge is assigned to Office.

## MQTT commands and topics

All commands use exact uppercase text, QoS 0, retain OFF. Retained deliveries,
fragmented messages, invalid payloads and unsupported topics are not executed.

| Command topic | Payload | Radio action |
| --- | --- | --- |
| `property/relay/15/relay1/set` | `ON` / `OFF` | SET mask 1, values 1 / 0 |
| `property/relay/15/relay2/set` | `ON` / `OFF` | SET mask 2, values 2 / 0 |
| `property/relay/15/set` | `STATUS` | STATUS request, no output change |

Outputs publish `ON`/`OFF` on `property/relay/15/relay1/state` and
`property/relay/15/relay2/state`. Node availability is
`property/relay/15/availability`. JSON diagnostics are on
`property/relay/15/telemetry`, command outcome on
`property/relay/15/command_result`, and future numeric temperature on
`property/relay/15/temperature` with its own `/availability` subtopic.
The shared bridge last will remains `property/bridge/433/availability`.
State, temperature and results are not retained; availability/discovery are retained.

| Command result | Meaning |
| --- | --- |
| `idle` | No pending command since bridge start/reconnect |
| `transmitted_unconfirmed` | Command handed to the radio; no matching state reply yet |
| `confirmed` | Matching STATE sequence received; selected output bits match request (STATUS confirms a reply only) |
| `state_mismatch` | Matching reply received, but selected bits differ, e.g. after a local intervention |
| `timeout` | No matching reply within two seconds; DO NOT infer the outputs stayed unchanged |
| `tx_failed` | Radio reported transmission failure |
| `rejected_command` | Unsupported command text |
| `rejected_retained` | Retained command delivery rejected |
| `rejected_fragmented` | MQTT payload was fragmented |
| `rejected_busy` | Four-entry relay command queue was full |
| `rejected_expired` | Pending request exceeded two seconds or belonged to a prior MQTT connection |
| `rejected_radio_offline` | Radio transport is unavailable |
| `rejected_radio_busy` | Radio could not start this transmission |

Only the latest in-flight relay command is correlated for confirmation. A new
command may supersede a pending command immediately; no artificial holdoff blocks
an OFF command. A delayed reply still updates reported output state, but cannot
confirm a newer sequence. A spontaneous EVENT never confirms an in-flight command.
No automatic retries occur. Rejected MQTT deliveries produce immediate diagnostic
notices; later periodic reports may restore the current tracked command outcome.

The relay has a separate queue and sequence stream from the gate. Queued commands
expire and are cleared across disconnects; they are never replayed after reconnect.
The gate's 35-second motion cooldown applies only to the gate. A physically busy radio and a **150 ms receive window after relay TX completion**
can briefly defer transmission. That window lets the relay reply and then report
its EVENT without the bridge interrupting them with another command; it is not
a one-second output lockout. Reconnect requests gate status
and relay status separately, never SET. Publishing HA birth refreshes discovery
and cached status only, preserving the existing gate behavior.

## Radio and address agreement

Shared envelope: `A7 02 DEST SRC SEQ OPCODE PAYLOAD... CRC8`. The exact command,
STATE, EVENT and future temperature lengths are 9/7, 8, 8 and 9 bytes, respectively.
Relay SET `0x10`, STATUS `0x04`, STATE `0x90`, EVENT `0x91`, temperature `0x93`.
Both projects carry the same tested `relay_protocol.h`. Existing gate decoding
continues to accept only gate source 0x13; relay decoding accepts only node 0x15.
Gate freshness, counters and RSSI/SNR are not overwritten by relay traffic.

Radio matches deployed gate settings: 430 MHz, BW125, SF7, CR4/5, preamble 8,
sync 0x12, normal IQ, hardware payload CRC OFF plus mandatory envelope CRC-8.
Relay sender whitelist: bridge 0x25 and future handhelds 0x30–0x33. Each sender
uses its own sequence. Output changes always generate a separate EVENT to the
bridge, even when the command reply is addressed to a handheld. Whitelists/CRC
are not authentication; no gate sender validation was changed.

The first relay's address is HARDCODED in `firmware/include/relay_config.h` in
`lora-relay-ac`. DIP switches are unused. **Manually change the address and extend
bridge registration/discovery/topics before deploying any additional board.**

## Step-by-step quiz — recorded choices

1. Other controllers? Reserve/accept four future handhelds at **0x30–0x33**;
   list these in gate, bridge, handheld and relay READMEs. Hardware comes later.
2. D4 debug button? **Send a status EVENT**, change no outputs.
3. Idle check-in cadence? **15 minutes**; node expires after **45 minutes**.
4. Future temperature sensor? **TMP36 on A1**, unpopulated for now. Discovery
   entity is disabled and temperature remains unavailable. Analog sampling and
   calibration will be implemented when populated; enabling HA alone is insufficient.
5. Bridge/RF loss while ON? **Keep existing outputs**, local switches remain usable.
   After an actual power/reset cycle, both outputs initialize OFF.
6. Automatic retries? **None**. Add retries / a dedicated ACK/NACK protocol to
   README TODOs. Current state replies provide sequence-correlated confirmation;
   they are not a dedicated ACK/NACK rejection/error protocol.

No further operational choice is required for this first-board implementation.
Output names/load-specific behavior can be decided when commissioning actual loads.

## Build and bench sequence

1. Build `lora-relay-ac` for `nanoatmega328`; check fixed node address 0x15.
2. Build this branch for `heltec_v3_433`. Supply ignored local credentials before
   flashing; do not use the temporary dummy credentials used by build verification.
3. With AC loads disconnected, flash the relay and verify both outputs start OFF.
4. Test A4 -> relay 1, A5 -> relay 2, D4 -> status. Hold switches: one action per
   press. Check intended digital/earth separation against the as-built hardware;
   this work makes no electrical wiring changes.
5. Flash the bridge only when ready. Confirm existing gate discovery/operation
   still works, plus one new relay device with ten entities (temperature disabled).
6. Test both relay directions independently, status refresh, local changes, rapid
   ON/OFF, duplicate and delayed frames, board/bridge restart and reconnect.
7. Test each future handheld using source-address simulations before real hardware.
8. Verify periodic reports and 45-minute expiry without changing held outputs.
9. Populate TMP36 later, implement/calibrate sampling, then enable HA temperature.

## Validation and remaining work

Both Nano and full network-enabled Heltec firmware build successfully. Native
sanitizer tests cover protocol corruption/lengths, sender enrollment, duplicate
handling, physical button mapping, reply/event separation, command correlation,
timeouts, independent availability and discovery allocation failures. Existing
gate protocol/discovery and Heltec radio tests pass. On 2026-11-26, the installed system passed live relay status and rapid ON/OFF checks, and the owner confirmed normal driveway gate operation.

- [x] Verify status and rapid ON/OFF on the first v1.1 board through the deployed bridge and Home Assistant.
- [ ] Verify timed link expiry and local button behavior in a controlled outage test.
- [ ] Implement/calibrate TMP36 analog sampling when populated; no floating-input data.
- [ ] Evaluate bounded retries and/or a dedicated ACK/NACK protocol, preserving
      explicit SET semantics and preventing stale commands from reapplying outputs.
- [ ] Improve restart/session and replay handling; present sequence windows are volatile.
- [ ] Add multiple relay-node registration and discovery when commissioning more boards.
- [ ] Automatic radio recovery, watchdog and richer health remain separate future work.
