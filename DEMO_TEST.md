# School demo — test hypothesis + run sheet

Date: 18 Dec 2026 · Bench: home (ESP32 on COM5, phone app over SoftAP `SuryaJal`)

## 1. The hypothesis (what the exhibition claims)

> **If the shape of the I-V curve carries enough information, the nine features we
> compute separate the five conditions (clean / dust / shade / heat / series) better
> than a single power reading does — and the system can act on it (wipe only when
> the panel is dusty).**

The test: does the pipeline turn a 6-load sweep into a correct diagnosis, and can
the same board run the relay load bank, the servo wiper and the phone app?

## 2. Real vs simulated — say this at the desk

| Part | Status |
|---|---|
| ESP32 + INA219 + 6-relay load bank + panel sweep | **Real measurement** |
| Servo wiper, soil/pump relay, WiFi app, `WHAT'S WRONG?` rules | **Real** |
| `Break it (SIMULATED)` fault buttons | **Simulated**, labelled on screen |
| `figures/` (I-V, P-V, confusion, method comparison), `reports/model_report.txt` | **Simulated data** (`data/solar_data_SIMULATED.csv`) — label SIMULATED on the poster |
| 5-class tree on the board (`model.h`) | **Not deployed** (`model classes: 0` → device says `none`) until trained on real labelled sweeps |

## 3. Test run sheet — what "everything works" means

| # | Check | How | Pass looks like | Result |
|---|---|---|---|---|
| T1 | Synthetic pipeline | `simulate_data.py` → `analyze.py data/solar_data_SIMULATED.csv` → `plot_curves.py data/solar_data_SIMULATED.csv` | 150 rows, 4 figures, report; `model.h` left untouched | **PASS** 18 Dec — threshold 99.3 % detect; rules 100 / 90.7; tree 100 / 98.7; forest 100 / 100; `model.h` untouched |
| T2 | Firmware build | `arduino-cli compile --fqbn esp32:esp32:esp32 firmware/solar_diagnostic` | compiles; ~82 % flash, ~18 % RAM | **PASS** 18 Dec — **83 % / 18 %** (1,093,711 B; temp probe + charts + low-current diag guard) |
| T3 | Flash + boot | `arduino-cli upload -p COM5 …`; serial `i` | firmware 1.2, INA219 OK, `wifi AP SuryaJal ip=192.168.4.1`, model classes 0 | **PASS** 18 Dec |
| T4 | Relay dance | `r` (serial) / **Relay dance** (app) | ch 1..8 click in order | **PASS** — firmware start/done; clicks confirmed earlier by Rupam |
| T5 | Sweep (I-V curve) | `s` (serial) / **Sweep (I-V curve)** (app) | one CSV row; app draws I-V + P-V charts + 6-row table | **PASS (serial)** 18 Dec — voc 0.876 V in the dark room; **app charts PASS in Playwright mock** (sun + weak light) — re-check on the phone |
| T6 | Wipe (servo) | `v` (serial) / **Wipe (servo)** (app) | 2 passes, parks | **PASS on USB** 18 Dec — `WIPE start: 2 passes` → `WIPE done: parked`; **battery: open** |
| T7 | Virtual pump | `d` / `w` / **Pump ON/OFF** | relay ch 8 clicks + LED | **PASS** (earlier, Rupam) |
| T8 | Self-diagnosis | **WHAT'S WRONG?** | verdict + checks with fix text | **PASS** (earlier, Rupam) |
| T9 | Simulated faults | **Break it (SIMULATED)** → **CLEAR** | names the fault and the fix; CLEAR resets | **PASS** (earlier, Rupam) |
| T10 | WiFi from battery (no USB) | battery switch ON → phone WiFi list | `SuryaJal` appears; `192.168.4.1` opens | **PASS** (Rupam); **servo on battery FAIL** |
| T11 | Temperature probe (sim → real) | **Set sim temp** slider; then plug DS18B20 | tile shows `sim`; probe found ≤ 5 s → `REAL PROBE` + toast | **PASS (mock)** 18 Dec — Playwright: none → fake 72 °C → real 34.5 °C + toast; serial `k 60` → `(sim)`, `k off` → `nan`; real-probe half needs the DS18B20 fitted |
| T12 | Low-current self-check guard | weak/small panel → **WHAT'S WRONG?** | no fake Ω from noise; loads say “too weak to test”; panel current names weak light / small panel first | **PASS (build + flash)** 18 Dec — compiled, uploaded COM5, hash verified, `i` + `s` run; **phone tap pending** to confirm wording |

## 4. Open before school

1. **Servo on battery** — add a **1000 µF** electrolytic across 5 V and GND (long leg → 5 V) near the servo/relay power; cell ≥ 3.7 V. Diagnosis A/B/C still unanswered (dot red? board dies? nothing moves?).
2. **Loose contacts ch2 (D14, 4.7 Ω) and ch6 (D32, 22 Ω)** — tighten the relay screws / resistor legs; they read open intermittently.
3. **DS18B20** — not wired (D4 + 4.7 kΩ pull-up). Until then use the app's **Temperature probe** slider (Set sim temp) — it is tagged `sim`; when the probe is plugged in the board finds it within 5 s, switches to `real` and the app pops a toast. `temp` diag warns while simulated.
4. **Battery divider** — not wired (20 kΩ / 10 kΩ → D39); battery shows 0.04 V, diag warns.
5. **Light reference** — currently 297 (indoor). Re-run `c` in clear sun with a clean panel before the demo.
6. **Light for the sweep** — torch 2–3 cm on the panel face, dead still (or sunlight); indoor room light gives only ~0.88 V / 0 mA.
7. **Real labelled sweeps** (5 conditions × 30) → `analyze.py data/solar_data.csv` → re-flash — optional; without it the on-device classifier stays `none` (sweep + charts + WHAT'S WRONG? still work; automatic dust→wipe stays off and Wipe is manual).
8. **Graphs** — `figures/iv_curves.png` + `pv_curves.png` (all 5 classes) and one small chart per condition: `curve_clean.png`, `curve_dust.png`, `curve_shade.png`, `curve_heat.png`, `curve_series.png` (bad joint). All from `data/solar_data_SIMULATED.csv` — label **SIMULATED** on the poster. Synthetic loads now match the real bench (3.3 / 4.7 / 5.6 / 10 / 15 / 22 Ω).
9. **K2 (4.7 Ω) contact check** — when the 4.7 Ω resistor is seated properly, its row in the sweep table shows current (not 0 A); a 0 A row on K2 means re-seat the leg/screw.
10. **Small home panel on WHAT'S WRONG?** — the old 14 × 8 cm panel gives Voc ≈ 3.7 V but < 1 mA under a lamp, so the self-check still ends in **FAIL** on *panel current* but now explains “weak light or a small panel” first and skips loads 1–6 + relay board with “too weak to test” (no 20–40 Ω fake values). Confirm once on the phone after the 18 Dec flash; the full check belongs on the 4-panel array in direct sun.

## 5. The 6-minute demo (phone app order)

1. Battery ON → phone WiFi → **SuryaJal** → open `http://192.168.4.1`.
   Say: *the model runs its own WiFi — no internet, no laptop.*
2. **Live readings** — point at the tiles: panel V, panel A, light, soil, battery, pump.
3. **WHAT'S WRONG?** — tap, show the verdict + checks.
4. **Sweep (I-V curve)** — relays click one by one → the I-V and P-V charts draw on the phone + the 6-load table. Explain Voc, Isc, Pmax (red ring), FF.
5. **Dust → wipe → better number** (if real light + dust): sprinkle 2–4 g talcum/chalk on the roof → **Sweep** (current drops) → **Wipe (servo)** → **Sweep** (current comes back). *This is the winning number.*
6. **Break it (SIMULATED)** — e.g. **Panel dark** → **WHAT'S WRONG?** → names the fault + fix → **CLEAR**. Say: *simulated — we break it on purpose to show the diagnosis.*
7. **Wipe (servo)** — show the servo moves (say: *this is the wiper; Sweep is the panel test*).
8. **Pump ON/OFF** — relay ch 8 click + LED = virtual pump (real pump plugs into the same channel at school).
9. **Relay dance** — all 8 channels click.
10. Close: the poster graphs are **SIMULATED** pipeline validation; the live numbers are **real measurements**; the classifier is not trained on real data yet.
