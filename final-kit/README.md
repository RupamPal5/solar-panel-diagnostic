# Surya-Jal — final kit

**CBSE Science Exhibition 2026–27 · Navyug School, Peshwa Road**

One ESP32 waters a small plant when the soil is dry, tests its own solar panel, names the most likely fault — **clean, dust, shade, heat or bad joint** — and wipes the panel only when the fault is **dust**.

## Start here

| File | What it is | Open it when |
|---|---|---|
| `index.html` | Hub page — status board and links to everything | First, or on the laptop |
| `your-parts.html` | Photo check of your 21 owned items (16 Dec 2026), safe way to free the old panel + 18650, ≈ ₹50 small-parts list, re-cooked pin map and build order, and **§5**: the school model's chips identified from the 9 photos of 15 Dec (HW-373 V1.2.1 4056 charger, FC-28/LM393 soil module, white mini pump, 4 roof panels, SRD-05VDC-SL-C relay) + how the home kit plugs in + the home "virtual pump" (relay ch 8 click + LED). Offline; 21 item photos + 4 school crops embedded | First, **before cutting any wire** |
| `documentation.html` / `documentation.pdf` | Full project report with figures, blank data sheets and analysis plan | Submit / keep on the table |
| `speech.html` / `speech.pdf` | 30-second opener, ~4½-minute speech, 1-minute version, 8-step phone demo, 26 judge Q&A, recovery lines | Print and hold in hand |
| `blueprint.html` / `blueprint.pdf` | 2D wiring map with layers, chip ID, pin map, 9 upgrade steps, buy list, sketch flow | While soldering and building (A3 print) |
| `finish-guide.html` | Step-by-step wiring guide (W1–W10) with tick boxes and the earlier sketch listing; see its 18 Dec note — the live firmware is `../firmware/solar_diagnostic/` | On the bench |
| `figures/` | SIMULATED pipeline figures (I–V, P–V, per-condition curves, method comparison, confusion matrices) + phone-app photo (18 Dec) | Report §10.6 |
| `shop-list.html` | Offline store checklist: core parts with reference photos, exact specs, kit-estimate prices, tick boxes, do-not-rebuy list, no-borrow tool tips | At the shop counter |
| `blueprint-3d.html` + `open-3d.bat` | Interactive 3D model: real part shapes, wire layers, info cards, 5-fault scan simulation | On the laptop for judges |
| `blueprint-3d-phone.html` | Single-file offline phone build of the 3D model — all 7 GLBs embedded (11.5 MB), no server needed | On the phone |
| `BENCH_PLAN.md` | Tomorrow's plan: bring list, assembly order, meter checks, flashing, test order | On build day |
| `FILL_AFTER_TESTING.md` | Every blank in one checklist | After each test |
| `models/` | 7 GLB files used by the 3D model (`solar-panel.glb` is a spare) | Needed only by `blueprint-3d.html` |

## Honest status (18 Dec 2026)

- **Bench build running:** firmware **v1.2** compiled (83 % flash, 18 % RAM) and flashed to the ESP32 on COM5. Serial checks passed: `INA219 OK`, boost **5.00 V**, relay dance ch 1–8, servo wiper on USB 5 V, virtual pump relay ch 8 click + LED, Wi-Fi AP **SuryaJal** (192.168.4.1) from battery. Load bank on the real bench: **3.3, 4.7, 5.6 (substituted for 6.8), 10, 15, 22 Ω**.
- **Phone app tested (18 Dec):** live tiles, **Sweep (I-V curve)** with I–V and P–V charts, **Wipe (servo)**, **Pump ON/OFF**, **Relay dance**, **Capture light ref**, log, **WHAT'S WRONG?** self-check (10 checks with fixes; skips loads when the panel is too dark or too weak instead of inventing a resistance), **Break it (SIMULATED)** eight fault buttons, and the **Temperature probe** slider (tagged `sim`; a real DS18B20 is auto-detected within 5 s and wins). Firmware 1.2 includes a low-current guard: below 5 mA the self-check says “too weak to test” and never reports a made-up resistance from the INA219 noise floor.
- **Synthetic pipeline (SIMULATED only):** 150 synthetic rows, 30 per condition; 5-fold CV — threshold 99.3 % detect; rules 100 % / 90.7 %; tree 100 % / 98.7 %; forest 100 % / 100 %. The synthetic model is **not deployed**: `model classes: 0` on the board. Figures are in `figures/`, labelled SIMULATED.
- **Not measured yet (still blank on purpose):** panel V<sub>oc</sub>/I<sub>sc</sub> in direct sun, school array, soil raw dry/wet, light reference in clear sun (currently 297 indoor), panel temperature, the **150 real sweeps** and real method accuracies, wiper passes, P<sub>max</sub> clean → dusty. The old home panel (14 × 8 cm) gives V<sub>oc</sub> ≈ 3.69 V but under 1 mA under an indoor lamp — too weak for the 3.3–22 Ω load bank; the main I–V test belongs on the school's 4 roof panels in direct sun.
- **Not fitted yet:** DS18B20 probe (D4 + 4.7 kΩ pull-up), battery divider (D39, 20k/10k; reads ≈ 0.03 V), soil probe (D35), 1000 µF capacitor across 5 V/GND (servo works on USB but not yet on battery alone). The home pump is the relay ch 8 click + LED; the real pump and FC-28 probe connect at school.
- **Built and checked in the folder:** report, speech, 2D blueprint, 3D models (desktop + phone build), store checklist, your-parts check, bench plan, demo test sheet (`../DEMO_TEST.md`), Wi-Fi notes (`../WIFI.md`), upgrade check (`../UPGRADE_CHECK.md`).

## Opening the 3D model

Double-click **`open-3d.bat`**. It starts a small local server in this folder and opens `blueprint-3d.html` in the browser. Keep the small console window open while the model is on screen, and close it when you finish.

If you open `blueprint-3d.html` directly by double-click, Chrome blocks the local `models/*.glb` requests on `file://` and the page falls back to simple shapes. It still works, but you lose the real part models. Manual alternative from this folder:

```bash
py -3 -m http.server 8765 --bind 127.0.0.1
# then open http://127.0.0.1:8765/blueprint-3d.html
```

The page makes **no internet requests** and needs no CDN.

## The week's order

1. **Done on the bench:** wired the re-cooked build, flashed firmware v1.2, tested relays, servo (USB), Wi-Fi AP and phone app; the combined sketch now lives in `../firmware/solar_diagnostic/`. Use `finish-guide.html` / `blueprint.html` as wiring reference.
2. **At school:** connect the 4-panel array and real pump → take the 150 real sweeps (30 × 5 conditions) → run `tools/analyze.py` on real data → fill the blanks in `documentation.html` and `speech.html` (name, section, guide teacher, date too) → re-print the PDFs from their HTML files.
3. **On the day:** hold the printed speech; keep the report on the table; show the phone app (`SuryaJal` → `http://192.168.4.1`); open the 3D model with `open-3d.bat` if a laptop is allowed.

Older paper charts (1–4) live in `../school-fare/`. Nothing from there is needed for this kit.
