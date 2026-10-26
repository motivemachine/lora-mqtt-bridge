# Large gate toggle with current state

1. Open the dashboard, select **Edit dashboard**, then **Add card → Button**.
2. Choose **Gate inferred** as the displayed entity. Leave the icon unset so the
   gate cover supplies its state-dependent icon. Enable **Show state** and name
   the card **Gate**. The state remains inferred from the gate controller.
3. Set **Tap action → Perform action** to `button.press`, targeting **Gate toggle**.
   The displayed entity and action target are deliberately different.
4. Optionally set **Hold action → More info** for the gate cover.
5. Save, and enlarge the card using the dashboard layout controls as available.

For the code editor, replace both example entity IDs below with your actual IDs
(from each entity's settings). This uses only the built-in Button card.

```yaml
type: button
entity: cover.replace_with_gate_inferred
name: Gate
show_name: true
show_state: true
show_icon: true
icon_height: 80px
tap_action:
  action: perform-action
  perform_action: button.press
  target:
    entity_id: button.replace_with_gate_toggle
hold_action:
  action: more-info
```

The card shows open/closed (or opening/closing/unavailable) from **Gate inferred**;
a tap presses the MQTT **Gate toggle** button. Testing a tap will move the gate.

Reference: [Home Assistant Button card](https://www.home-assistant.io/dashboards/button/).

## Separate open and close cards

Add a built-in Button card with **Gate open** as its entity and tap action
**Perform action → button.press**, targeting **Gate open**. Repeat with
**Gate close**. These are separate discovered button entities after flashing
the updated bridge firmware; they do not need the inferred cover as a target.
