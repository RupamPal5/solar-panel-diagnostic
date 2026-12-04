"""Shared feature extraction — the single Python source of truth.

These formulas MUST match firmware/solar_diagnostic/features.h exactly.
If they drift apart, the model is trained on one thing and runs on another.

Feature order:
    0 voc          open-circuit voltage            [V]
    1 isc          short-circuit current            [A]
    2 pmax_norm    max power / light level          [W]
    3 ff           fill factor = pmax/(voc*isc)     [-]
    4 rs_norm      series resistance, normalised    [-]
    5 rsh_norm     shunt resistance, normalised     [-]
    6 step_ratio   biggest relative current step    [-]
    7 temp_c       panel temperature                [C]
    8 light_norm   light level / reference          [-]
"""

from __future__ import annotations

import numpy as np

FEATURES = [
    "voc",
    "isc",
    "pmax_norm",
    "ff",
    "rs_norm",
    "rsh_norm",
    "step_ratio",
    "temp_c",
    "light_norm",
]

CLASSES = ["clean", "dust", "shade", "heat", "series"]


def _div(a, b, fallback=0.0):
    b = np.asarray(b, dtype=float)
    a = np.asarray(a, dtype=float)
    out = np.full(np.broadcast(a, b).shape, float(fallback))
    np.divide(a, b, out=out, where=np.abs(b) > 1e-9)
    return out


def features_from_points(v, i, temp_c, light_norm):
    """Compute the 9 model features from one sweep.

    v, i : arrays of voltage [V] and current [A], any order
    temp_c : panel temperature, use NaN if unknown
    light_norm : light reading divided by the clean-sun reference
    """
    v = np.asarray(v, dtype=float)
    i = np.asarray(i, dtype=float)
    n = v.size

    voc = float(np.max(v))
    isc = float(np.max(i))
    p = v * i
    pmax = float(np.max(p))

    order = np.argsort(v)
    sv, si = v[order], i[order]

    # series resistance: dV/dI across the two points nearest Voc that
    # still carry current
    rs = np.nan
    cand = [k for k in range(n - 1, -1, -1) if si[k] > 0.05 * isc]
    if len(cand) >= 2:
        a, b = cand[0], cand[1]
        dv = sv[b] - sv[a]
        di = si[b] - si[a]
        if di > 1e-3:
            rs = abs(dv / di)

    # shunt resistance: dV/dI near short circuit
    rsh = np.nan
    cand = [k for k in range(n) if sv[k] > 0.02 * voc]
    if len(cand) >= 2:
        a, b = cand[0], cand[1]
        dv = sv[b] - sv[a]
        di = si[a] - si[b]
        if di > 1e-3:
            rsh = abs(dv / di)

    # biggest sudden current drop while still on the flat part
    step = 0.0
    for k in range(n - 1):
        if si[k] <= 0.20 * isc:
            continue
        drop = (si[k] - si[k + 1]) / max(isc, 1e-6)
        step = max(step, float(drop))

    # a missing reading becomes a number, never NaN: NaN compares false
    # with everything, which would take a branch for the wrong reason
    rs = 0.0 if not np.isfinite(rs) else float(rs)
    rsh = 0.0 if not np.isfinite(rsh) else float(rsh)
    temp = float(temp_c)
    if not np.isfinite(temp):
        temp = -999.0

    r_base = float(_div(voc, isc, 0.0))
    light = max(float(light_norm), 0.05)

    return np.array(
        [
            voc,
            isc,
            pmax / light,
            float(_div(pmax, voc * isc, 0.0)),
            float(_div(rs, r_base, 0.0)),
            float(_div(rsh, r_base, 0.0)),
            step,
            temp,
            float(light_norm),
        ],
        dtype=float,
    )
