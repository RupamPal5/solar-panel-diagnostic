# Upgrade wiring check — answers (18 Dec 2026)

> Saved from the chat reply. Source checked: `firmware/solar_diagnostic/config.h` and
> `solar_diagnostic.ino`.

## Short answer

**No code changes needed — go ahead and wire it.** Every pin and behaviour in the
upgrade plan already matches the firmware.

| Upgrade step | Firmware already has |
|---|---|
| ch7 NC → COM → TP4056 IN+ (charge cut) | `PIN_CHARGE_CUT 17` · relay OFF at boot = NC closed = charging · ON only during a sweep = charging cut |
| ch8 COM → pump, NO → pump +, 1N4007 band → pump + | `PIN_PUMP 16` · active LOW · pump paused during a sweep |
| FC-28 AO → D35, VCC → 3V3, DO empty | `PIN_SOIL 35` (ADC1, works with WiFi) · reads every 500 ms |
| `d` → pump after 1.5 s, `w` → off, `o` → auto | `PUMP_ON_DELAY_MS 1500` · dry > 2500, wet < 1500, middle = keep state |
| 1000 µF across 5 V and GND | Hardware only — this is the servo-on-battery fix from before |

## Moisture sensor — yes, it will work correctly

- **VCC on 3V3 is the right choice** — the FC-28 AO output then stays ≤ 3.3 V (if you
  power it from 5 V, AO can reach 5 V and hurt the ESP32 pin).
- **D35 is input-only ADC1** — no conflict with WiFi. `pinMode(INPUT)` and 12-bit reads
  are already set in `setup()`.
- **Logic matches the module:** dry soil → high raw → pump ON after 1.5 s; wet soil →
  low raw → pump OFF; raw between 1500 and 2500 → keeps the current state (hysteresis,
  so it does not chatter).
- **One calibration step:** the thresholds 2500 / 1500 are defaults. After wiring,
  remove the fake jumper, send `o`, then `t`:
  - probe in **dry** soil → note the `soil=` number (should be > 2500)
  - probe in **wet** soil → note the number (should be < 1500)
  - If they fall outside, send the two numbers — then `SOIL_DRY_RAW` / `SOIL_WET_RAW`
    in `config.h` get changed and re-flashed (~3 min).

## Three cautions while wiring

1. **One 5 V source at a time** — USB or booster, never both (as step 4.8 says).
2. **Capacitor polarity** — long leg to 5 V, short leg to GND.
3. **ch7 must be NC** (as written) — relay off = charging; during **Sweep (I-V curve)**
   the ch7 LED lights and charging stops. If it were on NO, it would charge only during
   a sweep — wrong.

## Not in this plan

The **DS18B20** (D4 + 4.7 kΩ) and the **battery divider** (20 kΩ / 10 kΩ → D39) — those
two stay as `temp` / `battery` warnings in the app until wired.
