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
static const float   LOAD_OHMS[NUM_LOADS]  = { 3.3f, 4.7f, 6.8f, 10.0f, 15.0f, 22.0f };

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

#define FW_VERSION "1.0"

#if NUM_LOADS < 3 || NUM_LOADS > 10
#error "NUM_LOADS must be between 3 and 10 (features.h stores up to 10 points)"
#endif
