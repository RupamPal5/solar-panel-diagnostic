// ============================================================
//  Host check for the firmware maths
// ============================================================
//  The ESP32 computes features and runs the tree. The laptop trains
//  them. If those two disagree, the model is trained on one thing
//  and used on another and nobody notices until the demo.
//
//  This program includes the SAME headers the firmware uses, feeds
//  them the raw points from a CSV, and compares the result against
//  what Python wrote. Compile and run on a PC -- no Arduino needed.
//
//  Build:
//    g++ -O2 -std=c++17 -o /tmp/check_fw tools/check_firmware_math.cpp
//    /tmp/check_fw data/solar_data.csv
// ============================================================

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "../firmware/solar_diagnostic/features.h"
#include "../firmware/solar_diagnostic/model.h"

static std::vector<std::string> split(const std::string& line) {
  std::vector<std::string> out;
  std::stringstream ss(line);
  std::string cell;
  while (std::getline(ss, cell, ',')) out.push_back(cell);
  return out;
}

static int find(const std::vector<std::string>& header, const std::string& name) {
  for (size_t k = 0; k < header.size(); k++)
    if (header[k] == name) return (int)k;
  return -1;
}

int main(int argc, char** argv) {
  if (argc < 2) {
    std::printf("usage: %s <csv> [feature order...]\n", argv[0]);
    return 2;
  }

  std::ifstream in(argv[1]);
  if (!in) {
    std::printf("cannot open %s\n", argv[1]);
    return 2;
  }

  std::string line;
  if (!std::getline(in, line)) return 2;
  auto header = split(line);

  int c_label = find(header, "label");
  int c_temp = find(header, "temp_c");
  int c_light = find(header, "light_norm");
  if (c_label < 0 || c_temp < 0 || c_light < 0) {
    std::printf("CSV missing label/temp_c/light_norm\n");
    return 2;
  }

  // discover how many points this file has
  std::vector<int> cv, ci;
  for (int k = 0;; k++) {
    char vb[16], ib[16];
    std::snprintf(vb, sizeof vb, "v%d", k);
    std::snprintf(ib, sizeof ib, "i%d", k);
    int a = find(header, vb), b = find(header, ib);
    if (a < 0 || b < 0) break;
    cv.push_back(a);
    ci.push_back(b);
  }
  if (cv.size() < 2 || cv.size() > MAX_POINTS) {
    std::printf("need 2..%d points, found %zu\n", MAX_POINTS, cv.size());
    return 2;
  }

  const char* feature_names[FEATURE_COUNT] = {
      "voc", "isc", "pmax_norm", "ff", "rs_norm",
      "rsh_norm", "step_ratio", "temp_c", "light_norm"};
  int c_feat[FEATURE_COUNT];
  for (int k = 0; k < FEATURE_COUNT; k++) c_feat[k] = find(header, feature_names[k]);

  int rows = 0, model_right = 0, model_total = 0;
  double worst[FEATURE_COUNT] = {0};

  while (std::getline(in, line)) {
    if (line.size() < 5) continue;
    auto c = split(line);
    if ((int)c.size() != (int)header.size()) continue;

    IvPoint pts[MAX_POINTS];
    for (size_t k = 0; k < cv.size(); k++) {
      pts[k].v = std::atof(c[cv[k]].c_str());
      pts[k].i = std::atof(c[ci[k]].c_str());
    }

    float temp = (float)std::atof(c[c_temp].c_str());
    float light = (float)std::atof(c[c_light].c_str());
    if (!std::isfinite(light) || light <= 0) light = 1.0f;

    float f[FEATURE_COUNT];
    compute_features(pts, (int)cv.size(), temp, light, f);

    for (int k = 0; k < FEATURE_COUNT; k++) {
      if (c_feat[k] < 0) continue;
      double py = std::atof(c[c_feat[k]].c_str());
      if (!std::isfinite(py)) continue;
      double scale = std::fmax(std::fabs(py), std::fabs((double)f[k]));
      if (scale < 1e-6) scale = 1e-6;
      double d = std::fabs((double)f[k] - py) / scale;
      if (d > worst[k]) worst[k] = d;
    }

    // does the deployed model agree with the label?
    float conf = 0;
    int8_t pred = model_predict(f, &conf);
    if (MODEL_NUM_CLASSES > 0) {
      std::string truth = c[c_label];
      const char* got = model_class_name(pred);
      model_total++;
      if (truth == got) model_right++;
    }
    rows++;
  }

  std::printf("rows checked      : %d\n", rows);
  std::printf("points per sweep  : %zu\n", cv.size());
  std::printf("worst C-vs-Python :\n");
  double w = 0;
  for (int k = 0; k < FEATURE_COUNT; k++) {
    w = std::fmax(w, worst[k]);
    std::printf("   %-12s %.4f%%\n", feature_names[k], worst[k] * 100.0);
  }
  std::printf("   %-12s %.4f%%\n", "MAX", w * 100.0);

  if (MODEL_NUM_CLASSES > 0 && model_total > 0)
    std::printf("model on this CSV : %d/%d correct (%.1f%%)\n", model_right,
                model_total, 100.0 * model_right / model_total);
  else
    std::printf("model             : placeholder, no classes yet\n");

  if (w > 0.02) {
    std::printf("\nFAIL: the firmware and the Python features disagree.\n");
    return 1;
  }
  std::printf("\nOK: firmware maths matches the Python maths.\n");
  return 0;
}
