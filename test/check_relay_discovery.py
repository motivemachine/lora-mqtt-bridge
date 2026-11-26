"""Independent checks of the actual relay discovery payload."""
import json
import sys
from pathlib import Path
j = json.loads(Path(sys.argv[1]).read_text())
c = j['components']
assert j['device']['identifiers'] == ['lora-relay-15']
assert j['device']['via_device'] == 'lora-bridge-433-001122aabbcc'
assert len(c) == 10
assert len({v['unique_id'] for v in c.values()}) == 10
assert set(c) == {'relay1','relay2','refresh','link','age','rssi','snr','packets','command_result','temperature'}
for i in (1, 2):
    v = c[f'relay{i}']
    assert v['platform'] == 'switch' and v['optimistic'] is False and v['retain'] is False
    assert v['command_topic'] == f'property/relay/15/relay{i}/set'
    assert v['state_topic'] == f'property/relay/15/relay{i}/state'
    assert v['payload_on'] == 'ON' and v['payload_off'] == 'OFF'
    assert v['availability'][1]['topic'] == 'property/relay/15/availability'
assert c['refresh']['payload_press'] == 'STATUS'
assert len(c['refresh']['availability']) == 1
assert c['temperature']['enabled_by_default'] is False
assert c['temperature']['device_class'] == 'temperature'
assert c['temperature']['state_class'] == 'measurement'
assert c['temperature']['availability'][1]['topic'] == 'property/relay/15/temperature/availability'
assert c['temperature']['unit_of_measurement'] == '°C'
for key,v in c.items():
    assert v['unique_id'] == f'lora-relay-15_{key}'
    assert v['availability_mode'] == 'all'
    assert v['availability'][0]['topic'] == 'property/bridge/433/availability'
print('PASS: 10 relay entities, stable identity, nonoptimistic state, separate temperature freshness, disabled temperature')
