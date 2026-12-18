# Surya-Jal — next steps from your 17 Dec photos

Guides for the rest of the kit: `../final-kit/README.md` · `../final-kit/BENCH_PLAN.md` · `../final-kit/your-parts.html`

## What your photos show (17 Dec, 01:08 – 01:26)

- **Done — Part 1:** 18650 cell in its holder → MT3608 boost → ESP32 on the breadboard.
- **On the breadboard:** ESP32 + INA219 module.
- **Half done:** the small solar panel (14 × 8 cm) is still on the old "SOLAR CHARGER" cardboard with the old blue board. A yellow wire runs to the breadboard / INA219.
- **Not wired yet:** 8-channel relay board + 6 load resistors, DS18B20, battery divider, LDR, soil probe, SG90 servo, charge-cut and pump channels.
- **Code:** the solar sweep sketch is ready (`../firmware/solar_diagnostic/`). The merged sketch (soil → pump, wiper, charge cut, battery sense) is **not written yet**.

**Rule:** one stage at a time. Do not start the next stage until the check in this one passes. Tick a box only when you see the check yourself.

---

## Stage 1 — 5.00 V check (do this first)

- [ ] Cell in the holder. Meter on **DCV 20**: red probe on holder **+** lead, black on **−** lead. Write: ______ V (4.1–4.2 V = full; below 3.5 V, charge the cell).
- [ ] Take the boost **OUT** wires out of the breadboard.
- [ ] Red probe on boost **OUT+**, black on **OUT−**. Turn the blue pot slowly until the meter shows **5.00 V**.
- [ ] Check the battery side: holder **+** → boost **IN+**, holder **−** → boost **IN−**.
- [ ] Wire back: boost **OUT+ → ESP32 VIN**; boost **OUT− → GND**.
- [ ] 1000 µF capacitor across 5 V and GND: long leg to 5 V, white stripe to GND.
- [ ] Re-check: with the ESP32 connected, boost OUT still reads 5.00 V ± 0.1 V.

Never connect the boost output to the ESP32 before it is set to 5.00 V.

## Stage 2 — ESP32 on the laptop: "INA219 OK"

INA219 header (board prints VCC GND SCL SDA):

- [ ] **VCC → 3V3**
- [ ] **GND → GND**
- [ ] **SDA → D21** (IO21)
- [ ] **SCL → D22** (IO22)
- [ ] The 6-pin header and the green terminal are **soldered**, not just pushed in.
- [ ] Unplug the boost OUT+ wire from VIN while flashing (USB gives the ESP32 its own 5 V).
- [ ] Plug a **USB-C data cable**. A new COM port must appear.
- [ ] Arduino IDE → Board: **ESP32 Dev Module** → open `../firmware/solar_diagnostic/solar_diagnostic.ino` → Upload.
- [ ] Serial Monitor at **115200**. You must see:
  - `# solar panel I-V diagnostic`
  - `# current sensor: INA219 OK`
  - `# loads: 6`
- [ ] If you see `FATAL: INA219 not found`: swap SDA/SCL first, then check 3V3/GND, then the solder joints.
- [ ] Unplug USB, reconnect boost OUT+ to VIN.

The `no DS18B20 found` warning is normal now — the temperature probe comes in Stage 5.

## Stage 3 — Solar panel → diode → INA219

- [ ] Cell out of the holder. Cover the panel with a card or cloth.
- [ ] Free the panel from the **old blue board**: cut one wire at a time near the board, keep 5–6 cm on the panel side, tape every cut end. Do not pull on the panel pads. The old board is not used any more.
- [ ] Meter check across the two panel wires under a lamp (DCV 20): Voc = ______ V (old 14 × 8 cm panel, about 5–6 V expected — write what you measure).
- [ ] Optional Isc: red probe in **10A** jack, dial **DC 10A**, touch the two panel wires for **1–2 seconds only**: ______ A. Put the red probe back in VΩmA.
- [ ] Panel **+** → **1N4007 diode**, **silver band side → INA219 VIN+** (green screw terminal).
- [ ] INA219 **VIN−** → **TEST BUS +** wire (this wire goes to relay COM in Stage 4). Tape the free end for now.
- [ ] Panel **−** → **GND** (same ground as ESP32 GND and boost OUT−).
- [ ] Do **not** connect panel − to VIN−. Do **not** connect VIN− to GND.
- [ ] Check: panel under the lamp, ESP32 on → Serial `i` still shows INA219 OK.

The yellow wire from the panel must go **only** to the INA219 green terminal (through the diode), never to an ESP32 pin.

## Stage 4 — Relay board + load bank (the real I–V sweep)

Relay module HW-281 (8 channels):

- [ ] Remove the yellow jumper between **VCC and JD-VCC**.
- [ ] Relay **VCC → ESP32 3V3**; **JD-VCC → 5 V rail** (boost OUT+); **GND → GND**.
- [ ] All grounds join one bus: ESP32 GND, boost OUT−, relay GND, panel −.
- [ ] Signal wires: **IN1→D13, IN2→D14, IN3→D25, IN4→D26, IN5→D27, IN6→D32, IN7→D17, IN8→D16**.
- [ ] Test one relay first: touch **IN1 to GND** with a jumper → relay 1 clicks; IN1 to 3V3 → it releases.
- [ ] Measure each 5 W resistor (meter Ω 200): 3.9, 4.7, 5.6, 10, 15, 22 Ω. Write what each reads: ______.
- [ ] On every channel use **COM** (middle screw) and **NO** (not NC). Leave NC empty.
- [ ] **TEST BUS + → COM of channels 1–6** (a small wire loop across the six COM screws is fine).
- [ ] **NO → resistor → GND**: ch1 → 3.9 Ω, ch2 → 4.7 Ω, ch3 → 5.6 Ω, ch4 → 10 Ω, ch5 → 15 Ω, ch6 → 22 Ω.
- [ ] Screw the resistor legs into the green terminals; keep wires short. No loose resistor legs in breadboard holes for this high-current path.
- [ ] Check: panel under the lamp, Serial `s` → relays click 1→6 in order, one CSV line prints with `v0,i0 … v6,i6`. `v0` (all relays off) should be near Voc.

With the old small panel, 3.9–5.6 Ω collapse the voltage to near zero. That is expected. The school's 4 roof panels are the main panel for the full curve.

## Stage 5 — Sensors, servo, charge-cut, pump

- [ ] **DS18B20:** red → 3V3, black → GND, yellow → **D4**. 4.7 kΩ resistor from D4 to 3V3 (pull-up). Serial `t` shows a room temperature (about 20–30 °C) instead of nan.
- [ ] **Battery divider:** cell + → 20 kΩ → **D39 (VN)** → 10 kΩ → GND.
- [ ] **LDR** (if bought): 3V3 → LDR → **D34** → 10 kΩ → GND.
- [ ] **Soil probe** (school FC-28 board): VCC → **3V3** (never 5 V), GND → GND, **AO → D35**, DO left open.
- [ ] **SG90 wiper:** brown → GND, red → 5 V rail, orange → **D18**.
- [ ] **ch7 charge-cut:** TEST BUS + → COM; **NC** → charger board solar-input + (HW-373 at school); charger input − → GND.
- [ ] **ch8 pump:** COM → 5 V rail; NO → pump +; pump − → GND; 1N4007 across the pump (band to +). At home leave the screws empty — the click + LED is the "virtual pump".
- [ ] Check each sensor with the matching serial command. These extra parts are driven only after Stage 6.

## Stage 6 — Combined sketch (not written yet)

The current sketch does only the solar sweep (6 loads + INA219 + DS18B20 + LDR). It does **not** yet read soil (D35), run the pump (D16), cut charge (D17), move the wiper (D18) or read the battery (D39). Ask for the merged sketch when Stages 1–5 are wired. Do not tell the judges those parts work until the merged sketch is flashed and tested.

---

## If something goes wrong

| What you see | What to do |
|---|---|
| Serial: `FATAL: INA219 not found` | Swap SDA/SCL; check 3V3 and GND; check solder joints |
| No new COM port when USB-C is plugged in | Try another USB-C **data** cable; try another port; the board may need the CH340 driver |
| Upload fails / "Connecting..." | Hold the **BOOT** button while it says Connecting, release after it starts; press **EN** once |
| All currents are 0 during `s` | Check JD-VCC = 5 V, VCC = 3V3, common GND, jumper VCC–JD-VCC removed, IN1 on D13, COM + NO (not NC), resistor to GND |
| ESP32 reboots when a relay clicks | Relay coils must be on the 5 V rail (JD-VCC), not the ESP32 3V3 pin; add the 1000 µF cap |
| Temperature shows nan | DS18B20 not wired, or no 4.7 kΩ pull-up on D4; yellow = data |
| Relay clicks but current stays 0 | TEST BUS + not on COM, or the resistor is not returning to GND |
| Panel voltage reads 0 | Panel wires reversed at the diode, or not under light, or VIN+ / VIN− mismatch |

## If the fair is very close

1. Stages 1–4 give a real live I–V sweep on the laptop — that is the core proof.
2. Before the relay bank is finished, connect one 22 Ω resistor from VIN− to GND and run `s`: the row shows the panel's real voltage and current (one loaded point, not a full curve — say so honestly).
3. The finished things carry the full story: `../final-kit/blueprint-3d.html` (all 5 faults, scan, wiper, pump — call it a teaching simulation), the report, the speech, the 2D blueprint.
