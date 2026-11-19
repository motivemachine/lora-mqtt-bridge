"""Check the actual generated discovery JSON, without a broker or gate."""
import json
import sys
from pathlib import Path

payload = json.loads(Path(sys.argv[1]).read_text())
components = payload['components']
assert len(components) == 17
assert payload['device']['name'] == 'Driveway Gate Bridge'
assert payload['device']['identifiers'] == ['lora-bridge-433-001122aabbcc']
assert len({c['unique_id'] for c in components.values()}) == len(components)
for key, entity in components.items():
    assert entity['unique_id'] == f'lora-bridge-433-001122aabbcc_{key}'
    assert entity['platform'] in {'cover', 'button', 'sensor', 'binary_sensor'}
    assert entity['availability_mode'] == 'all'
    assert entity['availability'][0]['topic'] == 'property/bridge/433/availability'
    assert entity['qos'] == 0
    if 'command_topic' in entity:
        assert entity['command_topic'] == 'property/gate/set'
        assert entity['retain'] is False
assert components['gate']['payload_open'] == 'OPEN'
assert components['gate']['payload_close'] == 'CLOSE'
assert components['gate']['payload_stop'] is None
assert components['gate']['optimistic'] is False
assert components['toggle']['payload_press'] == 'TOGGLE'
assert components['refresh']['payload_press'] == 'STATUS'
assert components['gate']['availability'][1]['topic'] == 'property/gate/state/availability'
assert components['voltage']['availability'][1]['topic'] == 'property/gate/battery/availability'
assert components['low_battery']['availability'][1]['topic'] == 'property/gate/low_battery/availability'
assert components['temperature']['state_topic'] == 'property/gate/environment'
assert components['temperature']['unit_of_measurement'] == '°C'
assert components['temperature']['device_class'] == 'temperature'
assert components['temperature']['state_class'] == 'measurement'
assert components['humidity']['state_topic'] == 'property/gate/environment'
assert components['humidity']['unit_of_measurement'] == '%'
assert components['humidity']['device_class'] == 'humidity'
assert components['humidity']['state_class'] == 'measurement'
assert components['temperature']['availability'][1]['topic'] == 'property/gate/environment/availability'
assert components['humidity']['availability'][1]['topic'] == 'property/gate/environment/availability'
assert components['voltage']['unit_of_measurement'] == 'V'
assert components['voltage']['device_class'] == 'voltage'
assert components['voltage']['state_class'] == 'measurement'
assert components['low_battery']['device_class'] == 'battery'
assert components['link']['state_topic'] == 'property/gate/availability'
assert components['fault']['entity_category'] == 'diagnostic'
assert components['command_result']['state_topic'] == 'property/gate/last_issued_command'
# Discovery config describes actions; it must not add restart/OTA/STOP controls.
assert 'STOP' not in json.dumps(payload)
assert components['command_result']['name'] == 'Last issued command'

for key, command in [('open', 'OPEN'), ('close', 'CLOSE')]:
    button = components[key]
    assert button['platform'] == 'button'
    assert button['payload_press'] == command
    assert button['name'] == 'Gate ' + key
    assert [a['topic'] for a in button['availability']] == [
        'property/bridge/433/availability', 'property/gate/availability']

print('17 discovery entities, stable IDs, commands and availability checks passed.')
