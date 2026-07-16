# AGENTS.md — Arc Reactor Alarm Clock

## Project Overview
IoT alarm clock styled as Iron Man's Arc Reactor. An ESP32 reads time via NTP, displays it on a 2.4" TFT screen (ILI9341), controls a 24-LED NeoPixel ring with sunrise glow effects before the alarm triggers, and communicates bidirectionally with Home Assistant over MQTT to allow remote alarm configuration.

**Tech stack**: Arduino C++ (ESP32) · YAML (Home Assistant config/blueprint/dashboard) · OpenSCAD (3D-printed housing)
**No package manager or build tooling** — firmware is compiled via Arduino IDE or PlatformIO.

## Directory Structure
```
├── 3DPrint/SCAD/Rear.scad          # OpenSCAD model for rear housing (ESP32 + TFT cavities, USB cutout, NeoPixel recess)
├── 3DPrint/SCAD/Front.scad         # OpenSCAD model for front housing (face plate, LED ring channel, display window)
├── Firmware/Program.ino            # ESP32 firmware — WiFi, MQTT, NTP time sync, TFT display, NeoPixel effects, alarm logic
├── Firmware/User_Setup.h           # TFT_eSPI pin mapping and driver config for ILI9341 on ESP32 DevKit V1
└── HomeAssistant/
    ├── arc_reactor_alarm.yaml      # HA automation blueprint — subscribes to input state changes, publishes MQTT commands
    ├── Card.yaml                   # Lovelace dashboard card (vertical stack: entities + gauges)
    └── configuration.yaml          # HA helpers definition (input_number for hour/minute, input_boolean for enable)
```

## Build / Lint / Test Commands
There are no automated build/lint/test scripts. Firmware is compiled via Arduino IDE or PlatformIO targeting ESP32 DevKitC. To verify firmware compiles:
- Open `Firmware/Program.ino` in Arduino IDE with ESP32 board package installed
- Required libraries (must be pre-installed): `WiFi`, `PubSubClient`, `time.h`, `TFT_eSPI`, `Adafruit_NeoPixel`

Home Assistant YAML files can be validated via: `homeassistant check -c HomeAssistant/configuration.yaml`

## Code Conventions
- **Firmware**: C++ with Arduino conventions. Uses `#include <WiFi.h>` etc. French comments and variable names (e.g., `SUNRISE_MINUTES`, `checkAlarm`). Functions are organized top-to-bottom: callbacks → helpers → draw → alarm logic → setup() → loop(). No classes — everything is procedural/global state.
- **Naming**: Snake case for constants (`WIFI_SSID`), camelCase for variables (`alarmHour`), lowercase with underscores for functions (`reconnectMQTT`, `drawClock`). Mixed conventions exist — follow surrounding code style in each file.
- **YAML**: 2-space indentation. French labels in UI-facing strings, English in technical keys.

## Key Abstractions

### MQTT Topics (bidirectional)
| Topic | Direction | Payload | Effect |
|---|---|---|-------|
| `home/alarm_clock/alarm_hour` | HA → ESP32 | Integer 0-23 | Sets alarm hour |
| `home/alarm_clock/alarm_minute` | HA → ESP32 | Integer 0-59 | Sets alarm minute |
| `home/alarm_clock/enable` | HA → ESP32 | `"on"` / `"off"` or `"1"` / `"0"` | Enables/disables alarm |
| `home/alarm_clock/timezone` | HA → ESP32 | POSIX TZ string (e.g. `CET-1CEST,...`) | Updates timezone at runtime |
| `home/alarm_clock/dismiss` | HA → ESP32 | Any payload | Dismisses triggered alarm |

### Alarm Logic (`checkAlarm`)
Three states evaluated each loop tick:
1. **Sunrise phase**: If `nowMin >= (alarmMin - SUNRISE_MINUTES)` and `< alarmMin` — smooth LED color/brightness ramp from blue glow to full white-blue at 80% brightness.
2. **Alarm triggered**: At exact alarm minute — LEDs at full brightness (`sunrise(1.0)`).
3. **Idle**: Default state — subtle pulsing blue glow via `idleGlow()`.

### NeoPixel Effects
- `sunrise(p)`: Takes progress 0→1, interpolates color from dark blue (r=255,g=160,b=40) to bright cyan-blue (r=120,g=200,b=255), brightness scales with p.
- `idleGlow()`: Sine-wave pulsing at ~0.4Hz, low brightness (10-30 range).

### Home Assistant Blueprint (`arc_reactor_alarm.yaml`)
Triggers on state changes of 3 input helpers → maps each to an MQTT publish action via `choose`/`conditions`.

## GitHub Tracking

**Repository**: `GCH78/Arc-Reactor-Alarm-Clock`
**Project Board**: https://github.com/users/GCH78/projects/1 — Kanban with columns: **Todo**, **In Progress**, **Done**.

All known issues and planned enhancements are tracked as GitHub issues. Check the project board before starting work to avoid duplication or conflicts.

### Issue Labels
| Label | Meaning |
|---|---|
| `firmware` | ESP32 firmware changes (`Program.ino`) |
| `home-assistant` | HA config, blueprint, dashboard YAML |
| `3d-print` | OpenSCAD models in `3DPrint/SCAD/` |
| `bug` | Confirmed defect |
| `enhancement` | New feature or improvement |
| `documentation` | Missing docs, README updates |

### Current Issues (see board for latest status)
1. Timezone hardcoded to France — make configurable via MQTT ✅
2. `delay(500)` in main loop blocks MQTT callbacks — switch to non-blocking timing ✅
3. Document component compatibility matrix ✅
4. Add MQTT discovery for auto-configuration in Home Assistant ✅
5. MQTT reconnection loop blocks indefinitely with no backoff ✅
6. Publish Home Assistant blueprint to community store ✅
7. Front housing SCAD model (only rear exists) ✅
8. No alarm dismissal mechanism — add button or MQTT topic to silence ✅
9. TFT_eSPI `User_Setup.h` missing from repo — document or include ✅
10. Hardcoded WiFi credentials — add captive portal or OTA config ✅

## Common Pitfalls
- **WiFi credentials are hardcoded** in `Program.ino`. Changing them requires recompiling firmware — no OTA or runtime config UI exists.
- **MQTT has no reconnection backoff**. The `reconnectMQTT()` function blocks in a tight `while (!mqtt.connected())` loop with no delay, which can spin indefinitely if the broker is unreachable at boot.
- **TFT_eSPI library requires board-specific `User_Setup.h`** configuration for pin mapping and display model — this file is not in the repo and must be set up manually per hardware revision.
- **Blocking delays**: `delay(500)` in loop() controls refresh rate but blocks MQTT callbacks during that window. Heavy screen redraws or long delays will cause missed MQTT messages.
- **No alarm dismissal mechanism**. Once triggered at exact minute, the alarm stays active until the next tick exits the `nowMin == alarmMin` condition (next 500ms loop iteration). There is no button or MQTT topic to silence it.
- **Timezone hard-coded to France** (`CET-1CEST,M3.5.0/2,M10.5.0/3`). Must change `TZ_FR` for other regions.
- **NeoPixel ring depth and ESP32 cavity dimensions** in `Rear.scad` are tuned for specific hardware (ESP32 DevKitC, 24-LED ring). Changing components requires updating the SCAD parameters.
