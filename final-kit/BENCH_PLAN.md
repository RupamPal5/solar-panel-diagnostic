# Bench plan — the day the parts arrive

Keep this open while you work. Tick each line as you finish it. If something is not done, leave it unticked — we do not tick boxes for luck.

**Safety first:** power off and unplug the USB before changing any wire. Set the boost to **5.00 V** before it touches the ESP32. Never short the 18650 cell; stop if it gets warm. Keep water at the tray end, away from the board.

---

## 1. Bring it to the table

### From school / already built
- [ ] House model with 4 roof mini panels (wired in **parallel**, not series)
- [ ] TP4056 charger board + 18650 cell in its holder (cell charged)
- [ ] Old Songle relay (1 channel) + mini submersible pump + glass jar + tube + drip tray
- [ ] Soil moisture module + 2-prong probe + dry and wet soil cups
- [ ] Desk lamp (our "sun"), extension board
- [ ] House LED + its resistor (keep as it is)

### New parts (from the buy list, ≈ ₹1,805)
- [ ] ESP32 DevKit V1 (30-pin)
- [ ] INA219 (GY-219, 0x40)
- [ ] 6-channel 5 V relay module (opto-isolated)
- [ ] 5 W load resistors ×6: **3.3, 4.7, 5.6, 10, 15, 22 Ω (5.6 substituted for 6.8)**
- [ ] 1-channel relay (charge-cut, needs **NC** contact)
- [ ] 5 V 2 A boost module (MT3608 type)
- [ ] Servo SG90 or MG90S + foam/felt strip
- [ ] DS18B20 (TO-92 or waterproof probe)
- [ ] LDR module (or GL5528 LDR + 10 kΩ resistor)
- [ ] 1000 µF capacitor, 1N4007 diodes ×2, SS14 diodes ×4
- [ ] 2.2 Ω 5 W resistor + clips ("bad joint" prop)
- [ ] 20 kΩ + 10 kΩ resistors (battery divider), 4.7 kΩ pull-up
- [ ] Optional: LCD 16×2 with I²C backpack (0x27), buzzer
- [ ] Breadboard / perfboard + jumper wires

### Tools and backup box
- [ ] Multimeter (the most important tool today)
- [ ] pyserial for live capture: `py -3.12 -m pip install pyserial`
- [ ] Soldering iron, solder, wire cutters/strippers, small screwdriver
- [ ] Tape (electrical + double-sided), hot glue gun, scissors
- [ ] USB **data** cable for the ESP32 + laptop with Arduino IDE / arduino-cli
- [ ] Cloth, pencil, marker, extra jumpers
- [ ] No meter or iron? Use the no-borrow plan in `shop-list.html`: pre-soldered headers, 1N5819 through-hole diodes, screw terminal blocks, shop-set 5.00 V boost

### Demo props (keep in a small box)
- [ ] Talcum or chalk powder (2–4 g) + small sieve
- [ ] Black card (shade)
- [ ] Hairdryer (heat — back of panel only, never above 80 °C)
- [ ] 2.2 Ω "bad joint" clip box
- [ ] Water bottle for the jar, cloth for spills

---

## 2. Assemble in this order

Follow `blueprint.html` §05 for the full detail. After each step, check before moving on.

- [ ] **1. Array check:** measure each roof panel and the whole array. All four must be parallel: array Voc **6–7 V**, never above 8 V. Fit one SS14 diode per panel (band toward array +).
- [ ] **2. Charge-cut relay:** test bus (from INA219 VIN−) → **COM**; **NC** → TP4056 IN+; IN → IO17; VCC → 5 V rail. With the relay resting, charger is ON.
- [ ] **3. 5 V boost:** battery + → switch → boost IN. Power up with nothing else connected and set output to **5.00 V**. Add 1000 µF across 5 V and GND.
- [ ] **4. INA219 in the + line:** array + → VIN+; VIN− → test bus (to charge-cut COM and load-bank COM bus). Wire VCC/GND to 3V3/GND; SDA → IO21, SCL → IO22.
- [ ] **5. Load bank:** test bus → all six relay COM; each NO → its 5 W resistor → panel − (GND). Pins: IO13, 14, 25, 26, 27, 32. One relay ON at a time. Coil VCC → 5 V rail.
- [ ] **6. Sensors:** soil AO → IO35 (module VCC **3V3 only**); LDR module AO → IO34 (3V3); DS18B20 DQ → IO4 + 4.7 kΩ pull-up to 3V3; battery divider 18650+ → 20 kΩ → IO39 → 10 kΩ → GND.
- [ ] **7. Pump relay:** remove old moisture-DO → relay wire. Relay IN → IO16. COM → 5 V rail; NO → pump +; pump − → GND. Add 1N4007 across the pump (band to +).
- [ ] **8. Wiper:** servo on the roof ridge, foam strip across the panels. Signal → IO18, V+ → 5 V rail, GND. Tune the park pose so the blade rests **off the glass** (about 140° on a typical SG90 — check physically, not by the number).
- [ ] **9. Wiring tidy-up:** check all grounds join one bus (panel −, TP4056 IN−/OUT−, boost, ESP32, relay modules, sensors). The cell negative goes to TP4056 **B−** only (the protection MOSFET sits between B− and ground). Keep water away from the board.

---

## 3. Flash the code

What exists today is the **solar sweep firmware** in `../firmware/solar_diagnostic/`. Its pins already match our wiring: relay pins 13, 14, 25, 26, 27, 32; SDA 21; SCL 22; DS18B20 on 4; LDR on 34.

- [ ] Open Arduino IDE → Boards Manager → install **esp32** → select **ESP32 Dev Module**.
- [ ] Library Manager → install **Adafruit INA219**, **OneWire**, **DallasTemperature**.
- [ ] Open `../firmware/solar_diagnostic/solar_diagnostic.ino` and check `config.h`: `NUM_LOADS 6`, `RELAY_PINS {13,14,25,26,27,32}`, `LOAD_OHMS {3.3,4.7,5.6,10,15,22}`, `RELAY_ACTIVE_LOW 1`.
- [ ] Upload. Or with the command line:

```bash
arduino-cli compile --fqbn esp32:esp32:esp32 ../firmware/solar_diagnostic
arduino-cli board list
arduino-cli upload --fqbn esp32:esp32:esp32 -p COM5 ../firmware/solar_diagnostic
```

- [ ] Open Serial Monitor at **115200**. Send `i` → it should list 6 loads and detect the INA219. Send `t` → temperature and light only.
- [ ] **Still to merge (not in this sketch yet):** the soil → pump loop, the charge-cut relay on IO17, and the servo wiper on IO18. The flow to add is in `blueprint.html` §07. Do not claim those work from the current firmware until the merged sketch is flashed and tested.

---

## 4. Power-up checks (before any data)

- [ ] Boost output = **5.00 V** (nothing else connected)
- [ ] Array Voc = **6–7 V** (parallel); never above 8 V
- [ ] ESP32 unplugged → TP4056 IN+ reads ≈ 6 V (charge-cut NC closed)
- [ ] INA219 found: serial `i`
- [ ] Every load relay clicks one at a time on serial `s` (watch which LED lights)
- [ ] DS18B20 reads room temperature; warms when touched
- [ ] LDR reading rises when the lamp is on / hand covers it
- [ ] Soil AO changes between dry and wet soil; module on 3V3 only
- [ ] Battery sense: with the 20k/10k divider the pin sees one third of the cell voltage (4.2 V → 1.4 V), so compare the multimeter reading with the serial/display value and confirm the sketch scales it by ≈ 3
- [ ] Pump relay clicks; pump runs in water (pump pauses during a scan in the combined sketch)
- [ ] Servo sweeps through its park pose without hitting the roof (once servo code is merged)

---

## 5. Test order with the physical model

1. **Serial command `c`** with a clean panel under the lamp → stores the 100 % light reference.
2. **Clean scan** → write clean Pmax in the blanks.
3. **Dust** (2–4 g sieve) → scan → expect DUST → wiper 2 passes (once servo code is merged) → scan again → expect CLEAN. Note Pmax before and after.
4. **Shade** (card on one panel) → scan → expect SHADE → **no wipe**.
5. **Heat** (hairdryer on the back, 70–75 °C) → scan → expect HEAT → **no wipe** → let cool.
6. **Bad joint** (2.2 Ω clip in series) → scan → expect BAD JOINT → **no wipe**.
7. **Water loop** → dry soil → pump ON; wet soil → pump OFF (once soil loop is merged).
8. **Collect data:** 30 sweeps per condition = 150 rows. Close Arduino Serial Monitor first — only one program can hold the COM port. From the repository root run `py -3.12 tools/capture.py --port COM5 --out data/solar_data.csv`, then type the commands in that capture window: `l dust` to label the next sweeps and `a 30` to run 30 automatic sweeps. Sweep rows are written straight to the CSV.

Write every reading into `FILL_AFTER_TESTING.md` and the blank tables in `documentation.html` and `blueprint.html`.

---

## 6. Quick fixes

| Symptom | Likely cause / fix |
|---|---|
| `FATAL: INA219 not found` | SDA/SCL swapped, or no 3V3. Check 21/22 and power. |
| Every current is 0 | Relay never closes → check `RELAY_ACTIVE_LOW`, relay coil 5 V rail, common ground. |
| ESP32 reboots when a relay clicks | Coil power taken from ESP32 instead of 5 V rail; or 5 V rail sagging / 1000 µF missing. |
| Voc reads ~0 | INA219 is not in the + leg, or panel reversed. |
| Readings jump ±20 % | Loose breadboard contact in the load path → solder or screw resistor legs. |
| All relays click at once | Wrong pin map or active-LOW setting; check `config.h`. |
| `temp=nan` | DS18B20 4.7 kΩ pull-up missing, or DQ not on IO4. |
| Curves look the same for every condition | The fault prop is not actually changing the panel; check the card / powder / clip. |
| Serial monitor empty | Wrong COM port or baud (115200); press EN on the ESP32. |
| Charge LED stays on during a scan | Charge-cut relay not wired NC/COM correctly, or IO17 not driven (merged sketch). |

---

## 7. Demo-day box

- [ ] Model, lamp, jar with water, dry + wet soil cups, drip tray
- [ ] Dust + sieve, black card, hairdryer, 2.2 Ω clip box, cloth
- [ ] Laptop + USB cable, `open-3d.bat` tested, printed report + speech
- [ ] Pencil to fill the last blanks on the spot
- [ ] Charge the 18650 the night before; carry a spare cell if you have one
