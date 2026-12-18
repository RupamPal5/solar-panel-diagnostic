# Surya-Jal WiFi Phone Web App

Offline phone control and self-diagnosis served directly by the ESP32 from `PROGMEM`. No router, no CDN, and no internet connection required.

## How to join

1. Power the ESP32 (USB or 5 V boost rail).
2. On your phone, join the WiFi network:
   - **SSID:** `SuryaJal`
   - **Password:** `suryajal2026`
3. Open **`http://192.168.4.1`** in your phone browser.

### Optional home router (AP + STA)
To also reach the board from a PC on your home WiFi, set `WIFI_STA_SSID` and `WIFI_STA_PASS` in `firmware/solar_diagnostic/config.h` and re-flash. On boot, Serial prints:

```text
# wifi AP 192.168.4.1  STA 192.168.1.xx
```

## HTTP endpoints

All `/api/*` endpoints return `application/json` with `Cache-Control: no-store`.

| Endpoint | Response / notes |
|---|---|
| `GET /` | Single-page phone web app (PROGMEM, < 20 KB, offline) |
| `GET /api/state` | `{ok, temp_c, temp_src, fake_temp, light, light_ref, soil_raw, soil_mode, pump, batt_v, uptime_s, ip, panel_v, panel_i, active_fault}` — `temp_src` is `real` (DS18B20), `fake` (app/serial simulated value) or `none` |
| `GET /api/sweep` | Runs a 6-step I–V sweep: `{ok, voc, isc, pmax, ff, label, steps:[{ch, ohm, v, i, r_meas}]}` |
| `GET /api/diag` | Runs a sweep + applies any active simulated fault: `{ok, verdict, checks:[{id, name, status, detail, fix}]}` |
| `GET /api/wipe` | Runs 2 SG90 wiper passes: `{ok, passes}` |
| `GET /api/pump?on=0\|1` | Turns pump relay (ch 8, IO16) off/on: `{ok, pump}` |
| `GET /api/relay?ch=1..8&on=0\|1` | Controls relay channels 1–8: `{ok, ch, on}` |
| `GET /api/dance` | Fires relays 1–8 in sequence (`testRelays()`): `{ok}` |
| `GET /api/capture` | Saves current LDR reading as 100% reference: `{ok, light_ref}` |
| `GET /api/fault?set=NAME` / `?clear=1` | Sets or clears simulated fault: `{ok, active_fault}` |
| `GET /api/label?s=text` | Updates sweep CSV label: `{ok, label}` |
| `GET /api/temp?set=70` / `?clear=1` | Simulated panel temperature (10–90 °C in the app, −10…120 accepted): `{ok, temp_c, temp_src, fake_temp}`. Used only while no DS18B20 is connected; a real probe always wins |

## Temperature probe (real vs simulated)

- No DS18B20: the app's **Temperature probe** slider + **Set sim temp** sends `/api/temp?set=N`;
  the tile shows a `sim` tag and the diag check warns "Simulated temperature".
- Plug the DS18B20 (D4 + 4.7 kΩ pull-up): the firmware re-scans the One Wire bus every 5 s,
  finds it without a reboot, and switches to the real reading automatically. The app shows
  `REAL PROBE`, disables the slider, and pops a toast: *Real temperature probe detected*.
- Serial: `k 55` / `k off` does the same as Set / Clear.

## Simulated faults (`BREAK IT (SIMULATED)`)

Faults are applied in software inside `/api/diag` **before** evaluating rules. Nothing physical is damaged.

| Fault ID | Simulated effect | Expected verdict |
|---|---|---|
| `panel_dark` | `voc = 0.05`, `isc = 0` | `panel_light` fail |
| `diode_rev` | `isc = 0`, `voc` unchanged | `panel_current` fail |
| `load_open_3` | step 3: `v = voc × 0.98`, `i = 0` | `load_3` fail |
| `relay_dead` | all 6 steps: `v = voc × 0.98`, `i = 0` | `relay_power` fail |
| `ldr_dead` | `light = 0` | `light_sensor` fail |
| `soil_open` | `soil_raw = 0` | `soil` warn |
| `temp_missing` | `temp = NaN` | `temp` warn |
| `batt_low` | `batt_v = 3.0` | `battery` fail |

## Serial commands

All existing serial commands keep working (`h`, `i`, `s`, `x`, `v`, `l`, `a`, `c`, `t`, `d`, `w`, `o`, `k`), plus `r` for `testRelays()`.
