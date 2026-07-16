# Home Assistant Integration Guide

## Quick Start — MQTT Discovery (Auto)

Firmware v1.0+ publishes **MQTT discovery** configs on first connection. HA will auto-create:

| Entity | Type | Purpose |
|---|---|-------|
| `number.arc_alarm_hour` | number | Alarm hour (0–23) |
| `number.arc_alarm_minute` | number | Alarm minute (0–59) |
| `switch.arc_alarm_enabled` | switch | Enable/disable alarm |
| `text.arc_timezone` | text | Timezone string (e.g. `CET-1CEST,...`) |
| `binary_sensor.arc_alarm_triggered` | binary_sensor | Is alarm ringing? |
| `button.arc_dismiss` | button | Silence active alarm |

### Requirements

1. Enable MQTT discovery in HA (`configuration.yaml`):

```yaml
mqtt:
  discovery: true
  broker: <your-broker-ip>
```

2. Flash firmware and connect to WiFi. Discovery configs publish automatically on first MQTT connect.

## Manual Blueprint Setup (Legacy)

For manual control without auto-discovery, use the provided blueprint:

1. Copy `HomeAssistant/arc_reactor_alarm.yaml` to HA config `/config/blueprints/automation/`
2. Import blueprint via HA UI → Automations → Create Automation → Blueprint → "Réveil Arc Reactor ESP32"
3. Select input helpers from `configuration.yaml`:

```yaml
input_number:
  alarm_hour:
    name: Heure réveil
    min: 0
    max: 23
    step: 1
  alarm_minute:
    name: Minutes réveil
    min: 0
    max: 59
    step: 1

input_boolean:
  alarm_enabled:
    name: Réveil actif
```

## Dashboard Card

Add `HomeAssistant/Card.yaml` to any Lovelace view for a HUD-style gauge display.
