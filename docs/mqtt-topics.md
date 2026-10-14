# Proposed MQTT interface (not implemented)

Each gateway needs a unique MQTT client ID and availability topic:
`property/bridge/433/availability` or `property/bridge/915/availability`.
Use an offline last will and publish online after successful setup.

Device-oriented topics: `property/gate/set`, `property/gate/state`, and
`property/wellhouse/state`. Never retain motion commands. Do not replay queued
commands after reconnect. Gate position is inferred in the supplied firmware;
a status response does not establish measured position.
