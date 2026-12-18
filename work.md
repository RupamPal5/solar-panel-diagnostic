# work.md — align load-bank resistor values with the real parts

Date: 17 Dec 2026 (updated)
Task owner: frontier AI in the other app (no coding in the Jarvis build chat).

## Why

Rupam said to follow `final-kit/blueprint.html`, and read the K1 resistor in hand:
**"3E3 5W H26" = 3.3 Ω, 5 W**.
For K3 he could not find 6.8 Ω and bought **5E6 ±5% = 5.6 Ω, 5 W**.

Real load bank on the bench:

| Channel | Relay | ESP32 pin | Resistor (real part) | Blueprint design |
|---|---|---|---|---|
| K1 | IN1 | IO13 | **3.3 Ω** (3E3 5W) | 3.3 Ω |
| K2 | IN2 | IO14 | 4.7 Ω (4E7) | 4.7 Ω |
| K3 | IN3 | IO25 | **5.6 Ω** (5E6 ±5%) | 6.8 Ω (not available) |
| K4 | IN4 | IO26 | 10 Ω (10E) | 10 Ω |
| K5 | IN5 | IO27 | 15 Ω (15E) | 15 Ω |
| K6 | IN6 | IO32 | 22 Ω (22E) | 22 Ω |

`firmware/solar_diagnostic/config.h` and `final-kit/finish-guide.html` currently say
**3.9 / 4.7 / 5.6 / 10 / 15 / 22 Ω**. Only **K1 is wrong (3.9 -> 3.3)**; K3 = 5.6 Ω is
correct for the real part (leave it). `blueprint.html` is the design reference — do not edit it;
the 6.8 -> 5.6 substitution is a real-part deviation to note, not a bug.

## Changes

### 1. `firmware/solar_diagnostic/config.h`
- Line 32: `LOAD_OHMS` -> `{ 3.3f, 4.7f, 5.6f, 10.0f, 15.0f, 22.0f }` (only 3.9f -> 3.3f).
- Lines 24-27 comment: prints are `3E3-5W = 3.3 ohm, 4E7-5W = 4.7 ohm, 5E6 = 5.6 ohm, 10E-5W = 10 ohm, 15E-5W = 15 ohm, 22E-5W = 22 ohm` (2E2-3W = 2.2 Ω bad-joint prop, not a load). Note K3 is 5.6 Ω because 6.8 Ω was not available (blueprint design value 6.8 Ω).
- Line 31 comment: `3.3-5.6 ohm` instead of `3.9-5.6 ohm`.

### 2. `final-kit/finish-guide.html`
Replace 3.9 -> 3.3 only (leave 5.6 alone):
- line 90: "6 load resistors 3.9 / 4.7 / 5.6 / 10 / 15 / 22 Ω" -> "3.3 / 4.7 / 5.6 / 10 / 15 / 22 Ω"
- line 120: IN1 "3.9 Ω load" -> "3.3 Ω load"
- line 142: flow strip "R 3.9…22 Ω" -> "R 3.3…22 Ω"
- line 152: ch 1 "3.9 Ω" -> "3.3 Ω"
- line 160: checkbox text ch 1 3.9 -> 3.3 (leave ch 3 5.6)
- lines 841, 847, 848: embedded `config.h` snippet — same edits as `config.h` (3.9f -> 3.3f, comments).
- Grep the file after editing: `3\.9|3E9` should have no load-bank hits; `5\.6|5E6` stays.

### 3. Check nothing else depends on the old values
- `LOAD_OHMS` appears only in `config.h:32` and is printed in `solar_diagnostic.ino:313`. The sweep uses measured V/I, so no feature math change is needed.
- No other firmware file matched 3.9 / 5.6.

## Verify
- `arduino-cli compile --fqbn esp32:esp32:esp32 firmware/solar_diagnostic` -> clean.
- `grep -n "3\.9\|3E9" final-kit/finish-guide.html firmware/solar_diagnostic/config.h` -> no load-bank hits.
- Do not change `blueprint.html`, relay pins, or sweep logic.

## Debug build (Jarvis, 19 Dec ~05:30) — HTTP trace

Phone app: Sweep does nothing while serial `s` works. Board uptime showed no
reboot, so the handler either never ran or answered with `ok:false`.

Added to firmware:
- `httpTrace()` prints `# HTTP <path> @<ms>` on Serial for every request
  (root, state, sweep start/done, diag, wipe, pump, relay, dance, capture,
  fault, label, 404). `/api/sweep` also prints `DONE voc=.. isc=..` or
  `FAILED: INA219 not detected`.
- `web_page.h`: Sweep button now writes "Sweeping... (~3 s)" in the box
  immediately, shows `Sweep failed: <error>` / `Sweep error: <msg>` in the box
  instead of only in the log. `act()` gained an `errCb` argument.

Compile machine note: i5-12450HX, 16 GB, NVMe — still 16 min. `gemini` process
at ~100% CPU + Defender real-time on. Build cache is at
`C:\Users\RUPAM\AppData\Local\arduino\sketches\A6D55F2DD2FE7B14A3B84621D4B3FE8B`.

## Review of the WiFi build (Jarvis, 19 Dec 2026) — FIXED in the repo

All three findings below were applied by Jarvis directly on 19 Dec 2026 (Rupam
asked for the fix in-chat). Kept here as the record.

- **R1 fixed** — `handleApiDiag()` now skips `load_1..6` and `relay_power` when
  `voc < 0.5 V`, and `relay_power` only passes when some load actually drew
  current (`drewCurrent > 0`), otherwise `skip`.
- **R2 fixed** — `light_sensor` fails only when the LDR reads 0 while `voc > 1.0 V`;
  `4095` both reads is now `pass` "LDR saturated (very bright)".
- **R3 fixed** — `setup()` calls `ds18b20.setWaitForConversion(false)` and
  `readPanelTemp()` kicks a conversion at most every 900 ms and returns the
  previous result. No more 750 ms block inside `/api/state`.



Static review of `solar_diagnostic.ino` / `web_page.h` / `config.h` after the
frontier AI delivered the WiFi app. Three findings, in priority order.

### R1 — BLOCKER: dark panel produces six false failures

`handleApiDiag()`, the `load_1..6` loop (around line 727):

```cpp
if (voc >= 0.5f && vs > 0.9f * voc) { ...open... }
else if (is < 1e-5f && vs < 0.05f)   { ...shorted to ground... }
else if (is > 1e-5f)                 { rMeas = vs / is; ... }
```

When the panel is dark (`voc` ≈ 0.004 V) the guard on the first branch fails, so
the code falls through and evaluates `rMeas` on noise. Two bad outcomes:

- current is tiny but non-zero → `rMeas` is meaningless (≈ 20 Ω) → **four false
  `warn`s** "Resistor N measures 20.0 ohm, expected 3.3 ohm";
- current is exactly zero → `is < 1e-5 && vs < 0.05` → **six false `fail`s**
  "Relay N looks shorted to ground".

This is the demo a judge will actually do: cover the panel with a cloth and press
*What's wrong?*. The app must say "panel is dark", not "six relays are shorted".

Also `relay_power` reports **pass** "Relay board is responding" in that state,
because `openCount` stays 0 when nothing can be measured. That is a claim the
diagnosis cannot support.

**Fix:** skip the electrical checks when there is no panel voltage.

```cpp
if (voc < 0.5f) {
  for each load: add(id, nm, "skip", "Skipped: panel gives no voltage.", "");
  add("relay_power", "Relay board", "skip", "Skipped: panel gives no voltage.", "");
} else {
  ...existing loop...
  // relay_power: only claim pass if at least one load actually drew current
}
```

`relay_power` should be `pass` only when some `iStep[k] > 1e-4`, otherwise `skip`.

### R2 — MAJOR: a saturated LDR is reported as "not connected"

```cpp
if ((light1 == 0 && light2 == 0) || (light1 == 4095 && light2 == 4095)) {
  ... "LDR not connected" ... fail
}
```

The LDR already reads 4088–4093 under a phone torch. Direct sunlight will pin it
at **4095**, and the app will then announce that the light sensor is disconnected
while it is working perfectly.

**Fix:** only call it disconnected when it reads 0 while the panel is producing
voltage; treat 4095 as saturated.

```cpp
if (light1 == 0 && light2 == 0 && voc > 1.0f)  fail "LDR not connected"
else if (light1 == 4095 && light2 == 4095)     pass "LDR saturated (very bright)"
else if (light2 < 300)                         warn "covered or in shadow"
```

### R3 — MINOR: every `/api/state` poll blocks ~750 ms

`readPanelTemp()` calls `ds18b20.requestTemperatures()`, which by default waits
for the full conversion. `/api/state` is polled every 2 s, so the web server is
blocked roughly 40 % of the time, and a sweep request arriving during a poll waits.

**Fix:** `ds18b20.setWaitForConversion(false);` in `setup()`, and cache the
temperature — read it at most once every 2 s from `loop()`, and have
`/api/state` and `/api/diag` read the cache.

### Confirmed good (static)

- `LOAD_OHMS` is `{3.3, 4.7, 5.6, 10.0, 15.0, 22.0}`, firmware 1.2.
- `sweepRun()` is a real refactor: `printRow()` and the web handlers share it.
- No external URL, `@import` or CDN anywhere in `web_page.h` — genuinely offline.
- Every JS `fetch` path matches a registered handler.
- `SIMULATED` is visible in the page markup and in the fault hint.
- JSON built with fixed buffers, no `String` concatenation in loops.

## Next task for the other AI — phone web app

See `wifi-app-prompt.md` (19 Dec 2026). Self-contained prompt for:
WiFi SoftAP + HTTP server on the ESP32, a phone page with live readings, a
`WHAT'S WRONG?` self-diagnosis, and a side-by-side `BREAK IT (SIMULATED)` fault
panel. Reuses the existing firmware functions; keeps the serial commands intact.

## Bench context (17 Dec 2026)
- Cell OUT. K1 (3.3 Ω) is attached to K1 right outer screw (NO), other leg free. K2–K6 not attached yet.
- Next: build GND bus (breadboard rail -> ESP32 GND row), connect K1 free leg to it, then K2–K6.
- JD-VCC confirmed on VIN (5 V). Diode band check deferred until a sweep shows ~0 current.
- Upload status of the merged sketch still unconfirmed.
- School-side sensor changes: apply after the home bench is settled (nine-change list in `school-fare/5_build-blueprint.html`).

## 18 Dec 2026 — phone charts + demo run sheet (Jarvis)

- `web_page.h`: `Sweep` button now draws **I-V and P-V SVG charts** from the real
  sweep points (plus red ring on the max-power point); summary/table switch to
  adaptive decimals so mA-scale currents show (`0.00020 A`, not `0.000`).
- Buttons renamed to kill the mix-up: **Sweep (I-V curve)** and **Wipe (servo)**.
- Verified in Playwright against a mock server (`solar_ui_test`, sun + weak cases);
  compiled (82 % flash / 18 % RAM) and flashed to COM5. `i` confirms firmware 1.2,
  INA219 OK, AP `SuryaJal 192.168.4.1`, model classes 0.
- `DEMO_TEST.md`: hypothesis, real-vs-simulated line, T1–T10 run sheet, open items,
  6-minute demo order. Synthetic pipeline re-run: 150 samples, tree 98.7 %,
  forest 100 %, `model.h` untouched (guard).

## 18 Dec 2026 — simulated temperature probe + per-condition graphs (Jarvis)

- `UPGRADE_CHECK.md`: the upgrade-wiring answer saved (ch7 charge cut, ch8 pump,
  FC-28 on D35, 1000 µF cap, calibration `t` dry/wet, cautions).
- Firmware: temperature source is tracked (`real` / `fake` / `none`). `tempService()`
  re-scans the One Wire bus every 5 s, so plugging a DS18B20 in later is found with no
  reboot; a real probe always wins over the simulated value. New `/api/temp?set=N`
  and `?clear=1`; `/api/state` now reports `temp_src` and `fake_temp`; diag warns
  "Simulated temperature ..." while fake; `t` prints `(sim)` / `(real)`.
- `web_page.h`: **Temperature probe** section — slider 10–90 °C + Set sim temp /
  Clear sim temp; tile shows `sim` / `real` tag; when the probe arrives the app
  shows `REAL PROBE`, disables the slider and pops a toast. Verified in Playwright
  (mock: none → fake 72 °C → probe 34.5 °C toast).
- `tools/simulate_data.py`: loads fixed to the real bench (3.3 / 4.7 / **5.6** / 10 /
  15 / 22 Ω — K3 is 5.6 Ω, not blueprint 6.8 Ω).
- `tools/plot_curves.py`: adds per-condition charts `figures/curve_clean.png`,
  `curve_dust.png`, `curve_shade.png`, `curve_heat.png`, `curve_series.png`
  (bad joint), titles say `(SIMULATED)` for synthetic data; Pmax ring + label.
  Re-ran simulate → analyze → plot: threshold 99.3 % detect, rules 100 / 90.7,
  tree 100 / 98.7, forest 100 / 100; `model.h` untouched.

## 18 Dec 2026 (late) - screenshot diagnosis fix, final kit docs, GitHub push

- Screenshot (phone 192.168.4.1, 06:14) showed FAIL: Panel V 3.69 V, A 0.0007 A,
  loads 1-5 WARN at 20/20/40/20/20 ohm, message "diode reversed or bad joint".
  Root cause: old 14x8 cm home panel under an indoor lamp gives Voc ~3.7 V but
  < 1 mA; the 3.3-22 ohm load bank is sized for the school 4-panel array, and
  INA219 noise-floor V/I (4 mV / 0.1 mA LSB) produced meaningless rMeas values.
  Diode is not reversed (Voc 3.69 V passes through it).
- Firmware fix (solar_diagnostic.ino, same FW 1.2):
  - panel_current < 5 mA message now names weak light / small panel first,
    then bad diode/joint; fix says test the 4-panel array in direct sun.
  - Load checks: voc < 2.5 V -> skip; is < 5 mA -> skip "too weak to check
    the X ohm resistor" (no r = V/I from noise); drewCurrent counts >= 5 mA;
    relay_power skip wording updated.
  - handleApiSweep r_meas guarded by i >= 5 mA.
  - Rebuilt 83 % flash (1,093,711 B) / 18 % RAM; uploaded COM5, hash verified;
    serial i + s OK.
- Docs updated to final state: final-kit/documentation.html (+ figures 10.6
  SIMULATED, 10.0 bench checks, 11 simulated results, limitations, future scope,
  Loop B honest current state), speech.html (5.6 ohm, phone app + self-check +
  simulated faults + temp probe, 8-step demo, 26 Q&A, recovery lines, honest
  auto-wipe note), index.html, README.md, FILL_AFTER_TESTING.md, blueprint.html
  + blueprint-3d*.html + shop-list.html + BENCH_PLAN.md + finish-guide.html
  (5.6 ohm; finish-guide 3.9 -> 3.3 typo fixed + 18 Dec note).
- PDFs regenerated with Playwright Chromium (preferCSSPageSize): documentation,
  speech, blueprint. final-kit/figures added (SIMULATED plots + phone photo).
- Auto dust->wipe: runScan() exists (serial x) but not armed - model.h is
  placeholder (model classes 0 -> none), loop() has no periodic panel timer.
  Documented honestly in report/speech; activates after 150 real sweeps train
  the model.
- GitHub push: .gitignore anchored /figures/ + /reports/ so final-kit/figures
  is tracked; ignored graphify-out/ and .playwright-mcp/; commit + push main.