# PROMPT — Surya-Jal phone web app (WiFi control + "What's wrong?" diagnosis)

> Paste this whole file into the other AI. It is self-contained: it describes the
> existing hardware, the existing firmware, exactly what to add, and how it will be
> checked. Do not skip the constraints section.

---

## 0. What this is

A school science-fair project called **Surya-Jal**: a small solar panel drives a
programmable **electronic load bank** (six power resistors switched by relays), an
**INA219** current sensor measures the panel, and the ESP32 draws the panel's
**I-V / P-V curve**. The same board also runs a **panel wiper servo**, a **soil
probe + pump relay**, and a **charge-cut relay**.

The electronics are built and working on a bench. The firmware today is
**serial-only** (USB). The job is to add **WiFi + a phone web app** on top, without
breaking anything that already works.

Two features are required:

1. **Control + live readings from a phone over WiFi.**
2. **"What's wrong?"** — one button that runs a real self-diagnosis and names the
   fault, and **next to it** a **"Break it"** panel that injects known faults so a
   judge can watch the system find them.

---

## 1. Existing hardware (do not change the wiring)

ESP32 DevKit, classic 30-pin. FQBN: `esp32:esp32:esp32`.

| Function | ESP32 pin | Notes |
|---|---|---|
| Relay K1 (3.3 Ω load) | IO13 | active LOW |
| Relay K2 (4.7 Ω) | IO14 | active LOW |
| Relay K3 (5.6 Ω) | IO25 | active LOW |
| Relay K4 (10 Ω) | IO26 | active LOW |
| Relay K5 (15 Ω) | IO27 | active LOW |
| Relay K6 (22 Ω) | IO32 | active LOW |
| Relay ch7 — charge cut | IO17 | active LOW |
| Relay ch8 — pump | IO16 | active LOW |
| Servo (panel wiper) | IO18 | 50 Hz, park 140°, wipe 30–140°, 2 passes |
| Soil probe (analog) | IO35 | dry > 2500, wet < 1500 |
| Light sensor LDR (analog) | IO34 | 0–4095 |
| Battery sense | IO39 | divider ×3.0 |
| INA219 SDA / SCL | IO21 / IO22 | I2C address **0x40** |
| DS18B20 temp | IO4 | **not fitted yet** — firmware uses a fake 55 °C |

The INA219 is the panel instrument: `Vin+` receives the panel through a series
diode, `Vin−` goes to the load-bank bus. Bus voltage = panel voltage, shunt
current = panel current. The firmware already selects the **32 V / 2 A**
calibration preset.

---

## 2. Existing firmware (reuse it, do not rewrite it)

Files:

```
firmware/solar_diagnostic/config.h            // pins, load values, thresholds
firmware/solar_diagnostic/solar_diagnostic.ino
```

Already implemented and working:

- `sensorReady()` — true if the INA219 answered on I2C
- `sweep()` — closes the six relays one at a time, records V and I for each
- `printRow()` — prints one CSV row to Serial
- `wipePanel()` — the servo wipe
- `testRelays()` — fires all 8 relay channels in sequence
- `captureLightRef()` — stores the light reference
- `relayWrite(k, on)`, `pumpWrite(on)`, `chargeCutWrite(on)`
- `printInfo()`, `printTempLight()`
- a line-based serial command parser (`handleLine`)

Serial commands that **must keep working exactly as they do now**:
`h i s x v l a c t d w o r k`

`LOAD_OHMS[]` is `{ 3.3, 4.7, 5.6, 10.0, 15.0, 22.0 }`.

---

## 3. What to build

### 3.1 WiFi

- **Always** start a SoftAP: SSID `SuryaJal`, password `suryajal2026`.
  The phone joins that network and opens `http://192.168.4.1`. This is the only
  thing that must work at school, where there is no router.
- **Optionally** also join a home router if `WIFI_STA_SSID` is non-empty in
  `config.h` (AP + STA at the same time). This exists so the developer can reach
  the board from a PC on the LAN.
- On boot, print both IPs to Serial:
  `# wifi AP 192.168.4.1  STA 192.168.1.42`

### 3.2 HTTP server

Use the ESP32 core only: `#include <WiFi.h>` and `#include <WebServer.h>`.
No external libraries, no CDN, no internet dependency anywhere.

JSON endpoints (all return `application/json`):

| Endpoint | Returns |
|---|---|
| `GET /` | the single-page app (HTML from PROGMEM) |
| `GET /api/state` | `{ok, temp_c, light, light_ref, soil_raw, soil_mode, pump, batt_v, uptime_s, ip}` |
| `GET /api/sweep` | `{ok, voc, isc, pmax, ff, label, steps:[{ch, ohm, v, i, r_meas}]}` |
| `GET /api/diag` | `{ok, verdict, checks:[{id, name, status, detail, fix}]}` |
| `GET /api/wipe` | `{ok, passes}` |
| `GET /api/pump?on=0\|1` | `{ok, pump}` |
| `GET /api/relay?ch=1..8&on=0\|1` | `{ok, ch, on}` |
| `GET /api/dance` | runs `testRelays()`, `{ok}` |
| `GET /api/capture` | runs `captureLightRef()`, `{ok, light_ref}` |
| `GET /api/fault?set=NAME` / `?clear=1` | `{ok, active_fault}` |
| `GET /api/label?s=text` | `{ok, label}` |

`status` is exactly one of `"pass" | "warn" | "fail" | "skip"`.

### 3.3 Refactor rule (important)

`sweep()` currently prints. Refactor it into:

```cpp
struct SweepResult {
  float voc, isc, pmax, ff;
  float v[6], i[6];
};
bool sweepRun(SweepResult& out);
```

Then `printRow()` and `/api/sweep` both consume `SweepResult`. Do not duplicate the
sweep logic. The serial output must stay byte-identical in shape.

### 3.4 Blocking is acceptable

A sweep takes ~4 s and the servo wipe ~4 s. Keep them synchronous inside the
request handler; the browser waits. Set the JS `fetch` timeout to 15 s and show a
spinner while it runs.

---

## 4. The diagnosis engine — `GET /api/diag`

Runs one sweep internally, then evaluates these checks **in order**. The thresholds
below are starting values to be tuned after the first real sunlight sweep; do not
invent different ones.

| id | name | rule |
|---|---|---|
| `ina219` | Current sensor | I2C ping 0x40 fails → **fail**: "Current sensor not found. Check Vcc, Gnd, Scl, Sda." Everything downstream → `skip`. |
| `panel_light` | Panel light | `voc < 0.5` → **fail** "Panel gives no voltage: dark, covered, or not connected." `0.5–2.5` → **warn** "Weak light on the panel." `≥ 2.5` → **pass** |
| `panel_current` | Panel current | if `voc ≥ 2.5` and `isc < 0.005` → **fail** "Panel has voltage but no current: diode reversed or a bad joint." if `voc < 2.5` → **skip**. else **pass** |
| `load_1..6` | Load N | per step: if `v_step > 0.9 × voc` → **fail** "Relay N is not closing, or resistor N is open." if `i_step < 1e-5` and `v_step < 0.05` → **fail** "Relay N looks shorted to ground." else if `r_meas` (`v/i`) is off the nominal value by more than 40 % → **warn** "Resistor N measures X Ω, expected Y Ω." else **pass** |
| `relay_power` | Relay board | if **all six** load checks failed with "not closing" → **fail** "Relay board probably unpowered: check JD-VCC 5 V and GND." |
| `light_sensor` | Light sensor | value is 0 or 4095 and does not change between two reads → **fail** "LDR not connected." `< 300` → **warn** "LDR covered or in shadow." else **pass** |
| `soil` | Soil probe | raw is exactly 0 or 4095 → **warn** "Soil probe open or shorted (reading a rail)." `1500–2500` → **pass** "Soil in the middle range." `< 1500` → **pass** "Soil wet." `> 2500` → **pass** "Soil dry." |
| `temp` | Temperature | `isnan(temp)` → **warn** "DS18B20 not fitted; fake 55 °C in use." else **pass** |
| `battery` | Battery | `batt_v < 0.5` → **warn** "Battery divider not connected." `< 3.3` → **fail** "Battery low: charge cut active." else **pass** |

`verdict` = the worst status present (`fail` > `warn` > `pass`), or `skip` if
everything is skipped.

Every `fail` and `warn` **must** carry a `fix` string — one plain sentence a
16-year-old can act on. No jargon without a next action.

---

## 5. Fault injection — the "Break it" panel

`/api/fault?set=NAME` stores a fault id. The diagnosis engine applies it to the
values **before** evaluating, so the checks must catch it. This is a **demo of the
diagnosis**, not a way to damage hardware — nothing physical changes.

| NAME | Simulated effect | Expected verdict |
|---|---|---|
| `panel_dark` | `voc := 0.05`, `isc := 0` | `panel_light` fail |
| `diode_rev` | `isc := 0`, voc untouched | `panel_current` fail |
| `load_open_3` | step 3: `v := voc × 0.98`, `i := 0` | `load_3` fail |
| `relay_dead` | all six steps: `v := voc × 0.98`, `i := 0` | `relay_power` fail |
| `ldr_dead` | `light := 0` | `light_sensor` fail |
| `soil_open` | `soil_raw := 0` | `soil` warn |
| `temp_missing` | `temp := NaN` | `temp` warn |
| `batt_low` | `batt_v := 3.0` | `battery` fail |

`?clear=1` removes it.

**The UI must label this panel `SIMULATED` in visible text.** A judge must never be
able to mistake a simulated fault for a real measurement.

---

## 6. The page (`GET /`)

One HTML document, inline CSS and JS, stored in PROGMEM as `R"rawliteral(...)"`.
Under 20 KB. No external requests of any kind.

Mobile-first, readable in daylight, tap targets ≥ 48 px.

Layout, top to bottom:

1. **Header** — `Surya-Jal`, a connection dot (green = last poll OK), the board IP.
2. **Live readings** — six tiles, polled from `/api/state` every 2 s:
   Panel V · Panel A · Temperature · Light · Soil · Battery.
   Show `--` when a value is unavailable. Never show a fake number as real.
3. **`WHAT'S WRONG?`** — one large primary button. On press: `GET /api/diag`,
   then render every check as a row: status colour, name, detail, and the fix line
   under it. Show the overall verdict at the top of the list.
4. **`BREAK IT (SIMULATED)`** — a grid of the eight fault buttons plus `CLEAR`.
   The active fault stays highlighted.
5. **Controls** — `Sweep` · `Wipe panel` · `Pump ON` / `Pump OFF` · `Relay dance` ·
   `Capture light ref`.
6. **Log** — last 20 actions with timestamps, in-page only (no storage).

Colour is a signal, not decoration: green `pass`, amber `warn`, red `fail`, grey
`skip`. Use text labels too, never colour alone.

---

## 7. Constraints (hard)

- Do **not** change the wiring map, the relay logic polarity, or the existing
  serial commands.
- Do **not** add any library outside the ESP32 core.
- The page must work with **no internet**, from the ESP32 alone.
- Keep the HTML in PROGMEM; do not serve files from SPIFFS.
- Keep the fake-temperature behaviour when no DS18B20 is present.
- No `String` concatenation in a loop (heap fragmentation). Build JSON with
  `snprintf` into a fixed buffer.
- Report the flash and RAM usage after compiling.

---

## 8. Acceptance tests (the reviewer will run these)

1. `arduino-cli compile --fqbn esp32:esp32:esp32 firmware/solar_diagnostic` →
   clean, no warnings that matter.
2. Serial still accepts `i`, `t`, `v`, `r`, `s` and prints the same output as before.
3. Phone joins `SuryaJal`, opens `http://192.168.4.1`, page loads with no external
   requests (check the network tab).
4. `/api/state` returns live values that match `t` on Serial.
5. `/api/diag` with a healthy bench returns no `fail`.
6. `/api/fault?set=diode_rev` then `/api/diag` → exactly one `fail`, on
   `panel_current`, and its `fix` mentions the diode.
7. `/api/fault?set=load_open_3` then `/api/diag` → `load_3` fails, the other five
   load checks pass.
8. `/api/fault?clear=1` then `/api/diag` → back to no `fail`.
9. `/api/wipe` moves the servo; `/api/pump?on=1` clicks relay 8.
10. Page usable at 360 px wide, no horizontal scroll.

---

## 9. Deliverables

- `firmware/solar_diagnostic/config.h` — add the WiFi constants.
- `firmware/solar_diagnostic/solar_diagnostic.ino` — WiFi, server, refactor of
  `sweep()`, the diagnosis engine, fault injection.
- optionally `firmware/solar_diagnostic/web_page.h` — the HTML in PROGMEM.
- A short `WIFI.md` with: how to join, the IP, every endpoint, and the fault list.

Do not touch `final-kit/blueprint.html`.
