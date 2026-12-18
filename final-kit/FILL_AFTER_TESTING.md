# Fill after testing — one list for every blank

Rule: **leave a blank rather than guess.** Until a box is filled with a real reading, call its value a *design value* or a *simulated value*. Write the date next to each measured number.

> Build day steps live in `BENCH_PLAN.md`. This page is only for readings and blanks.

## A. Meter checks (before first power-up)

- [ ] Each roof panel Voc: ______ V (×4)
- [ ] Whole array Voc (parallel): ______ V — must be 6–7 V, never above 8 V
- [ ] Whole array Isc with 3.3 Ω load: ______ A
- [ ] Boost output with nothing connected: ______ V — set to 5.00 V
- [ ] Actual resistor values (Ω): 3.3→____ 4.7→____ 5.6→____ 10→____ 15→____ 22→____ (5.6 Ω substitutes the planned 6.8 Ω)
- [ ] "Bad joint" prop (2.2 Ω) actual: ______ Ω
- [ ] Charge-cut relay: ESP32 unplugged → TP4056 IN+ = ______ V (must be ≈ 6 V)
- [ ] Charge-cut relay: during scan → charger LED goes dark? Y / N
- [ ] Battery full: ______ V · after demo: ______ V
- [ ] 18650 gets warm while charging? Y / N (if Y, stop)

## B. Sensor calibration

- [ ] Soil AO raw — dry soil: ______ (0–4095)
- [ ] Soil AO raw — wet soil: ______
- [ ] Soil % shown — dry: ______ % · wet: ______ %
- [ ] Pump turns ON at: ______ % · turns OFF at: ______ %
- [ ] DS18B20 room temperature: ______ °C · panel under lamp (clean): ______ °C
- [ ] LDR raw under lamp (reference `c`): ______
- [ ] Battery sense: multimeter ______ V ↔ serial/display ______ V (20k/10k → pin sees 1/3 of cell V; confirm sketch factor ≈ 3)

## C. Real data (the main test)

- [ ] 5 conditions × 30 sweeps = 150 rows saved (`data/solar_data.csv`)
- [ ] Optional: repeat on 3 different days (450 rows)
- [ ] `tools/analyze.py` run on real data
- [ ] Accuracy — single threshold: ______ %
- [ ] Accuracy — hand-written rules: ______ %
- [ ] Accuracy — decision tree (model): ______ %
- [ ] Best method: __________________
- [ ] Confusion matrix filled (report §11)
- [ ] Class summary filled (report §10.2): Voc, Isc, Pmax, FF, Rs, Rsh, temp, light, predicted
- [ ] Real P–V curves plotted (Chart 3 in report, or `figures/…png` pasted)
- [ ] Model flashed with real `model.h` (not the placeholder)

## D. Demo numbers

- [ ] Pmax clean: ______ W → Pmax dusty: ______ W (before wipe)
- [ ] Wipes needed to clear the dust layer: ______ passes
- [ ] After wipe, scan says: ______________ (expect clean)
- [ ] Shade scan → wiper moved? Y / N (expect N)
- [ ] Heat scan → wiper moved? Y / N (expect N)
- [ ] Bad-joint scan → wiper moved? Y / N (expect N)
- [ ] Wiper parks off the glass? Y / N

## E. Blanks inside the files

- [ ] `speech.html` — name, guide teacher, opener blank, "results sheet to fill", demo numbers (phone app + 26 Q&A are updated)
- [ ] `documentation.html` — cover meta (name, class, section, guide, date; school is already filled)
- [ ] `documentation.html` §8 — measured values column
- [ ] `documentation.html` §10.1 calibration table
- [ ] `documentation.html` §10.2 class summary
- [ ] `documentation.html` §10.3 fault log
- [ ] `documentation.html` §10.4 watering & wiper test log
- [ ] `documentation.html` §11 analysis table + confusion matrix
- [ ] `documentation.html` acknowledgement — guide teacher name
- [ ] `documentation.html` declaration — signatures and date
- [ ] `blueprint.html` §07 blank results sheet
- [ ] `BENCH_PLAN.md` — tick the steps actually finished
- [ ] Re-print `documentation.pdf`, `speech.pdf`, `blueprint.pdf` after filling

## F. Remaining — not fitted or not measured yet (18 Dec 2026)

Already done on the bench (see report §10.0): boost 5.00 V · INA219 OK · firmware v1.2 flashed · relay dance ch 1–8 · servo wiper on USB · virtual pump ch 8 · Wi-Fi AP + phone app · WHAT'S WRONG? self-check · simulated temperature · synthetic pipeline (SIMULATED only, `model classes: 0`).

- [ ] DS18B20 probe on D4 + 4.7 kΩ pull-up (auto-detected within 5 s; real temp wins over the slider)
- [ ] Battery divider 20k/10k on D39, checked against a multimeter
- [ ] Soil probe on D35 (home: jumper; school: FC-28 module) and dry/wet calibration
- [ ] 1000 µF capacitor across 5 V/GND — fixes servo on battery alone (works on USB now)
- [ ] Charge-cut relay wired COM → NC (school ch 7)
- [ ] Real pump on ch 8 at school
- [ ] Servo mounted on the roof ridge, arm parks off the glass (foam blade still to fit)
- [ ] School 4-panel array V<sub>oc</sub>/I<sub>sc</sub> in direct sun
- [ ] Light reference re-captured in clear sun with a clean panel (`c` or Capture light ref)
- [ ] 150 real sweeps → `tools/analyze.py` on real data → real `model.h` flashed

## G. Final honesty check

- [ ] Every number said aloud in the demo is either measured (with date) or said as "design/simulated value"
- [ ] Limitations are stated in the speech (scale model, 6 points, ±1 % uncalibrated, no STC)
- [ ] If the rules beat the model, that is reported, not hidden
- [ ] The 3D model is described as a teaching simulation, not a measurement
- [ ] Names, guide teacher and date are filled before printing
