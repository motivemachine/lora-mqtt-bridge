"""Render firmware discovery templates using Jinja (not a full HA install)."""
import json
import sys
from pathlib import Path
from jinja2 import Environment, StrictUndefined

entities = json.loads(Path(sys.argv[1]).read_text())['components']
env = Environment(undefined=StrictUndefined)

def render(key, packet):
    return env.from_string(entities[key]['value_template']).render(value_json=packet)

assert render('temperature', {'temperature_c': -4.2}) == '-4.2'
assert render('humidity', {'humidity': 62.1}) == '62.1'
assert render('voltage', {'battery_voltage': 12.67}) == '12.67'
assert render('voltage', {'battery_voltage': None}) == 'None'
assert render('low_battery', {'low_battery': True}) == 'ON'
assert render('low_battery', {'low_battery': False}) == 'OFF'
for code, text in [(0, 'none'), (1, 'overcurrent'), (2, 'low_drive_voltage'),
                   (3, 'sensor_missing'), (None, 'unknown'), (99, 'unknown')]:
    assert render('fault', {'fault': code}) == text
age = entities['age']['availability'][1]['value_template']
assert env.from_string(age).render(value_json={'last_seen_age_s': None}) == 'offline'
assert env.from_string(age).render(value_json={'last_seen_age_s': 0}) == 'online'
assert render('age', {'last_seen_age_s': 9001}) == '9001'
assert render('uptime', {'gate_uptime_hours': None}) == 'None'
assert render('uptime', {'gate_uptime_hours': 36}) == '36'
assert render('rssi', {'rssi': -90}) == '-90'
assert render('snr', {'snr': 7.5}) == '7.5'
assert render('packets', {'received_packets': 0}) == '0'
print('Discovery templates passed for valid, missing, low-battery and fault states.')
