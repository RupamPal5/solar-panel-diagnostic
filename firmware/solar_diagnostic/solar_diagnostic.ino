/*
 * ============================================================
 *  SURYA-JAL  --  solar panel fault diagnostic + wiper + waterer
 *                 + offline WiFi phone web app
 * ============================================================
 *  One ESP32 does the whole model:
 *   - sweeps the panel I-V curve with 6 relay-switched resistors
 *   - reads INA219 (V, I), DS18B20 (panel temp), LDR (light)
 *   - names the fault with the decision tree in model.h
 *   - DUST  -> SG90 wiper makes 2 passes, then re-scans
 *   - DRY soil -> relay ch 8 pump ON (home: click + LED = virtual pump)
 *   - cuts the charger (relay ch 7) while a sweep runs
 *   - reads the 18650 voltage through the 20k/10k divider (optional)
 *   - serves a phone web app at http://192.168.4.1 (AP: SuryaJal)
 *
 *  Serial commands (115200 baud)
 *  ----------------------------
 *   h        help
 *   i        configuration and model info
 *   s        one sweep -> one CSV row
 *   x        scan: sweep + verdict; if dust -> wipe + re-sweep
 *   v        wiper test (2 passes, no scan)
 *   r        relay dance (fires ch 1..8 in sequence)
 *   l NAME   label following rows   (e.g.  l dust)
 *   a N      N automatic sweeps using the current label
 *   c        capture the current light level as the 100% reference
 *   t        temperature, light, soil, pump, battery only
 *   d        soil override DRY  (pump ON)   -- fake soil
 *   w        soil override WET  (pump OFF)  -- fake soil
 *   o        soil back to AUTO (real probe on D35)
 *   k 55     fake panel temperature 55 C (used only when no DS18B20)
 *   k off    clear the fake temperature
 *
 *  Wiring notes that matter
 *  ------------------------
 *  * Relay board: remove the VCC-JD-VCC jumper. VCC -> 3V3,
 *    JD-VCC -> 5 V rail, GND -> common GND. All relays are active LOW.
 *  * INA219 VIN+ from panel + (through the 1N4007, band toward INA219),
 *    VIN- -> TEST BUS + -> relay COM ch 1-6; relay NO -> resistor -> GND.
 *  * All relays start OFF, which is the open-circuit point.
 *  * Servo: orange -> D18, red -> 5 V rail, brown -> GND.
 *  * Soil: D35 (fake: D35 to 3V3 = dry, D35 to GND = wet).
 * ============================================================
 */

#include <Wire.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Adafruit_INA219.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <Preferences.h>
#include <stdarg.h>
#include <math.h>
#include <string.h>
#include <stdlib.h>

#include "config.h"
#include "features.h"
#include "model.h"
#include "web_page.h"

Adafruit_INA219 ina219(INA219_ADDR);
OneWire oneWire(PIN_ONEWIRE);
DallasTemperature ds18b20(&oneWire);
Preferences prefs;
WebServer server(80);

struct SweepResult {
  float voc, isc, pmax, ff;
  float v[NUM_LOADS], i[NUM_LOADS];
};

IvPoint pts[NUM_LOADS + 1];      // [0] = open circuit, [1..N] = loads
float   feat[FEATURE_COUNT];
float   g_ldrRef = 0.0f;         // light reading treated as 100%
float   g_tempC  = NAN;          // context of the last sweep
int     g_ldrRaw = 0;
char    g_label[24] = "unlabeled";
bool    g_inaOk = false;

// ---- Surya-Jal state ----
float   g_fakeTemp = NAN;        // app 'Set temperature' / 'k 55'; used only when no DS18B20
uint8_t g_tempSrc = 0;           // 0 = none, 1 = fake, 2 = real (set by readPanelTemp)
unsigned long g_tempScanAt = 0;  // last DS18B20 hot-plug re-scan
bool    g_tempSeen = false;      // first valid reading after boot / plug-in seen
int     g_soilRaw = 0;
int8_t  g_soilMode = 0;          // 0 = auto ADC, 1 = force dry, -1 = force wet
bool    g_pumpOn = false;
unsigned long g_drySince = 0;
bool    g_inSweep = false;
unsigned long g_lastSoilRead = 0;

// ---- WiFi + self-diagnosis state ----
bool    g_hasSweep = false;
SweepResult g_lastSweep = { 0 };
char    g_activeFault[24] = "";  // empty = no simulated fault
char    g_jsonBuf[3584];         // fixed buffer for JSON responses (no heap churn)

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

static inline void pumpWrite(bool on) {
  bool level = RELAY_ACTIVE_LOW ? !on : on;
  digitalWrite(PIN_PUMP, level ? HIGH : LOW);
}

static inline void chargeCutWrite(bool cut) {
  bool level = RELAY_ACTIVE_LOW ? !cut : cut;
  digitalWrite(PIN_CHARGE_CUT, level ? HIGH : LOW);
}

void testRelays() {
  Serial.println(F("# RELAY DANCE start (ch 1..8)"));
  allRelaysOff();
  pumpWrite(false);
  chargeCutWrite(false);
  for (uint8_t k = 0; k < NUM_LOADS; k++) {
    relayWrite(k, true);
    delay(250);
    relayWrite(k, false);
    delay(120);
  }
  chargeCutWrite(true);
  delay(250);
  chargeCutWrite(false);
  delay(120);
  pumpWrite(true);
  delay(250);
  pumpWrite(g_pumpOn);
  Serial.println(F("# RELAY DANCE done"));
}

// ------------------------------------------------------------
//  Servo wiper (SG90, 50 Hz PWM through LEDC -- no extra library)
// ------------------------------------------------------------
static void servoWriteDeg(int deg) {
  if (deg < 0) deg = 0;
  if (deg > 180) deg = 180;
  // SG90: 0 deg = 0.5 ms, 180 deg = 2.5 ms pulse in a 20 ms period
  uint32_t us = 500u + (uint32_t)deg * 2000u / 180u;
  uint32_t duty = (uint32_t)(((uint64_t)us << SERVO_RES_BITS) / 20000u);
#if defined(ESP_ARDUINO_VERSION_MAJOR) && (ESP_ARDUINO_VERSION_MAJOR >= 3)
  ledcWrite(PIN_SERVO, duty);
#else
  ledcWrite(0, duty);
#endif
}

void servoInit() {
#if defined(ESP_ARDUINO_VERSION_MAJOR) && (ESP_ARDUINO_VERSION_MAJOR >= 3)
  ledcAttach(PIN_SERVO, SERVO_FREQ_HZ, SERVO_RES_BITS);
#else
  ledcSetup(0, SERVO_FREQ_HZ, SERVO_RES_BITS);
  ledcAttachPin(PIN_SERVO, 0);
#endif
  servoWriteDeg(SERVO_PARK_DEG);
}

void wipePanel() {
  Serial.println(F("# WIPE start: 2 passes"));
  for (uint8_t p = 0; p < SERVO_WIPE_PASSES; p++) {
    servoWriteDeg(SERVO_WIPE_A_DEG);
    delay(SERVO_MOVE_MS);
    servoWriteDeg(SERVO_WIPE_B_DEG);
    delay(SERVO_MOVE_MS);
  }
  servoWriteDeg(SERVO_PARK_DEG);
  delay(SERVO_SETTLE_MS);
  Serial.println(F("# WIPE done: parked"));
}

// ------------------------------------------------------------
//  Sensors
// ------------------------------------------------------------
static bool pingIna219() {
  Wire.beginTransmission(INA219_ADDR);
  return Wire.endTransmission() == 0;
}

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

// Non-blocking temperature read.
// setWaitForConversion(false) makes requestTemperatures() return at once; the
// DS18B20 needs ~750 ms to finish a conversion. We kick one and return the
// result of the PREVIOUS conversion, so /api/state never blocks the web server.
static unsigned long g_tempKickAt = 0;
static unsigned long g_tempProbeAt = 0;   // when a probe was first seen (skip 85 C power-on value)

static inline bool tempValid(float t) {
  return isfinite(t) && t > -50.0f && t < 120.0f;
}

float readPanelTemp() {
  unsigned long now = millis();
  if (g_tempKickAt == 0 || (now - g_tempKickAt) >= 900UL) {
    ds18b20.requestTemperatures();           // non-blocking, starts a conversion
    g_tempKickAt = now;
  }
  float t = ds18b20.getTempCByIndex(0);      // previous conversion result
  bool ok = tempValid(t);
  if (ok && !g_tempSeen) {                   // first reading after boot / hot-plug
    g_tempSeen = true;
    g_tempProbeAt = now;
  } else if (!ok) {
    g_tempSeen = false;
  }
  // A freshly powered DS18B20 scratchpad holds 85.0 C. Wait for one real conversion.
  if (ok && (now - g_tempProbeAt) < 1200UL) ok = false;
  if (ok && t == 85.0f && now < 3000UL) ok = false;

  if (!ok) {
    g_tempSrc = isfinite(g_fakeTemp) ? 1 : 0;
    return isfinite(g_fakeTemp) ? g_fakeTemp : NAN;
  }
  g_tempSrc = 2;                             // real probe always wins over the fake value
  return t;
}

// Called from loop(): while no DS18B20 is on the bus, re-scan every 5 s so a
// probe plugged in later is found automatically (no reboot, no re-flash).
void tempService() {
  if (ds18b20.getDeviceCount() > 0) return;
  unsigned long now = millis();
  if (now - g_tempScanAt < 5000UL) return;
  g_tempScanAt = now;
  ds18b20.begin();
  if (ds18b20.getDeviceCount() > 0) {
    g_tempKickAt = 0;
    Serial.println(F("# DS18B20 detected -- using real temperature"));
  }
}

float readBatteryV() {
  long acc = 0;
  for (int k = 0; k < 8; k++) { acc += analogRead(PIN_BATTERY); delay(2); }
  return (float)(acc / 8) * 3.3f / 4095.0f * BATTERY_DIVIDER;
}

int readSoilRaw() {
  long acc = 0;
  for (int k = 0; k < 8; k++) { acc += analogRead(PIN_SOIL); delay(2); }
  return (int)(acc / 8);
}

float lightNormalised(int raw) {
  if (g_ldrRef <= 1.0f) return 1.0f;
  return (float)raw / g_ldrRef;
}

// ------------------------------------------------------------
//  Soil -> pump loop (runs in loop(); paused during a sweep)
// ------------------------------------------------------------
void soilService() {
  if (millis() - g_lastSoilRead < SOIL_READ_MS) return;
  g_lastSoilRead = millis();

  int raw = readSoilRaw();
  if (g_soilMode > 0) raw = 4095;          // forced dry  ('d')
  if (g_soilMode < 0) raw = 0;             // forced wet  ('w')
  g_soilRaw = raw;

  if (g_inSweep) return;                   // pump pauses during a sweep

  if (raw > SOIL_DRY_RAW) {                // dry
    if (!g_pumpOn) {
      if (g_drySince == 0) g_drySince = millis();
      if (millis() - g_drySince >= PUMP_ON_DELAY_MS) {
        g_pumpOn = true;
        pumpWrite(true);
        Serial.printf("# PUMP ON  (soil raw=%d, dry)\n", raw);
      }
    }
  } else if (raw < SOIL_WET_RAW) {         // wet
    g_drySince = 0;
    if (g_pumpOn) {
      g_pumpOn = false;
      pumpWrite(false);
      Serial.printf("# PUMP OFF (soil raw=%d, wet)\n", raw);
    }
  }
  // between WET and DRY: keep the present state (hysteresis)
}

// ------------------------------------------------------------
//  Sweep (refactored: shared by Serial printRow() and HTTP API)
// ------------------------------------------------------------
bool sensorReady() {
  if (g_inaOk) return true;
  Serial.println(F("# INA219 not detected -- fix SDA/SCL/power before sweeping"));
  return false;
}

bool sweepRun(SweepResult& out) {
  if (!pingIna219()) {
    g_inaOk = false;
    return false;
  }
  if (!g_inaOk) {
    g_inaOk = ina219.begin();
    if (g_inaOk) ina219.setCalibration_32V_2A();
  }
  if (!g_inaOk) return false;

  g_tempC  = readPanelTemp();
  g_ldrRaw = readLdrAveraged();

  // pause the pump and cut the charger while measuring
  bool pumpWas = g_pumpOn;
  g_inSweep = true;
  if (pumpWas) pumpWrite(false);
  chargeCutWrite(true);
  delay(RELAY_SETTLE_MS);

  selectLoad(-1);                 // open circuit
  delay(RELAY_SETTLE_MS);
  readVI(pts[0].v, pts[0].i);

  for (uint8_t k = 0; k < NUM_LOADS; k++) {
    selectLoad((int)k);
    delay(RELAY_SETTLE_MS);
    readVI(pts[k + 1].v, pts[k + 1].i);
    out.v[k] = pts[k + 1].v;
    out.i[k] = pts[k + 1].i;
  }
  allRelaysOff();
  chargeCutWrite(false);
  if (pumpWas) pumpWrite(true);
  g_inSweep = false;

  compute_features(pts, NUM_LOADS + 1, g_tempC, lightNormalised(g_ldrRaw), feat);

  float pmax = 0.0f;
  for (uint8_t k = 0; k <= NUM_LOADS; k++) {
    float p = pts[k].v * pts[k].i;
    if (p > pmax) pmax = p;
  }
  out.voc  = feat[F_VOC];
  out.isc  = feat[F_ISC];
  out.pmax = pmax;
  out.ff   = feat[F_FF];

  g_lastSweep = out;
  g_hasSweep = true;
  return true;
}

void sweep() {
  SweepResult r;
  sweepRun(r);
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
  Serial.println(F("# ---- Surya-Jal: solar diagnostic + wiper + waterer ----"));
  Serial.println(F("# h        this help"));
  Serial.println(F("# i        configuration and model info"));
  Serial.println(F("# s        single sweep -> one CSV row"));
  Serial.println(F("# x        scan: sweep + verdict; dust -> wipe + re-sweep"));
  Serial.println(F("# v        wiper test (2 passes, no scan)"));
  Serial.println(F("# r        relay dance (ch 1..8)"));
  Serial.println(F("# l NAME   set label (clean / dust / shade / heat / series)"));
  Serial.println(F("# a N      N automatic sweeps"));
  Serial.println(F("# c        capture light reference (do this on clear sun)"));
  Serial.println(F("# t        temperature, light, soil, pump, battery"));
  Serial.println(F("# d        soil override DRY  (pump ON)  -- fake soil"));
  Serial.println(F("# w        soil override WET  (pump OFF) -- fake soil"));
  Serial.println(F("# o        soil back to AUTO (real probe on D35)"));
  Serial.println(F("# k 55     fake panel temperature 55 C (no DS18B20)"));
  Serial.println(F("# k off    clear the fake temperature"));
}

void printInfo() {
  Serial.println(F("# ---- configuration ----"));
  Serial.printf("# firmware      : %s\n", FW_VERSION);
  Serial.printf("# current sensor: %s\n", g_inaOk ? "INA219 OK" : "NOT DETECTED");
  Serial.printf("# temp probe    : %s\n",
                ds18b20.getDeviceCount() > 0 ? "DS18B20 found" : "not found (auto-scan every 5 s)");
  if (isfinite(g_fakeTemp))
    Serial.printf("# simulated temp: %.1f C (used only when no probe)\n", g_fakeTemp);
  Serial.printf("# loads         : %d\n", NUM_LOADS);
  for (uint8_t k = 0; k < NUM_LOADS; k++)
    Serial.printf("#   relay pin %2d -> %.1f ohm\n", RELAY_PINS[k], LOAD_OHMS[k]);
  Serial.printf("# relay logic   : %s\n", RELAY_ACTIVE_LOW ? "active LOW" : "active HIGH");
  Serial.printf("# settle        : %d ms\n", RELAY_SETTLE_MS);
  Serial.printf("# label         : %s\n", g_label);
  Serial.printf("# light ref     : %.0f (%s)\n", g_ldrRef,
                g_ldrRef <= 1.0f ? "not set -- run 'c'" : "set");
  Serial.printf("# servo wiper   : pin %d, park %d deg, wipe %d..%d deg, %d passes\n",
                PIN_SERVO, SERVO_PARK_DEG, SERVO_WIPE_A_DEG, SERVO_WIPE_B_DEG,
                SERVO_WIPE_PASSES);
  Serial.printf("# soil / pump   : soil pin %d (dry>%d, wet<%d), pump relay pin %d\n",
                PIN_SOIL, SOIL_DRY_RAW, SOIL_WET_RAW, PIN_PUMP);
  Serial.printf("# charge cut    : relay pin %d\n", PIN_CHARGE_CUT);
  Serial.printf("# battery sense : pin %d, divider x%.1f\n", PIN_BATTERY, BATTERY_DIVIDER);
  Serial.printf("# wifi AP       : %s  ip=%s\n", WIFI_AP_SSID, WiFi.softAPIP().toString().c_str());
  if (WiFi.status() == WL_CONNECTED)
    Serial.printf("# wifi STA      : %s\n", WiFi.localIP().toString().c_str());
  Serial.printf("# model classes : %d\n", MODEL_NUM_CLASSES);
  if (MODEL_NUM_CLASSES > 0) {
    Serial.print(F("# class names   :"));
    for (int8_t c = 0; c < MODEL_NUM_CLASSES; c++)
      Serial.printf(" %s", model_class_name(c));
    Serial.println();
  } else {
    Serial.println(F("# no model yet -- run tools/analyze.py on real data, then re-flash"));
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
  float t = readPanelTemp();
  const char* tag = g_tempSrc == 1 ? " (sim)" : (g_tempSrc == 2 ? " (real)" : "");
  Serial.printf("# temp=%.2f C%s  light=%d  ref=%.0f  soil=%d  pump=%s  batt=%.2f V\n",
                t, tag, readLdrAveraged(), g_ldrRef, g_soilRaw,
                g_pumpOn ? "ON" : "OFF", readBatteryV());
}

// ------------------------------------------------------------
//  Scan: sweep -> verdict -> wipe only on dust -> re-sweep
// ------------------------------------------------------------
bool isDust(int8_t pred) {
  return pred >= 0 && strcmp(model_class_name(pred), "dust") == 0;
}

void runScan() {
  if (!sensorReady()) return;

  SweepResult r;
  if (!sweepRun(r)) return;
  printRow();
  float conf = 0.0f;
  int8_t pred = model_predict(feat, &conf);
  Serial.printf("# VERDICT: %s (conf %.2f)  temp=%.1f C  light=%d  soil=%d\n",
                model_class_name(pred), conf, g_tempC, g_ldrRaw, g_soilRaw);

  if (isDust(pred)) {
    wipePanel();
    delay(500);
    sweepRun(r);
    printRow();
    pred = model_predict(feat, &conf);
    Serial.printf("# AFTER WIPE: %s (conf %.2f)\n", model_class_name(pred), conf);
  } else {
    Serial.println(F("# no wipe: fault is not dust"));
  }
}

// ------------------------------------------------------------
//  JSON helpers (fixed buffer, snprintf only)
// ------------------------------------------------------------
static int bufAppend(char* buf, int cap, int pos, const char* fmt, ...) {
  if (pos >= cap - 1) return pos;
  va_list ap;
  va_start(ap, fmt);
  int n = vsnprintf(buf + pos, (size_t)(cap - pos), fmt, ap);
  va_end(ap);
  if (n < 0) return pos;
  pos += n;
  if (pos >= cap) pos = cap - 1;
  return pos;
}

static void jsonEscape(const char* src, char* dst, size_t dstLen) {
  size_t j = 0;
  for (size_t i = 0; src[i] && j + 2 < dstLen; i++) {
    char c = src[i];
    if (c == '"' || c == '\\') {
      dst[j++] = '\\';
      dst[j++] = c;
    } else if ((unsigned char)c >= 0x20) {
      dst[j++] = c;
    }
  }
  dst[j] = '\0';
}

static void sendJson(int code = 200) {
  server.sendHeader("Cache-Control", "no-store");
  server.send(code, "application/json", g_jsonBuf);
}

// One line on Serial for every HTTP request, so a phone that cannot reach the
// board is visible on the USB monitor. (debug aid, 19 Dec 2026)
static void httpTrace(const char* what) {
  Serial.printf("# HTTP %s @%lu ms\n", what, (unsigned long)millis());
}

static const char* currentIpStr(char* out, size_t len) {
  if (WiFi.status() == WL_CONNECTED)
    snprintf(out, len, "%s", WiFi.localIP().toString().c_str());
  else
    snprintf(out, len, "%s", WiFi.softAPIP().toString().c_str());
  return out;
}

// ------------------------------------------------------------
//  Self-diagnosis engine (/api/diag) + fault injection
// ------------------------------------------------------------
static int statusRank(const char* st) {
  if (strcmp(st, "fail") == 0) return 3;
  if (strcmp(st, "warn") == 0) return 2;
  if (strcmp(st, "pass") == 0) return 1;
  return 0; // skip
}

static bool isValidFault(const char* f) {
  static const char* const VALID[] = {
    "panel_dark", "diode_rev", "load_open_3", "relay_dead",
    "ldr_dead", "soil_open", "temp_missing", "batt_low"
  };
  for (size_t k = 0; k < sizeof(VALID) / sizeof(VALID[0]); k++) {
    if (strcmp(f, VALID[k]) == 0) return true;
  }
  return false;
}

static void handleRoot() {
  httpTrace("/");
  server.sendHeader("Cache-Control", "no-store");
  server.send_P(200, "text/html", WEB_PAGE_HTML);
}

static void handleApiState() {
  httpTrace("/api/state");
  float temp = readPanelTemp();
  int light = readLdrAveraged();
  int soil = g_soilRaw;
  float batt = readBatteryV();
  char ip[20], eFault[32], tempStr[16], fakeStr[16], pvStr[16], piStr[16];
  currentIpStr(ip, sizeof(ip));
  jsonEscape(g_activeFault, eFault, sizeof(eFault));

  if (isfinite(temp)) snprintf(tempStr, sizeof(tempStr), "%.2f", temp);
  else snprintf(tempStr, sizeof(tempStr), "null");
  if (isfinite(g_fakeTemp)) snprintf(fakeStr, sizeof(fakeStr), "%.1f", g_fakeTemp);
  else snprintf(fakeStr, sizeof(fakeStr), "null");
  const char* tsrc = g_tempSrc == 2 ? "real" : (g_tempSrc == 1 ? "fake" : "none");

  if (g_hasSweep) {
    snprintf(pvStr, sizeof(pvStr), "%.3f", g_lastSweep.voc);
    snprintf(piStr, sizeof(piStr), "%.4f", g_lastSweep.isc);
  } else {
    snprintf(pvStr, sizeof(pvStr), "null");
    snprintf(piStr, sizeof(piStr), "null");
  }

  snprintf(g_jsonBuf, sizeof(g_jsonBuf),
           "{\"ok\":true,\"temp_c\":%s,\"temp_src\":\"%s\",\"fake_temp\":%s,"
           "\"light\":%d,\"light_ref\":%.0f,"
           "\"soil_raw\":%d,\"soil_mode\":%d,\"pump\":%s,\"batt_v\":%.2f,"
           "\"uptime_s\":%lu,\"ip\":\"%s\",\"panel_v\":%s,\"panel_i\":%s,"
           "\"active_fault\":\"%s\"}",
           tempStr, tsrc, fakeStr, light, g_ldrRef, soil, (int)g_soilMode,
           g_pumpOn ? "true" : "false", batt, (unsigned long)(millis() / 1000UL),
           ip, pvStr, piStr, eFault);
  sendJson();
}

static void handleApiSweep() {
  httpTrace("/api/sweep START");
  SweepResult r;
  if (!sweepRun(r)) {
    Serial.println(F("# HTTP /api/sweep FAILED: INA219 not detected"));
    snprintf(g_jsonBuf, sizeof(g_jsonBuf),
             "{\"ok\":false,\"error\":\"INA219 not detected\"}");
    sendJson();
    return;
  }
  Serial.printf("# HTTP /api/sweep DONE voc=%.4f isc=%.4f\n", r.voc, r.isc);
  char eLabel[48];
  jsonEscape(g_label, eLabel, sizeof(eLabel));
  int pos = bufAppend(g_jsonBuf, sizeof(g_jsonBuf), 0,
                      "{\"ok\":true,\"voc\":%.4f,\"isc\":%.4f,\"pmax\":%.4f,\"ff\":%.4f,\"label\":\"%s\",\"steps\":[",
                      r.voc, r.isc, r.pmax, r.ff, eLabel);
  for (uint8_t k = 0; k < NUM_LOADS; k++) {
    float rMeas = (r.i[k] >= 0.005f) ? (r.v[k] / r.i[k]) : 0.0f;
    pos = bufAppend(g_jsonBuf, sizeof(g_jsonBuf), pos,
                    "%s{\"ch\":%d,\"ohm\":%.1f,\"v\":%.4f,\"i\":%.5f,\"r_meas\":%.2f}",
                    k ? "," : "", (int)(k + 1), LOAD_OHMS[k], r.v[k], r.i[k], rMeas);
  }
  bufAppend(g_jsonBuf, sizeof(g_jsonBuf), pos, "]}");
  sendJson();
}

static void handleApiDiag() {
  httpTrace("/api/diag START");
  bool inaAlive = pingIna219();
  SweepResult sr = { 0 };
  if (inaAlive) {
    inaAlive = sweepRun(sr);
  }

  float voc = sr.voc;
  float isc = sr.isc;
  float vStep[NUM_LOADS], iStep[NUM_LOADS];
  for (uint8_t k = 0; k < NUM_LOADS; k++) {
    vStep[k] = sr.v[k];
    iStep[k] = sr.i[k];
  }

  int light1 = readLdrAveraged();
  delay(20);
  int light2 = readLdrAveraged();
  int soilRaw = g_soilRaw;
  float temp = readPanelTemp();
  float battV = readBatteryV();

  // Apply simulated fault AFTER reading real values, BEFORE evaluating rules.
  if (strcmp(g_activeFault, "panel_dark") == 0) {
    voc = 0.05f;
    isc = 0.0f;
  } else if (strcmp(g_activeFault, "diode_rev") == 0) {
    isc = 0.0f;
  } else if (strcmp(g_activeFault, "load_open_3") == 0) {
    vStep[2] = voc * 0.98f;
    iStep[2] = 0.0f;
  } else if (strcmp(g_activeFault, "relay_dead") == 0) {
    for (uint8_t k = 0; k < NUM_LOADS; k++) {
      vStep[k] = voc * 0.98f;
      iStep[k] = 0.0f;
    }
  } else if (strcmp(g_activeFault, "ldr_dead") == 0) {
    light1 = 0;
    light2 = 0;
  } else if (strcmp(g_activeFault, "soil_open") == 0) {
    soilRaw = 0;
  } else if (strcmp(g_activeFault, "temp_missing") == 0) {
    temp = NAN;
  } else if (strcmp(g_activeFault, "batt_low") == 0) {
    battV = 3.0f;
  }

  // Reserve space for header + verdict; write checks into a local buffer first.
  static char checksBuf[3072];
  checksBuf[0] = '\0';
  int cPos = 0;
  bool first = true;
  int worst = 0;

  auto add = [&](const char* id, const char* name, const char* status,
                 const char* detail, const char* fix) {
    int r = statusRank(status);
    if (r > worst) worst = r;
    char eDet[160], eFix[160];
    jsonEscape(detail ? detail : "", eDet, sizeof(eDet));
    jsonEscape(fix ? fix : "", eFix, sizeof(eFix));
    cPos = bufAppend(checksBuf, sizeof(checksBuf), cPos,
                     "%s{\"id\":\"%s\",\"name\":\"%s\",\"status\":\"%s\",\"detail\":\"%s\",\"fix\":\"%s\"}",
                     first ? "" : ",", id, name, status, eDet, eFix);
    first = false;
  };

  if (!inaAlive) {
    add("ina219", "Current sensor", "fail",
        "Current sensor not found. Check Vcc, Gnd, Scl, Sda.",
        "Reconnect INA219 VCC to 3V3, GND to GND, SDA to D21, SCL to D22.");
    add("panel_light", "Panel light", "skip", "Skipped because INA219 did not respond.", "");
    add("panel_current", "Panel current", "skip", "Skipped because INA219 did not respond.", "");
    for (uint8_t k = 0; k < NUM_LOADS; k++) {
      char id[12], nm[16];
      snprintf(id, sizeof(id), "load_%u", (unsigned)(k + 1));
      snprintf(nm, sizeof(nm), "Load %u", (unsigned)(k + 1));
      add(id, nm, "skip", "Skipped because INA219 did not respond.", "");
    }
    add("relay_power", "Relay board", "skip", "Skipped because INA219 did not respond.", "");
    add("light_sensor", "Light sensor", "skip", "Skipped because INA219 did not respond.", "");
    add("soil", "Soil probe", "skip", "Skipped because INA219 did not respond.", "");
    add("temp", "Temperature", "skip", "Skipped because INA219 did not respond.", "");
    add("battery", "Battery", "skip", "Skipped because INA219 did not respond.", "");
  } else {
    // 1. INA219
    add("ina219", "Current sensor", "pass", "INA219 answered on I2C 0x40.", "");

    // 2. Panel light
    char det[140];
    if (voc < 0.5f) {
      snprintf(det, sizeof(det), "Panel gives no voltage (%.2f V): dark, covered, or not connected.", voc);
      add("panel_light", "Panel light", "fail", det,
          "Put the panel in bright light and check the panel + and - wires.");
    } else if (voc < 2.5f) {
      snprintf(det, sizeof(det), "Weak light on the panel (%.2f V).", voc);
      add("panel_light", "Panel light", "warn", det,
          "Move the panel closer to sunlight or a stronger lamp.");
    } else {
      snprintf(det, sizeof(det), "Panel voltage is %.2f V.", voc);
      add("panel_light", "Panel light", "pass", det, "");
    }

    // 3. Panel current
    if (voc < 2.5f) {
      add("panel_current", "Panel current", "skip",
          "Skipped until panel voltage reaches 2.5 V.", "");
    } else if (isc < 0.005f) {
      snprintf(det, sizeof(det),
               "Panel gives %.2f V but only %.1f mA: weak light or a small panel cannot drive 3.3-22 ohm loads, or a bad diode/joint.",
               voc, isc * 1000.0f);
      add("panel_current", "Panel current", "fail", det,
          "Test the 4-panel array in direct sun. If current stays ~0, check the 1N4007 (band to INA219 Vin+) and joints.");
    } else {
      snprintf(det, sizeof(det), "Panel current is %.3f A.", isc);
      add("panel_current", "Panel current", "pass", det, "");
    }

    // 4. Loads 1..6
    int openCount = 0;
    int drewCurrent = 0;
    for (uint8_t k = 0; k < NUM_LOADS; k++) {
      char id[12], nm[16], fix[128];
      snprintf(id, sizeof(id), "load_%u", (unsigned)(k + 1));
      snprintf(nm, sizeof(nm), "Load %u", (unsigned)(k + 1));
      float vs = vStep[k], is = iStep[k], nom = LOAD_OHMS[k];

      // No panel voltage -> the numbers below would be noise. Never report a
      // load fault from a panel that is simply dark. (Jarvis review R1)
      if (voc < 2.5f) {
        add(id, nm, "skip", "Skipped: panel light too weak to test loads.", "");
        continue;
      }
      // Below 5 mA the voltage across a load sits under the INA219 noise
      // floor, so r = V / I would invent a value (e.g. 20 ohm for 3.3 ohm).
      if (is >= 0.005f) drewCurrent++;

      if (vs > 0.9f * voc) {
        openCount++;
        snprintf(det, sizeof(det), "Relay %u is not closing, or resistor %u is open (%.2f V).",
                 (unsigned)(k + 1), (unsigned)(k + 1), vs);
        snprintf(fix, sizeof(fix), "Check wire IN%u, relay %u COM/NO screws, and the %.1f ohm resistor legs.",
                 (unsigned)(k + 1), (unsigned)(k + 1), nom);
        add(id, nm, "fail", det, fix);
      } else if (is < 0.005f) {
        snprintf(det, sizeof(det), "Only %.1f mA at %.2f V - too weak to check the %.1f ohm resistor.",
                 is * 1000.0f, vs, nom);
        add(id, nm, "skip", det,
            "Use the 4-panel array in direct sun (or a strong lamp on the panel face), then run WHAT'S WRONG? again.");
      } else if (vs < 0.05f) {
        snprintf(det, sizeof(det), "Relay %u looks shorted to ground (%.2f V, %.5f A).",
                 (unsigned)(k + 1), vs, is);
        snprintf(fix, sizeof(fix), "Turn power off and inspect relay %u and resistor %u for a wire touching GND.",
                 (unsigned)(k + 1), (unsigned)(k + 1));
        add(id, nm, "fail", det, fix);
      } else {
        float rMeas = vs / is;
        float err = fabsf(rMeas - nom) / nom;
        if (err > 0.40f) {
          snprintf(det, sizeof(det), "Resistor %u measures %.1f ohm, expected %.1f ohm.",
                   (unsigned)(k + 1), rMeas, nom);
          snprintf(fix, sizeof(fix), "Check that the %.1f ohm resistor is on channel %u and its screws are tight.",
                   nom, (unsigned)(k + 1));
          add(id, nm, "warn", det, fix);
        } else {
          snprintf(det, sizeof(det), "Measures %.1f ohm (expected %.1f ohm).", rMeas, nom);
          add(id, nm, "pass", det, "");
        }
      }
    }

    // 5. Relay board power
    if (voc < 0.5f) {
      add("relay_power", "Relay board", "skip",
          "Skipped: panel gives no voltage.", "");
    } else if (openCount == NUM_LOADS) {
      add("relay_power", "Relay board", "fail",
          "Relay board probably unpowered: check JD-VCC 5 V and GND.",
          "Connect relay JD-VCC to the 5 V rail, VCC to 3V3, and GND to ESP32 GND.");
    } else if (drewCurrent == 0) {
      add("relay_power", "Relay board", "skip",
          "No load drew enough current (5 mA) to verify the relay board.", "");
    } else {
      add("relay_power", "Relay board", "pass", "Relay board is responding.", "");
    }

    // 6. Light sensor
    // A saturated LDR reads 4095 in direct sun -- that is bright, not broken.
    // Only call it disconnected when it reads 0 while the panel has voltage.
    if (light1 == 0 && light2 == 0 && voc > 1.0f) {
      snprintf(det, sizeof(det), "LDR not connected (reads 0 while the panel sees %.2f V).", voc);
      add("light_sensor", "Light sensor", "fail", det,
          "Wire 3V3 -> LDR -> D34 -> 10k resistor -> GND.");
    } else if (light1 == 4095 && light2 == 4095) {
      add("light_sensor", "Light sensor", "pass", "LDR saturated (very bright).", "");
    } else if (light2 < 300) {
      snprintf(det, sizeof(det), "LDR covered or in shadow (raw %d).", light2);
      add("light_sensor", "Light sensor", "warn", det,
          "Uncover the LDR or shine light on it.");
    } else {
      snprintf(det, sizeof(det), "LDR raw reading is %d.", light2);
      add("light_sensor", "Light sensor", "pass", det, "");
    }

    // 7. Soil probe
    if (soilRaw == 0 || soilRaw == 4095) {
      snprintf(det, sizeof(det), "Soil probe open or shorted (reading a rail: %d).", soilRaw);
      add("soil", "Soil probe", "warn", det,
          "Check the soil probe AO wire to D35 (or press 'o' for auto mode).");
    } else if (soilRaw < SOIL_WET_RAW) {
      snprintf(det, sizeof(det), "Soil wet (raw %d).", soilRaw);
      add("soil", "Soil probe", "pass", det, "");
    } else if (soilRaw > SOIL_DRY_RAW) {
      snprintf(det, sizeof(det), "Soil dry (raw %d).", soilRaw);
      add("soil", "Soil probe", "pass", det, "");
    } else {
      snprintf(det, sizeof(det), "Soil in the middle range (raw %d).", soilRaw);
      add("soil", "Soil probe", "pass", det, "");
    }

    // 8. Temperature
    if (isnan(temp)) {
      add("temp", "Temperature", "warn",
          "DS18B20 not fitted; temperature reads --.",
          "Fit the DS18B20 on D4 with a 4.7k pull-up, or set a simulated temperature in the app.");
    } else if (g_tempSrc == 1) {
      snprintf(det, sizeof(det), "Simulated temperature %.1f C (no DS18B20 connected).", temp);
      add("temp", "Temperature", "warn", det,
          "Fit the DS18B20 on D4 with a 4.7k pull-up for a real panel temperature.");
    } else {
      snprintf(det, sizeof(det), "Temperature reads %.1f C.", temp);
      add("temp", "Temperature", "pass", det, "");
    }

    // 9. Battery
    if (battV < 0.5f) {
      snprintf(det, sizeof(det), "Battery divider not connected (%.2f V).", battV);
      add("battery", "Battery", "warn", det,
          "Connect cell + -> 20k -> D39 -> 10k -> GND if you want battery voltage.");
    } else if (battV < 3.3f) {
      snprintf(det, sizeof(det), "Battery low: charge cut active (%.2f V).", battV);
      add("battery", "Battery", "fail", det,
          "Charge the 18650 cell above 3.7 V before running more sweeps.");
    } else {
      snprintf(det, sizeof(det), "Battery voltage is %.2f V.", battV);
      add("battery", "Battery", "pass", det, "");
    }
  }

  const char* verdict = "skip";
  if (worst == 3) verdict = "fail";
  else if (worst == 2) verdict = "warn";
  else if (worst == 1) verdict = "pass";

  snprintf(g_jsonBuf, sizeof(g_jsonBuf),
           "{\"ok\":true,\"verdict\":\"%s\",\"checks\":[%s]}", verdict, checksBuf);
  sendJson();
}

static void handleApiWipe() {
  httpTrace("/api/wipe");
  wipePanel();
  snprintf(g_jsonBuf, sizeof(g_jsonBuf), "{\"ok\":true,\"passes\":%d}", SERVO_WIPE_PASSES);
  sendJson();
}

static void handleApiPump() {
  httpTrace("/api/pump");
  if (!server.hasArg("on")) {
    snprintf(g_jsonBuf, sizeof(g_jsonBuf), "{\"ok\":false,\"error\":\"missing on=0|1\"}");
    sendJson(400);
    return;
  }
  bool on = server.arg("on").toInt() != 0;
  g_soilMode = on ? 1 : -1;
  g_drySince = 0;
  g_pumpOn = on;
  pumpWrite(on);
  snprintf(g_jsonBuf, sizeof(g_jsonBuf), "{\"ok\":true,\"pump\":%s}", g_pumpOn ? "true" : "false");
  sendJson();
}

static void handleApiRelay() {
  httpTrace("/api/relay");
  if (!server.hasArg("ch") || !server.hasArg("on")) {
    snprintf(g_jsonBuf, sizeof(g_jsonBuf), "{\"ok\":false,\"error\":\"missing ch=1..8&on=0|1\"}");
    sendJson(400);
    return;
  }
  int ch = server.arg("ch").toInt();
  bool on = server.arg("on").toInt() != 0;
  if (ch < 1 || ch > 8) {
    snprintf(g_jsonBuf, sizeof(g_jsonBuf), "{\"ok\":false,\"error\":\"ch must be 1..8\"}");
    sendJson(400);
    return;
  }
  if (ch <= NUM_LOADS) {
    relayWrite((uint8_t)(ch - 1), on);
  } else if (ch == 7) {
    chargeCutWrite(on);
  } else {
    g_pumpOn = on;
    pumpWrite(on);
  }
  snprintf(g_jsonBuf, sizeof(g_jsonBuf), "{\"ok\":true,\"ch\":%d,\"on\":%s}", ch, on ? "true" : "false");
  sendJson();
}

static void handleApiDance() {
  httpTrace("/api/dance");
  testRelays();
  snprintf(g_jsonBuf, sizeof(g_jsonBuf), "{\"ok\":true}");
  sendJson();
}

static void handleApiCapture() {
  httpTrace("/api/capture");
  captureLightRef();
  snprintf(g_jsonBuf, sizeof(g_jsonBuf), "{\"ok\":true,\"light_ref\":%.0f}", g_ldrRef);
  sendJson();
}

static void handleApiFault() {
  httpTrace("/api/fault");
  if (server.hasArg("clear") && server.arg("clear").toInt() != 0) {
    g_activeFault[0] = '\0';
  } else if (server.hasArg("set")) {
    String s = server.arg("set");
    s.trim();
    if (s.length() == 0) {
      g_activeFault[0] = '\0';
    } else if (isValidFault(s.c_str())) {
      s.toCharArray(g_activeFault, sizeof(g_activeFault));
    } else {
      snprintf(g_jsonBuf, sizeof(g_jsonBuf), "{\"ok\":false,\"error\":\"unknown fault\"}");
      sendJson(400);
      return;
    }
  }
  char eFault[32];
  jsonEscape(g_activeFault, eFault, sizeof(eFault));
  snprintf(g_jsonBuf, sizeof(g_jsonBuf), "{\"ok\":true,\"active_fault\":\"%s\"}", eFault);
  sendJson();
}

static void handleApiLabel() {
  httpTrace("/api/label");
  if (server.hasArg("s")) {
    String s = server.arg("s");
    s.trim();
    if (s.length() > 0) s.toCharArray(g_label, sizeof(g_label));
  }
  char eLabel[48];
  jsonEscape(g_label, eLabel, sizeof(eLabel));
  snprintf(g_jsonBuf, sizeof(g_jsonBuf), "{\"ok\":true,\"label\":\"%s\"}", eLabel);
  sendJson();
}

// /api/temp?set=70   -> simulated panel temperature (used only when no DS18B20)
// /api/temp?clear=1  -> drop the simulated value (real probe / none)
static void handleApiTemp() {
  httpTrace("/api/temp");
  if (server.hasArg("clear") && server.arg("clear").toInt() != 0) {
    g_fakeTemp = NAN;
  } else if (server.hasArg("set")) {
    String s = server.arg("set");
    s.trim();
    char buf[16];
    s.toCharArray(buf, sizeof(buf));
    char* end = nullptr;
    float v = strtof(buf, &end);
    if (end == buf || *end != '\0' || !isfinite(v) || v < -10.0f || v > 120.0f) {
      snprintf(g_jsonBuf, sizeof(g_jsonBuf),
               "{\"ok\":false,\"error\":\"set must be a number between -10 and 120 C\"}");
      sendJson(400);
      return;
    }
    g_fakeTemp = v;
  } else {
    snprintf(g_jsonBuf, sizeof(g_jsonBuf),
             "{\"ok\":false,\"error\":\"missing set=<C> or clear=1\"}");
    sendJson(400);
    return;
  }
  float t = readPanelTemp();
  char tStr[16], fStr[16];
  if (isfinite(t)) snprintf(tStr, sizeof(tStr), "%.2f", t);
  else snprintf(tStr, sizeof(tStr), "null");
  if (isfinite(g_fakeTemp)) snprintf(fStr, sizeof(fStr), "%.1f", g_fakeTemp);
  else snprintf(fStr, sizeof(fStr), "null");
  const char* src = g_tempSrc == 2 ? "real" : (g_tempSrc == 1 ? "fake" : "none");
  snprintf(g_jsonBuf, sizeof(g_jsonBuf),
           "{\"ok\":true,\"temp_c\":%s,\"temp_src\":\"%s\",\"fake_temp\":%s}",
           tStr, src, fStr);
  sendJson();
}

static void wifiInit() {
  bool wantSta = (WIFI_STA_SSID[0] != '\0');
  WiFi.mode(wantSta ? WIFI_AP_STA : WIFI_AP);
  WiFi.softAP(WIFI_AP_SSID, WIFI_AP_PASS);

  if (wantSta) {
    WiFi.begin(WIFI_STA_SSID, WIFI_STA_PASS);
    unsigned long t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 8000) delay(150);
  }

  Serial.printf("# wifi AP %s  STA %s\n",
                WiFi.softAPIP().toString().c_str(),
                (WiFi.status() == WL_CONNECTED) ? WiFi.localIP().toString().c_str() : "none");

  server.on("/", handleRoot);
  server.on("/api/state", handleApiState);
  server.on("/api/sweep", handleApiSweep);
  server.on("/api/diag", handleApiDiag);
  server.on("/api/wipe", handleApiWipe);
  server.on("/api/pump", handleApiPump);
  server.on("/api/relay", handleApiRelay);
  server.on("/api/dance", handleApiDance);
  server.on("/api/capture", handleApiCapture);
  server.on("/api/fault", handleApiFault);
  server.on("/api/label", handleApiLabel);
  server.on("/api/temp", handleApiTemp);
  server.onNotFound([]() {
    Serial.printf("# HTTP 404 %s\n", server.uri().c_str());
    snprintf(g_jsonBuf, sizeof(g_jsonBuf), "{\"ok\":false,\"error\":\"not found\"}");
    sendJson(404);
  });
  server.begin();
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

    case 'x': case 'X':
      runScan();
      break;

    case 'v': case 'V':
      wipePanel();
      break;

    case 'r': case 'R':
      testRelays();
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

    case 'd': case 'D':
      g_soilMode = 1;
      g_drySince = 0;
      Serial.println(F("# soil override: DRY (pump will start)"));
      break;

    case 'w': case 'W':
      g_soilMode = -1;
      Serial.println(F("# soil override: WET (pump off)"));
      break;

    case 'o': case 'O':
      g_soilMode = 0;
      Serial.println(F("# soil: AUTO (real probe on D35)"));
      break;

    case 'k': case 'K': {
      String arg = line.substring(1);
      arg.trim();
      if (arg.length() == 0) {
        Serial.printf("# fake temp = %.1f C (%s)\n", g_fakeTemp,
                      isfinite(g_fakeTemp) ? "on" : "off");
      } else if (arg.equalsIgnoreCase("off")) {
        g_fakeTemp = NAN;
        Serial.println(F("# fake temp cleared"));
      } else {
        g_fakeTemp = arg.toFloat();
        Serial.printf("# fake temp = %.1f C (used only when no DS18B20)\n", g_fakeTemp);
      }
      break;
    }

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
  pumpWrite(false);
  pinMode(PIN_PUMP, OUTPUT);
  chargeCutWrite(false);
  pinMode(PIN_CHARGE_CUT, OUTPUT);

  Serial.begin(115200);
  delay(300);

  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  g_inaOk = ina219.begin();
  if (g_inaOk) ina219.setCalibration_32V_2A();

  ds18b20.begin();
  ds18b20.setWaitForConversion(false);   // non-blocking: readPanelTemp() kicks and reads last
  analogReadResolution(12);
  pinMode(PIN_SOIL, INPUT);
  pinMode(PIN_BATTERY, INPUT);
  servoInit();

  prefs.begin("solar", true);
  g_ldrRef = prefs.getFloat("ldrref", 0.0f);
  prefs.end();

  wifiInit();

  Serial.println(F("# Surya-Jal: solar diagnostic + wiper + waterer + WiFi"));
  Serial.printf("# %d loads, firmware %s\n", NUM_LOADS, FW_VERSION);
  if (!g_inaOk)
    Serial.println(F("# FATAL: INA219 not found at 0x40. Check SDA/SCL and power."));
  if (ds18b20.getDeviceCount() == 0)
    Serial.println(F("# WARNING: no DS18B20 found; auto-scanning every 5 s (use app sim temp or 'k 55' meanwhile)"));

  printInfo();
  printHeader();
}

void loop() {
  server.handleClient();
  soilService();
  tempService();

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
