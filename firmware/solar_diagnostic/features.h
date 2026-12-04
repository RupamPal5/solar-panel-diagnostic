#pragma once
// ============================================================
//  Feature extraction  --  SHARED between the ESP32 and the PC.
// ============================================================
//  This file is plain C++ with no Arduino dependency, so the same
//  maths can be compiled on a laptop and checked against the
//  Python version. If these two ever disagree, your model will
//  give different answers on the chip than in training.
//
//  feature order (MUST match FEATURES in tools/features.py):
//    0 voc          open-circuit voltage            [V]
//    1 isc          short-circuit current            [A]
//    2 pmax_norm    max power / light level          [W]
//    3 ff           fill factor = pmax/(voc*isc)     [-]
//    4 rs_norm      series resistance, normalised    [-]
//    5 rsh_norm     shunt resistance, normalised     [-]
//    6 step_ratio   biggest relative current step    [-]
//    7 temp_c       panel temperature                [C]
//    8 light_norm   light level / reference          [-]
// ============================================================

#include <math.h>

#define FEATURE_COUNT 9

#define F_VOC        0
#define F_ISC        1
#define F_PMAX_NORM  2
#define F_FF         3
#define F_RS_NORM    4
#define F_RSH_NORM   5
#define F_STEP       6
#define F_TEMP       7
#define F_LIGHT      8

#define MAX_POINTS 11

struct IvPoint {
  float v;
  float i;
};

static inline float fw_div(float a, float b, float fallback) {
  if (fabsf(b) < 1e-9f) return fallback;
  return a / b;
}

// Sort a copy of the points by voltage, ascending (0 V ... Voc).
static inline void fw_sort_by_v(const IvPoint* src, int n, IvPoint* dst) {
  for (int k = 0; k < n; k++) dst[k] = src[k];
  for (int a = 1; a < n; a++) {
    IvPoint key = dst[a];
    int b = a - 1;
    while (b >= 0 && dst[b].v > key.v) {
      dst[b + 1] = dst[b];
      b--;
    }
    dst[b + 1] = key;
  }
}

// pts[] may be in any order. One entry should be the open-circuit
// point (current ~ 0); the rest are loaded points.
static inline void compute_features(const IvPoint* pts, int n,
                                    float temp_c, float light_norm,
                                    float* f) {
  for (int k = 0; k < FEATURE_COUNT; k++) f[k] = 0.0f;
  if (n < 2) return;
  if (n > MAX_POINTS) n = MAX_POINTS;   // never write past s[]

  float voc = 0.0f, isc = 0.0f, pmax = 0.0f;
  for (int k = 0; k < n; k++) {
    if (pts[k].v > voc) voc = pts[k].v;
    if (pts[k].i > isc) isc = pts[k].i;
    float p = pts[k].v * pts[k].i;
    if (p > pmax) pmax = p;
  }

  IvPoint s[MAX_POINTS];
  fw_sort_by_v(pts, n, s);

  // ---- series resistance: slope dV/dI of the two points closest
  //      to Voc that still carry meaningful current -------------
  int hit_a = -1, hit_b = -1;
  for (int k = n - 1; k >= 0; k--) {
    if (s[k].i > 0.05f * isc) {
      if (hit_a < 0) hit_a = k;
      else { hit_b = k; break; }
    }
  }
  float rs = NAN;
  if (hit_b >= 0) {
    float dv = s[hit_b].v - s[hit_a].v;   // negative
    float di = s[hit_b].i - s[hit_a].i;   // positive
    if (di > 1e-3f) rs = fabsf(dv / di);
  }

  // ---- shunt resistance: slope dV/dI near short circuit ------
  int sh_a = -1, sh_b = -1;
  for (int k = 0; k < n; k++) {
    if (s[k].v > 0.02f * voc) {
      if (sh_a < 0) sh_a = k;
      else { sh_b = k; break; }
    }
  }
  float rsh = NAN;
  if (sh_b >= 0) {
    float dv = s[sh_b].v - s[sh_a].v;     // positive
    float di = s[sh_a].i - s[sh_b].i;     // positive
    if (di > 1e-3f) rsh = fabsf(dv / di);
  }

  // ---- step ratio: the biggest sudden drop in current while
  //      still on the flat part of the curve. Partial shading
  //      leaves a step here; dust does not. -------------------
  float step = 0.0f;
  for (int k = 0; k + 1 < n; k++) {
    if (s[k].i <= 0.20f * isc) continue;
    float drop = (s[k].i - s[k + 1].i) / fmaxf(isc, 1e-6f);
    if (drop > step) step = drop;
  }

  // A missing or impossible reading must become a number, never NaN:
  // NaN compares false with everything, which would silently take the
  // same branch on the chip and in training but for the wrong reason.
  if (!isfinite(rs)) rs = 0.0f;
  if (!isfinite(rsh)) rsh = 0.0f;

  float r_base = fw_div(voc, isc, 0.0f);   // characteristic resistance

  f[F_VOC]       = voc;
  f[F_ISC]       = isc;
  f[F_FF]        = fw_div(pmax, voc * isc, 0.0f);
  f[F_RS_NORM]   = fw_div(rs, r_base, 0.0f);
  f[F_RSH_NORM]  = fw_div(rsh, r_base, 0.0f);
  f[F_STEP]      = step;
  f[F_TEMP]      = isfinite(temp_c) ? temp_c : -999.0f;
  f[F_LIGHT]     = light_norm;
  f[F_PMAX_NORM] = fw_div(pmax, fmaxf(light_norm, 0.05f), 0.0f);
}
