/*
 * ============================================================
 *  SOLAR PANEL FAULT DIAGNOSTIC  --  I-V curve tracer
 * ============================================================
 *  Switches a bank of load resistors across a solar panel, one at a
 *  time, and records voltage + current at each. Those points are the
 *  panel's I-V curve. Nine curve features are computed and fed to a
 *  small decision tree that names the likely fault.
 *
 *  Serial commands (115200 baud)
 *  ----------------------------
 *   h        help
 *   i        configuration and model info
 *   s        one sweep -> one CSV row
 *   l NAME   label following rows   (e.g.  l dust)
 *   a N      N automatic sweeps using the current label
 *   c        capture the current light level as the 100% reference
 *   t        temperature and light only (no relay switching)
 *
 *  Wiring notes that matter
 *  ------------------------
 *  * Power the relay board from a SEPARATE 5 V supply, sharing only
 *    GND with the ESP32. Six coils draw ~400 mA; the ESP32 5 V pin
 *    cannot supply that and the board will brown out on every click.
 *  * INA219 VIN+ from panel +, VIN- to relay COM, relay NO through
 *    the resistor to panel -.
 *  * All relays start OFF, which is the open-circuit point.
 * ============================================================
 */

#include <Wire.h>
#include <Adafruit_INA219.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <Preferences.h>

#include "config.h"
#include "features.h"
#include "model.h"

Adafruit_INA219 ina219(INA219_ADDR);
OneWire oneWire(PIN_ONEWIRE);
DallasTemperature ds18b20(&oneWire);
Preferences prefs;

IvPoint pts[NUM_LOADS + 1];      // [0] = open circuit, [1..N] = loads
float   feat[FEATURE_COUNT];
float   g_ldrRef = 0.0f;         // light reading treated as 100%
float   g_tempC  = NAN;          // context of the last sweep
int     g_ldrRaw = 0;
char    g_label[24] = "unlabeled";
bool    g_inaOk = false;

// ------------------------------------------------------------
//  Relay control
// ------------------------------------------------------------
static inline void relayWrite(uint8_t idx, bool on) {
  bool level = RELAY_ACTIVE_LOW ? !on : on;   // active-low module: ON = LOW
  digitalWrite(RELAY_PINS[idx], level ? HIGH : LOW);
}

void allRelaysOff() {
  for (uint8_t k = 0; k < NUM_LOADS; k++) relayWrite(k, false);
}

// idx = -1 means open circuit (all relays off)
void selectLoad(int idx) {
  for (uint8_t k = 0; k < NUM_LOADS; k++) relayWrite(k, (int)k == idx);
}

// ------------------------------------------------------------
//  Sensors
// ------------------------------------------------------------
float medianOf(float* a, int n) {
  for (int i = 1; i < n; i++) {
    float key = a[i];
    int j = i - 1;
    while (j >= 0 && a[j] > key) { a[j + 1] = a[j]; j--; }
    a[j + 1] = key;
  }
  if (n % 2 == 1) return a[n / 2];
  return 0.5f * (a[n / 2 - 1] + a[n / 2]);
}

// Median of several samples, so one stray reading cannot poison a point.
void readVI(float& vOut, float& iOut) {
  float vs[SAMPLES_PER_LOAD], is[SAMPLES_PER_LOAD];
  for (int s = 0; s < SAMPLES_PER_LOAD; s++) {
    vs[s] = ina219.getBusVoltage_V();
    is[s] = ina219.getCurrent_mA() / 1000.0f;
    delay(SAMPLE_GAP_MS);
  }
  vOut = medianOf(vs, SAMPLES_PER_LOAD);
  iOut = medianOf(is, SAMPLES_PER_LOAD);
  if (iOut < 0.0f && iOut > -0.05f) iOut = 0.0f;   // sensor noise at Voc
}

int readLdrAveraged() {
  long acc = 0;
  for (int k = 0; k < 10; k++) { acc += analogRead(PIN_LDR); delay(3); }
  return (int)(acc / 10);
}

float readPanelTemp() {
  ds18b20.requestTemperatures();
  float t = ds18b20.getTempCByIndex(0);
  if (t < -50.0f || t > 120.0f) return NAN;   // absent or not wired
  return t;
}

float lightNormalised(int raw) {
  if (g_ldrRef <= 1.0f) return 1.0f;
  return (float)raw / g_ldrRef;
}

// ------------------------------------------------------------
//  Sweep
// ------------------------------------------------------------
void sweep() {
  g_tempC  = readPanelTemp();
  g_ldrRaw = readLdrAveraged();

  selectLoad(-1);                 // open circuit
  delay(RELAY_SETTLE_MS);
  readVI(pts[0].v, pts[0].i);

  for (uint8_t k = 0; k < NUM_LOADS; k++) {
    selectLoad((int)k);
    delay(RELAY_SETTLE_MS);
    readVI(pts[k + 1].v, pts[k + 1].i);
  }
  allRelaysOff();

  compute_features(pts, NUM_LOADS + 1, g_tempC, lightNormalised(g_ldrRaw), feat);
}

// ------------------------------------------------------------
//  Output
// ------------------------------------------------------------
void printHeader() {
  Serial.print(F("timestamp_ms,label,voc,isc,pmax_norm,ff,rs_norm,rsh_norm,"));
  Serial.print(F("step_ratio,temp_c,light_norm,pred,pred_conf"));
  for (int k = 0; k <= NUM_LOADS; k++) Serial.printf(",v%d,i%d", k, k);
  Serial.println();
}

void printRow() {
  float conf = 0.0f;
  int8_t pred = model_predict(feat, &conf);

  // Column order MUST match printHeader() above.
  Serial.printf("%lu,%s,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.2f,%.4f,%s,%.3f",
                (unsigned long)millis(), g_label,
                feat[F_VOC], feat[F_ISC], feat[F_PMAX_NORM], feat[F_FF],
                feat[F_RS_NORM], feat[F_RSH_NORM], feat[F_STEP],
                feat[F_TEMP], feat[F_LIGHT],
                model_class_name(pred), conf);

  // six decimals: the resistance features are differences of nearby
  // points, so coarse rounding here shows up as error later
  for (int k = 0; k <= NUM_LOADS; k++)
    Serial.printf(",%.6f,%.6f", pts[k].v, pts[k].i);
  Serial.println();
}

// ------------------------------------------------------------
//  Info commands
// ------------------------------------------------------------
void printHelp() {
  Serial.println(F("# ---- solar panel I-V diagnostic ----"));
  Serial.println(F("# h        this help"));
  Serial.println(F("# i        configuration and model info"));
  Serial.println(F("# s        single sweep -> one CSV row"));
  Serial.println(F("# l NAME   set label (clean / dust / shade / heat / series)"));
  Serial.println(F("# a N      N automatic sweeps"));
  Serial.println(F("# c        capture light reference (do this on clear sun)"));
  Serial.println(F("# t        temperature + light only"));
}

void printInfo() {
  Serial.println(F("# ---- configuration ----"));
  Serial.printf("# firmware      : %s\n", FW_VERSION);
  Serial.printf("# current sensor: %s\n", g_inaOk ? "INA219 OK" : "NOT DETECTED");
  Serial.printf("# loads         : %d\n", NUM_LOADS);
  for (uint8_t k = 0; k < NUM_LOADS; k++)
    Serial.printf("#   relay pin %2d -> %.1f ohm\n", RELAY_PINS[k], LOAD_OHMS[k]);
  Serial.printf("# relay logic   : %s\n", RELAY_ACTIVE_LOW ? "active LOW" : "active HIGH");
  Serial.printf("# settle        : %d ms\n", RELAY_SETTLE_MS);
  Serial.printf("# label         : %s\n", g_label);
  Serial.printf("# light ref     : %.0f (%s)\n", g_ldrRef,
                g_ldrRef <= 1.0f ? "not set -- run 'c'" : "set");
  Serial.printf("# model classes : %d\n", MODEL_NUM_CLASSES);
  if (MODEL_NUM_CLASSES > 0) {
    Serial.print(F("# class names   :"));
    for (int8_t c = 0; c < MODEL_NUM_CLASSES; c++)
      Serial.printf(" %s", model_class_name(c));
    Serial.println();
  } else {
    Serial.println(F("# no model yet -- run tools/analyze.py, then re-flash"));
  }
  Serial.println(F("# ---- end ----"));
}

void captureLightRef() {
  int raw = readLdrAveraged();
  g_ldrRef = (float)raw;
  prefs.begin("solar", false);
  prefs.putFloat("ldrref", g_ldrRef);
  prefs.end();
  Serial.printf("# light reference set to %.0f\n", g_ldrRef);
  if (raw < 200) Serial.println(F("# WARNING: very low light -- are you in shade?"));
}

void printTempLight() {
  Serial.printf("# temp=%.2f C  light=%d  ref=%.0f\n",
                readPanelTemp(), readLdrAveraged(), g_ldrRef);
}

// A sweep without a working current sensor produces plausible-looking
// zeros, which is worse than no data at all. Refuse instead.
bool sensorReady() {
  if (g_inaOk) return true;
  Serial.println(F("# INA219 not detected -- fix SDA/SCL/power before sweeping"));
  return false;
}

// ------------------------------------------------------------
//  Serial command handling
// ------------------------------------------------------------
void handleLine(String line) {
  line.trim();
  if (line.length() == 0) return;

  switch (line[0]) {
    case 'h': case 'H': case '?':
      printHelp();
      break;

    case 'i': case 'I':
      printInfo();
      break;

    case 's': case 'S':
      if (sensorReady()) { sweep(); printRow(); }
      break;

    case 'l': case 'L': {
      String arg = line.substring(1);
      arg.trim();
      if (arg.length()) {
        arg.toCharArray(g_label, sizeof(g_label));
        Serial.printf("# label = %s\n", g_label);
      } else {
        Serial.printf("# label is currently %s\n", g_label);
      }
      break;
    }

    case 'a': case 'A': {
      if (!sensorReady()) break;
      String arg = line.substring(1);
      arg.trim();
      int n = arg.length() ? arg.toInt() : 10;
      n = constrain(n, 1, 300);
      Serial.printf("# starting %d sweeps, label=%s\n", n, g_label);
      for (int k = 0; k < n; k++) {
        sweep();
        printRow();
        if (k + 1 < n) delay(AUTO_GAP_MS);
      }
      Serial.println(F("# done"));
      break;
    }

    case 'c': case 'C':
      captureLightRef();
      break;

    case 't': case 'T':
      printTempLight();
      break;

    default:
      Serial.printf("# unknown command '%c' -- send 'h'\n", line[0]);
      break;
  }
}

// ------------------------------------------------------------
//  Arduino entry points
// ------------------------------------------------------------
void setup() {
  // Drive every relay OFF *before* making the pin an output, so nothing
  // clicks on at power-up.
  for (uint8_t k = 0; k < NUM_LOADS; k++) {
    relayWrite(k, false);
    pinMode(RELAY_PINS[k], OUTPUT);
  }

  Serial.begin(115200);
  delay(300);

  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  g_inaOk = ina219.begin();
  if (g_inaOk) ina219.setCalibration_32V_2A();

  ds18b20.begin();

  prefs.begin("solar", true);
  g_ldrRef = prefs.getFloat("ldrref", 0.0f);
  prefs.end();

  Serial.println(F("# solar panel I-V diagnostic"));
  Serial.printf("# %d loads, firmware %s\n", NUM_LOADS, FW_VERSION);
  if (!g_inaOk)
    Serial.println(F("# FATAL: INA219 not found at 0x40. Check SDA/SCL and power."));
  if (ds18b20.getDeviceCount() == 0)
    Serial.println(F("# WARNING: no DS18B20 found; temperature will read -999"));

  printInfo();
  printHeader();
}

void loop() {
  static String buf = "";
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\n' || c == '\r') {
      if (buf.length()) { handleLine(buf); buf = ""; }
    } else if (buf.length() < 120) {
      buf += c;
    }
  }
}
