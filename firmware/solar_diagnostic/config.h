#pragma once
#include <stdint.h>

// ============================================================
//  CONFIG -- EDIT THIS FILE TO MATCH WHAT YOU ACTUALLY BOUGHT
// ============================================================
//  Second-hand and locally bought parts rarely match a shopping
//  list. This is the only file you should need to change.
// ============================================================

// ---------- Load bank ---------------------------------------
// One relay + one power resistor per entry.
// ORDER DOES NOT MATTER (the firmware sorts by voltage), but
// resistor values should be spread out so you get points across
// the whole curve.
//
// For a 6 V / 5 W panel (Voc ~7 V, Isc ~0.85 A) the useful range
// is roughly 3 ohm .. 30 ohm. Recalculate for your panel:
//     R_at_max_power ~= Vmp / Imp
// and pick values around that, plus some smaller and larger.
#define NUM_LOADS 6

static const uint8_t RELAY_PINS[NUM_LOADS] = { 13, 14, 25, 26, 27, 32 };
// Real parts on the bench (17 Dec 2026):
// 3E3-5W = 3.3 ohm, 4E7-5W = 4.7 ohm, 5E6 = 5.6 ohm (blueprint design
// value 6.8 ohm, substituted with 5.6 ohm), 10E-5W = 10 ohm,
// 15E-5W = 15 ohm, 22E-5W = 22 ohm. (2E2-3W = 2.2 ohm bad-joint prop.)
// School's 4-panel roof array is the main test panel. The old home
// panel is only 14 x 8 cm (~0.5-1 W, Isc likely 0.1-0.2 A): for a
// home curve use higher values (22-100 ohm) or series resistors,
// because 3.3-5.6 ohm collapse its voltage.
static const float   LOAD_OHMS[NUM_LOADS]  = { 3.3f, 4.7f, 5.6f, 10.0f, 15.0f, 22.0f };

// Most cheap relay boards switch ON when the pin goes LOW.
// If your board is the other way round, set this to 0.
#define RELAY_ACTIVE_LOW 1

// Time to let the relay contacts settle and the panel recover
// before trusting a reading. 400 ms is safe for cheap relays.
#define RELAY_SETTLE_MS 400

// ---------- Pins --------------------------------------------
#define PIN_I2C_SDA 21
#define PIN_I2C_SCL 22
#define PIN_ONEWIRE 4    // DS18B20 data
#define PIN_LDR     34   // ADC1 channel, input-only pin (correct for this)

// ---------- INA219 ------------------------------------------
#define INA219_ADDR 0x40
// Calibration preset. "32V_2A" suits a 0.1 ohm shunt and keeps
// you well inside range for a small panel.
#define INA219_CAL_32V_2A 1

// ---------- Sampling ----------------------------------------
// Each electrical reading is the MEDIAN of N samples. Median, not
// average: one stray reading from a bouncing relay contact cannot
// drag the result.
#define SAMPLES_PER_LOAD 3
#define SAMPLE_GAP_MS    25

// Gap between sweeps in auto mode ('a' command)
#define AUTO_GAP_MS 1500

#define FW_VERSION "1.2"

#if NUM_LOADS < 3 || NUM_LOADS > 10
#error "NUM_LOADS must be between 3 and 10 (features.h stores up to 10 points)"
#endif

// ============================================================
//  SURYA-JAL ADDITIONS (wiper, soil/pump, charge-cut, battery)
// ============================================================

// ---------- Servo wiper (SG90 on the roof edge) --------------
#define PIN_SERVO 18
#define SERVO_FREQ_HZ 50
#define SERVO_RES_BITS 16
#define SERVO_PARK_DEG 140      // arm rests off the glass (tune on the real roof)
#define SERVO_WIPE_A_DEG 30     // sweep start
#define SERVO_WIPE_B_DEG 140    // sweep end
#define SERVO_WIPE_PASSES 2
#define SERVO_MOVE_MS 700       // time for one sweep
#define SERVO_SETTLE_MS 300

// ---------- Soil probe + pump (relay ch 8) -------------------
#define PIN_SOIL 35
#define PIN_PUMP 16
#define SOIL_DRY_RAW 2500       // ADC above this = dry  (fake: D35 to 3V3 = 4095)
#define SOIL_WET_RAW 1500       // ADC below this = wet  (fake: D35 to GND = 0)
#define SOIL_READ_MS 500
#define PUMP_ON_DELAY_MS 1500   // dry must last this long before the pump starts

// ---------- Charge-cut relay (relay ch 7) --------------------
#define PIN_CHARGE_CUT 17

// ---------- Battery divider (optional) -----------------------
#define PIN_BATTERY 39
#define BATTERY_DIVIDER 3.0f    // 20k + 10k: pin sees 1/3 of the cell voltage

// ---------- WiFi (SoftAP always on; optional home STA) -------
#define WIFI_AP_SSID  "SuryaJal"
#define WIFI_AP_PASS  "suryajal2026"
#define WIFI_STA_SSID ""        // set to your router SSID to also join LAN
#define WIFI_STA_PASS ""
