#!/usr/bin/env python3
"""Simulate solar panel sweeps so the pipeline can be tested before
the hardware exists.

!!!!  THIS IS SYNTHETIC DATA. NEVER PRESENT IT AS A MEASUREMENT.  !!!!

A real 6 V / 5 W panel is modelled with the single-diode equation,
then 'measured' at the same six load resistances the firmware uses.
Each fault is a physically motivated change to a diode parameter:

    clean   - reference parameters
    dust    - photocurrent reduced 14-22 % (light blocked)
    shade   - current capped, as one shaded substring in series does
    heat    - open-circuit voltage falls ~26 mV per degree C
    series  - 2.2 ohm added in series (a bad joint)

Output: data/solar_data_SIMULATED.csv  (same columns the ESP32 prints)

Usage:
    py -3.12 tools/simulate_data.py
    py -3.12 tools/simulate_data.py --per-class 40 --out data/test.csv
"""

from __future__ import annotations

import argparse
from pathlib import Path

import numpy as np
import pandas as pd

from features import CLASSES, FEATURES, features_from_points

ROOT = Path(__file__).resolve().parents[1]

# ---- panel parameters (6 V / 5 W polycrystalline) ----------------
NVT = 0.55        # lumped thermal voltage of the 12-cell string [V]
VOC_REF = 7.00    # open-circuit voltage at T_REF            [V]
T_REF = 45.0      # reference cell temperature                [C]
IPH_REF = 0.88    # photocurrent at full sun                  [A]
RS0 = 0.55        # series resistance                         [ohm]
RSH0 = 400.0      # shunt resistance                          [ohm]
VOC_TEMPCO = -0.0264   # panel-level Voc tempco             [V/C]

# Real load bank on the bench (config.h LOAD_OHMS): K3 is a 5.6 ohm part,
# not the 6.8 ohm in the blueprint. Keep this in step with the firmware so
# the synthetic sweeps have the same six load points as the real sweep.
LOADS = [3.3, 4.7, 5.6, 10.0, 15.0, 22.0]
LDR_REF = 3000.0       # nominal "clear sun" LDR reading


def i0_for(iph: float, voc: float, rsh: float) -> float:
    return max((iph - voc / rsh) / (np.exp(voc / NVT) - 1.0), 1e-12)


def current_at(v: float, iph: float, i0: float, rs: float, rsh: float) -> float:
    """Solve the single-diode equation implicitly for current."""
    lo, hi = -0.5 * iph, 1.5 * iph
    for _ in range(80):
        mid = 0.5 * (lo + hi)
        vd = v + mid * rs
        f = iph - i0 * (np.exp(min(vd / NVT, 50.0)) - 1.0) - vd / rsh - mid
        if f > 0.0:
            lo = mid
        else:
            hi = mid
    return 0.5 * (lo + hi)


def measure(iph, i0, rs, rsh, cap=None):
    """Return (voltages, currents) at open circuit plus each load."""
    # open circuit: current == 0
    lo, hi = 0.0, VOC_REF * 1.25
    for _ in range(80):
        mid = 0.5 * (lo + hi)
        if current_at(mid, iph, i0, rs, rsh) > 0.0:
            lo = mid
        else:
            hi = mid
    voc = 0.5 * (lo + hi)

    vs, cs = [voc], [0.0]
    for r in LOADS:
        lo, hi = 0.0, voc
        for _ in range(80):
            mid = 0.5 * (lo + hi)
            i_curve = current_at(mid, iph, i0, rs, rsh)
            if cap is not None:
                i_curve = min(i_curve, cap)
            if i_curve - mid / r > 0.0:
                lo = mid
            else:
                hi = mid
        v = 0.5 * (lo + hi)
        i = min(current_at(v, iph, i0, rs, rsh), cap) if cap else current_at(v, iph, i0, rs, rsh)
        vs.append(v)
        cs.append(max(i, 0.0))
    return np.array(vs), np.array(cs)


def make_sample(rng: np.random.Generator, kind: str):
    light = float(np.clip(rng.normal(1.0, 0.02), 0.93, 1.07))
    iph = IPH_REF * light
    rs = RS0
    rsh = RSH0
    temp = rng.normal(45.0, 1.5)
    cap = None

    if kind == "clean":
        pass

    elif kind == "dust":
        sev = rng.uniform(0.78, 0.86)
        iph *= sev
        rsh = 300.0
        temp += 2.0

    elif kind == "shade":
        cap = rng.uniform(0.42, 0.50) * iph

    elif kind == "heat":
        temp = rng.normal(72.0, 2.0)
        iph *= 1.0 + 0.0005 * (temp - T_REF)

    elif kind == "series":
        rs = RS0 + rng.uniform(2.0, 2.4)
        temp += 3.0

    else:
        raise ValueError(f"unknown class {kind}")

    voc_target = VOC_REF + VOC_TEMPCO * (temp - T_REF)
    i0 = i0_for(iph, voc_target, rsh)

    v, i = measure(iph, i0, rs, rsh, cap=cap)

    # measurement noise: a real INA219 is not perfect
    v = np.clip(v + rng.normal(0, 0.004, v.size), 0.0, None)
    i = np.clip(i + rng.normal(0, 0.003, i.size), 0.0, None)
    i[0] = max(0.0, float(rng.normal(0, 0.002)))   # open circuit ~ 0 A

    ldr_raw = int(np.clip(LDR_REF * light + rng.normal(0, 30), 200, 4095))
    light_norm = ldr_raw / LDR_REF

    feat = features_from_points(v, i, temp, light_norm)
    return feat, v, i


def main() -> int:
    ap = argparse.ArgumentParser(description="Generate synthetic I-V sweeps")
    ap.add_argument("--per-class", type=int, default=30)
    ap.add_argument("--out", default=str(ROOT / "data" / "solar_data_SIMULATED.csv"))
    ap.add_argument("--seed", type=int, default=7)
    args = ap.parse_args()

    rng = np.random.default_rng(args.seed)
    rows = []

    for kind in CLASSES:
        for _ in range(args.per_class):
            feat, v, i = make_sample(rng, kind)
            row = {"timestamp_ms": len(rows) * 1000, "label": kind}
            for name, val in zip(FEATURES, feat):
                row[name] = round(float(val), 4)
            row["pred"] = ""
            row["pred_conf"] = ""
            for k in range(v.size):
                row[f"v{k}"] = round(float(v[k]), 6)
                row[f"i{k}"] = round(float(i[k]), 6)
            rows.append(row)

    df = pd.DataFrame(rows).sample(frac=1.0, random_state=args.seed).reset_index(drop=True)

    out = Path(args.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    df.to_csv(out, index=False)

    print("=" * 68)
    print("  WARNING: THIS IS SYNTHETIC DATA GENERATED FROM A MODEL.")
    print("  It exists to test the code. Do not put it on a poster.")
    print("=" * 68)
    print(f"wrote {len(df)} rows -> {out}")
    print("\nrows per class:")
    print(df["label"].value_counts().to_string())
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
