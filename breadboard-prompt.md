# Prompt — fake HTML breadboard map (for another AI)

Paste this whole prompt to the AI that should build the HTML file.

---

You are building ONE self-contained HTML file: a top-down "fake breadboard" wiring diagram for a school project called Surya-Jal (home bench, 17 Dec 2026). It must show ONLY the wire-colour connections listed below — do NOT invent, add, or infer any connection that is not in this list. Anything marked PENDING or NOT YET is drawn dashed and labelled.

## 1. Breadboard geometry (exact)

- Main grid: 60 rows (numbered 1-60, top to bottom) x 10 columns: A B C D E | centre channel | F G H I J.
  - Left half A-E: each row is one connected 5-hole strip.
  - Right half F-J: each row is one connected 5-hole strip.
  - A-E and F-J are NOT connected (centre channel separates them).
- Left and right power rails (one on each side):
  - Each side has 10 groups of 5 rows x 2 columns ("5x2 x10 on both sides"), with a 4x4 gap between groups.
  - Inside one group, each of the two columns is its own connected 5-hole strip; the two columns are NOT connected to each other; different groups are NOT connected to each other. (Continuity test confirmed a single 5-hole group beeps; columns and groups are separate.)
  - Label groups L1..L10 (left) and R1..R10 (right); label the two columns of each group "inner" and "outer".
- White board, light-grey holes; number rows every 5 rows; letter columns A-J; label rail groups.

## 2. Components on the grid

- ESP32 DevKit V1 (30-pin) straddling the centre channel, USB at top; left pin row in column E, right pin row in column F, e.g. rows 20-34.
  - Left pins top to bottom: 3V3, GND, D15, D2, D4, D16, D17, D5, D18, D19, D21, RX0, TX0, D22, D23
  - Right pins top to bottom: VIN, GND, D13, D12, D14, D27, D26, D25, D33, D32, D35, D34, VN, VP, EN
- INA219 module on the left half below the ESP32 (e.g. rows 42-50), 6-pin header in one column (order top to bottom: Vcc, Gnd, Scl, Sda, Vin-, Vin+), green 2-screw terminal at its top: LOWER screw = Vin+, UPPER screw = Vin-.
- Standalone green 2-screw terminal blocks:
  - Block A near the ESP32 right edge: its 2 pins sit in the ESP32 GND row below VIN = panel- junction.
  - Block B near the INA219 / right side = panel+ splice.
- Relay board, boost, servo, solar panel, diode and load resistors are OFF the breadboard: draw them as small labelled boxes at the page edges with their coloured wires going to the breadboard, or as a legend panel. Keep the breadboard the main view.

## 3. Wire-colour connections (from verified build notes, 17 Dec 2026)

### A. INA219 header to ESP32 (done)
- red: INA219 Vcc -> ESP32 3V3 row (row of the 3V3 pin, left side)
- teal: INA219 Gnd -> ESP32 GND row beside 3V3 (top-left GND row)
- yellow: INA219 Scl -> D22
- orange: INA219 Sda -> D21

### B. Relay signal wires to ESP32 (done)
- white IN1 -> D13
- orange IN2 -> D14
- teal IN3 -> D25
- yellow IN4 -> D26
- brown IN5 -> D27
- red IN6 -> D32
- black IN7 -> D17 (reserved charge-cut)
- blue IN8 -> D16 (reserved pump)

### C. Relay power (done; yellow VCC-JD-VCC jumper removed)
- grey: relay GND -> ESP32 GND row beside 3V3
- blue: relay VCC -> ESP32 3V3 row
- purple: relay JD-VCC -> ESP32 VIN row (5 V)

### D. Boost (done)
- white: boost OUT+ -> ESP32 VIN row (5 V)
- black: boost OUT- -> ESP32 GND row

### E. Servo SG90 (wiper; done)
- orange: servo signal -> D18 (in the real build via a black alligator clip)
- red: servo + -> ESP32 VIN row (5 V)
- brown: servo GND -> ESP32 GND row beside VIN - PENDING MOVE to the GND-bus rail strip (see F)

### F. GND bus (IN PROGRESS - draw dashed, badge PENDING)
- Right rail, outer column, one 5-hole group (the beeping strip) = GND bus.
- GND-bus jumper: from the freed hole in ESP32 GND row beside VIN (where the servo brown wire was) -> GND-bus strip.
- Servo brown wire -> another hole of the same GND-bus strip.
- Mark as pending verification: photo 18:00 shows one grey/teal wire plugged in the right rail near row ~57; column (inner/outer) and its other end are not confirmed.

### G. Solar panel path (panel is off-board: old SOLAR MOBILE CHARGER panel)
- panel red (+) -> lower yellow wire -> Block B (panel+ green terminal) -> blue wire -> black heat-shrink splice -> axial diode RIGHT lead -> diode LEFT lead -> INA219 LOWER screw (Vin+).
  - Diode = 1N4007. Correct orientation: silver band toward INA219 (left lead). Orientation is NOT verified yet - draw the band toward INA219 and label "verify band".
- panel black (-) -> upper yellow wire -> Block A (panel- green terminal near ESP32 right edge, pins in the ESP32 GND row below VIN). Block A is on GND.
- Block A also has red, black and brown wires passing toward the boost/servo area - label "passing, not connected" (do NOT draw them as joined).

### H. TEST BUS+ path (done)
- INA219 UPPER screw (Vin-) -> brown wire (loops under the ESP32, runs left across the board) -> black connector -> blue wire -> black-taped splice left of the relay board -> fans out to the relay COM (middle) screws:
  - K1 COM: short black wire
  - K2 COM: grey wire
  - K3 COM: teal wire
  - K4 COM: teal wire
  - K5 COM: red wire
  - K6 COM: orange wire
  - K7, K8: empty (no wires)

### I. Load bank (in progress)
- Relay right outer screw = NO; middle screw = COM; left outer screw = NC (do not use).
- K1 NO -> 3.3 ohm 5 W resistor (marked 3E3) -> other leg FREE (will go to GND bus). Attached.
- K2 4.7 ohm, K3 5.6 ohm (marked 5E6; bought instead of 6.8), K4 10 ohm, K5 15 ohm, K6 22 ohm -> NOT attached yet (dashed, "not yet").
- GND bus (F) is where the resistor free legs will join.

### J. Reserved pins (no wires yet - label only)
- D4 = DS18B20, D34 = LDR, D35 = soil / fake-soil jumper, D39 = battery divider, D17 = charge-cut relay (ch7 / IN7), D16 = pump relay (ch8 / IN8), D18 = servo wiper.

### K. Off-board, do not draw as breadboard connections
- 18650 holder B+ -> MT3608 IN+; B- -> IN-; boost OUT+ -> ESP32 VIN (white); OUT- -> GND (black). Cell is OUT.
- No power switch exists.
- No pump at home: relay ch8 click + LED is the virtual pump; the real pump connects at school.

## 4. Visual and interaction requirements

- ONE HTML file, inline CSS + SVG (or CSS grid), no external fonts, libs or CDN.
- Top-down view; breadboard large and clear; mobile responsive; printable.
- Wires drawn as smooth coloured curves or orthogonal routes with the wire colour as stroke; each wire has a small label (e.g. "teal: INA219 Gnd -> GND").
- Legend panel listing every wire colour and its two endpoints, grouped A-J.
- Hover/tap a wire: highlight it and show its endpoints in a side panel/tooltip. Hover a row or rail group: highlight the connected strip.
- PENDING / NOT YET items: dashed stroke + "pending" badge.
- Title: "Surya-Jal - Home Bench Breadboard Map (17 Dec 2026)".
- Do NOT draw any wire or connection not in this list. If something is unclear, leave it out and list it under "Unverified / missing" in the page footer.
