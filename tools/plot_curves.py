#!/usr/bin/env python3
"""Draw the I-V and P-V curves for every class in a sweep CSV.

These figures go on the poster: they show, at a glance, that each fault has
its own shape. Outputs:
    iv_curves.png / pv_curves.png   all classes on one chart
    curve_<label>.png               one small two-panel chart per condition
                                    (clean, dust, shade, heat, series)

Usage:
    py -3.12 tools/plot_curves.py                      # real data
    py -3.12 tools/plot_curves.py data/solar_data_SIMULATED.csv
"""

from __future__ import annotations

import argparse
import re
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np
import pandas as pd

from features import CLASSES

ROOT = Path(__file__).resolve().parents[1]

COLORS = {
    "clean": "#1b7f3b",
    "dust": "#c9861a",
    "shade": "#2c5f9e",
    "heat": "#b4342a",
    "series": "#6b3fa0",
}

LEGEND = {
    "clean": "clean",
    "dust": "dust",
    "shade": "shade",
    "heat": "heat",
    "series": "series (bad joint)",
}


def point_columns(df: pd.DataFrame):
    idx = sorted(int(m.group(1)) for m in (re.fullmatch(r"v(\d+)", c) for c in df.columns) if m)
    return [f"v{k}" for k in idx], [f"i{k}" for k in idx]


def mean_curve(sub: pd.DataFrame, vcols, icols):
    """Align every sweep by voltage, then average point by point."""
    vs, iss = [], []
    for _, row in sub.iterrows():
        v = row[vcols].to_numpy(dtype=float)
        i = row[icols].to_numpy(dtype=float)
        order = np.argsort(v)
        vs.append(v[order])
        iss.append(i[order])
    return np.mean(vs, axis=0), np.mean(iss, axis=0)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("csv", nargs="?", default=str(ROOT / "data" / "solar_data.csv"))
    ap.add_argument("--outdir", default=str(ROOT / "figures"))
    args = ap.parse_args()

    path = Path(args.csv)
    if not path.exists():
        print(f"no such file: {path}")
        return 1

    df = pd.read_csv(path)
    if "label" not in df.columns:
        print("CSV has no 'label' column")
        return 1

    vcols, icols = point_columns(df)
    if not vcols:
        print("CSV has no v0/i0 point columns")
        return 1

    outdir = Path(args.outdir)
    outdir.mkdir(parents=True, exist_ok=True)

    simulated = "SIMULATED" in path.name.upper()
    suffix = " (SIMULATED)" if simulated else ""
    present = [c for c in CLASSES if c in set(df["label"])]
    written = []

    # ---- all classes together ------------------------------------
    fig1, ax1 = plt.subplots(figsize=(7.5, 5.0))
    fig2, ax2 = plt.subplots(figsize=(7.5, 5.0))

    curves = {}
    for label in present:
        v, i = mean_curve(df[df["label"] == label], vcols, icols)
        curves[label] = (v, i)
        name = LEGEND.get(label, label)
        ax1.plot(v, i, "o-", color=COLORS.get(label, "gray"), label=name, lw=2, ms=5)
        ax2.plot(v, v * i, "o-", color=COLORS.get(label, "gray"), label=name, lw=2, ms=5)

    ax1.set_xlabel("Panel voltage (V)")
    ax1.set_ylabel("Current (A)")
    ax1.set_title("I-V curve by condition" + suffix)
    ax1.grid(alpha=0.3)
    ax1.legend()
    fig1.tight_layout()
    p1 = outdir / "iv_curves.png"
    fig1.savefig(p1, dpi=200)
    plt.close(fig1)
    written.append(p1)

    ax2.set_xlabel("Panel voltage (V)")
    ax2.set_ylabel("Power (W)")
    ax2.set_title("P-V curve by condition" + suffix)
    ax2.grid(alpha=0.3)
    ax2.legend()
    fig2.tight_layout()
    p2 = outdir / "pv_curves.png"
    fig2.savefig(p2, dpi=200)
    plt.close(fig2)
    written.append(p2)

    # ---- one chart per condition ---------------------------------
    for label in present:
        v, i = curves[label]
        p = v * i
        k = int(np.argmax(p))
        color = COLORS.get(label, "gray")
        name = LEGEND.get(label, label)

        fig, (a1, a2) = plt.subplots(1, 2, figsize=(10.0, 4.2))
        a1.plot(v, i, "o-", color=color, lw=2, ms=5)
        a1.set_xlabel("Panel voltage (V)")
        a1.set_ylabel("Current (A)")
        a1.set_title("I-V")
        a1.grid(alpha=0.3)

        a2.plot(v, p, "o-", color=color, lw=2, ms=5)
        a2.plot([v[k]], [p[k]], "o", mfc="none", mec="#c5221f", ms=12, mew=2)
        a2.set_ylim(0.0, float(np.max(p)) * 1.22 + 1e-9)
        a2.annotate(f"Pmax {p[k]:.2f} W", (v[k], p[k]), textcoords="offset points",
                    xytext=(0, 10), ha="center", fontsize=9, color="#c5221f")
        a2.set_xlabel("Panel voltage (V)")
        a2.set_ylabel("Power (W)")
        a2.set_title("P-V")
        a2.grid(alpha=0.3)

        fig.suptitle(f"{name} \u2014 mean of {int((df['label'] == label).sum())} sweeps{suffix}")
        fig.tight_layout()
        pc = outdir / f"curve_{label}.png"
        fig.savefig(pc, dpi=200)
        plt.close(fig)
        written.append(pc)

    for p in written:
        print(f"wrote {p}")
    if simulated:
        print("NOTE: these curves come from synthetic data.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
