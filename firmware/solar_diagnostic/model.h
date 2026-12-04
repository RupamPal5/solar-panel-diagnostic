#pragma once
// ============================================================
//  PLACEHOLDER MODEL
// ============================================================
//  This file is OVERWRITTEN automatically by:
//      py -3.12 tools/analyze.py data/solar_data.csv
//  Do not edit it by hand -- your changes will be lost.
//
//  Until you have real measurements the firmware still works: it
//  sweeps, computes features and prints them, but reports "none"
//  as the diagnosis. That is deliberate -- a model trained on
//  simulated data must never end up on the board.
// ============================================================

#include <stdint.h>

#define MODEL_NUM_CLASSES 0
#define MODEL_FEATURE_COUNT 9

static inline const char* model_class_name(int8_t id) {
  (void)id;
  return "none";
}

static inline int8_t model_predict(const float* f, float* conf) {
  (void)f;
  if (conf) *conf = 0.0f;
  return -1;
}
