#!/usr/bin/env python3
"""Draw the I-V and P-V curves for every class in a sweep CSV.

These two figures are the ones that go on the poster: they show, at a
glance, that each fault has its own shape.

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


def point_columns(df: pd.DataFrame):
    idx = sorted(int(m.group(1)) for m in (re.fullmatch(r"v(\d+)", c) for c in df.columns) if m)
    return [f"v{k}" for k in idx], [f"i{k}" for k in idx]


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

    present = [c for c in CLASSES if c in set(df["label"])]

    fig1, ax1 = plt.subplots(figsize=(7.5, 5.0))
    fig2, ax2 = plt.subplots(figsize=(7.5, 5.0))

    for label in present:
        sub = df[df["label"] == label]
        # align every sweep: sort each row by voltage before averaging
        vs, iss = [], []
        for _, row in sub.iterrows():
            v = row[vcols].to_numpy(dtype=float)
            i = row[icols].to_numpy(dtype=float)
            order = np.argsort(v)
            vs.append(v[order])
            iss.append(i[order])
        v = np.mean(vs, axis=0)
        i = np.mean(iss, axis=0)

        ax1.plot(v, i, "o-", color=COLORS.get(label, "gray"), label=label, lw=2, ms=5)
        ax2.plot(v, v * i, "o-", color=COLORS.get(label, "gray"), label=label, lw=2, ms=5)

    ax1.set_xlabel("Panel voltage (V)")
    ax1.set_ylabel("Current (A)")
    ax1.set_title("I-V curve by condition")
    ax1.grid(alpha=0.3)
    ax1.legend()
    fig1.tight_layout()
    p1 = outdir / "iv_curves.png"
    fig1.savefig(p1, dpi=200)
    plt.close(fig1)

    ax2.set_xlabel("Panel voltage (V)")
    ax2.set_ylabel("Power (W)")
    ax2.set_title("P-V curve by condition")
    ax2.grid(alpha=0.3)
    ax2.legend()
    fig2.tight_layout()
    p2 = outdir / "pv_curves.png"
    fig2.savefig(p2, dpi=200)
    plt.close(fig2)

    print(f"wrote {p1}")
    print(f"wrote {p2}")
    if "SIMULATED" in path.name.upper():
        print("NOTE: these curves come from synthetic data.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
