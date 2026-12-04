#!/usr/bin/env python3
"""Train and compare three decision methods on real panel sweeps.

The experiment this script runs
-------------------------------
    Q1  DETECTION : is the panel faulty at all?          (binary)
    Q2  DIAGNOSIS : which of the five faults is it?      (5 classes)

    Methods compared:
        1. THRESHOLD  - power below a cut-off => faulty.
                        The method cheap commercial monitors use.
                        It cannot answer Q2 at all. That is the point.
        2. RULES      - hand-written physical rules.
        3. TREE       - small decision tree, exported to C for the ESP32.
        4. FOREST     - random forest, upper bound / sanity check.

Every method is fitted on the training folds only, then scored on the
held-out fold. Nothing is tuned on the test data, so the comparison is
honest.

Outputs
-------
    data/../figures/confusion_matrices.png
    data/../figures/method_comparison.png
    firmware/solar_diagnostic/model.h      (the deployed model)
    reports/model_report.txt

Usage:
    py -3.12 tools/analyze.py
    py -3.12 tools/analyze.py data/solar_data_SIMULATED.csv
    py -3.12 tools/analyze.py --max-depth 4
"""

from __future__ import annotations

import argparse
import re
from datetime import date
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np
import pandas as pd
from sklearn.ensemble import RandomForestClassifier
from sklearn.metrics import (
    accuracy_score,
    balanced_accuracy_score,
    classification_report,
    confusion_matrix,
)
from sklearn.model_selection import StratifiedKFold
from sklearn.tree import DecisionTreeClassifier, export_text

from features import CLASSES, FEATURES, features_from_points

ROOT = Path(__file__).resolve().parents[1]
DEFAULT_CSV = ROOT / "data" / "solar_data.csv"
FIGDIR = ROOT / "figures"
REPDIR = ROOT / "reports"
MODEL_H = ROOT / "firmware" / "solar_diagnostic" / "model.h"

# ---- rule thresholds (tuned by hand, deliberately simple) ---------
HEAT_DELTA_C = 12.0     # degrees above the clean median => heat
SERIES_FACTOR = 1.7     # rs_norm above this x clean median => bad joint
STEP_ABS = 0.06         # absolute current step that means shading
STEP_FACTOR = 2.0
DUST_FACTOR = 0.88      # pmax_norm below this x clean median => dust


# ==================================================================
#  Loading
# ==================================================================
def point_columns(df: pd.DataFrame):
    idx = sorted(
        int(m.group(1)) for m in (re.fullmatch(r"v(\d+)", c) for c in df.columns) if m
    )
    return [f"v{k}" for k in idx], [f"i{k}" for k in idx]


def load(path: Path):
    if not path.exists():
        raise SystemExit(
            f"no data file at {path}\n"
            "Collect sweeps from the ESP32 and save the serial output as CSV,\n"
            "or try the pipeline first with:\n"
            "    py -3.12 tools/simulate_data.py\n"
            "    py -3.12 tools/analyze.py data/solar_data_SIMULATED.csv"
        )

    df = pd.read_csv(path)
    missing = [c for c in ["label"] + FEATURES if c not in df.columns]
    if missing:
        raise SystemExit(f"{path} is missing columns: {missing}")

    df["label"] = df["label"].astype(str).str.strip().str.lower()
    unknown = sorted(set(df["label"]) - set(CLASSES))
    if unknown:
        print(f"! ignoring rows with unknown labels: {unknown}")
        df = df[df["label"].isin(CLASSES)].copy()

    for c in FEATURES:
        df[c] = pd.to_numeric(df[c], errors="coerce")

    # a sweep with no voltage or no current is a wiring fault, not data --
    # and a missing reading must be dropped, never median-filled, or a dead
    # sensor quietly becomes a training example
    bad = (
        ~np.isfinite(df["voc"])
        | ~np.isfinite(df["isc"])
        | (df["voc"] <= 0.5)
        | (df["isc"] <= 0.0)
    )
    if bad.any():
        print(f"! dropping {int(bad.sum())} rows with no usable voltage/current")
        df = df[~bad].copy()

    return df.reset_index(drop=True)


def integrity_check(df: pd.DataFrame) -> None:
    """Recompute the features from the raw points and compare.

    If the chip's maths and the training maths disagree, every result
    after this is fiction. So we check instead of assuming.
    """
    vcols, icols = point_columns(df)
    if not vcols:
        print("! no raw point columns -- cannot verify feature maths")
        return

    worst = np.zeros(len(FEATURES))
    rows = 0
    for _, row in df.iterrows():
        v = row[vcols].to_numpy(dtype=float)
        i = row[icols].to_numpy(dtype=float)
        if not np.isfinite(v).all() or not np.isfinite(i).all():
            continue
        temp = row["temp_c"]
        light = row["light_norm"]
        if not np.isfinite(light):
            light = 1.0
        rebuilt = features_from_points(v, i, temp, light)
        reported = row[FEATURES].to_numpy(dtype=float)
        for k in range(len(FEATURES)):
            a, b = rebuilt[k], reported[k]
            if not (np.isfinite(a) and np.isfinite(b)):
                continue
            scale = max(abs(a), abs(b), 1e-6)
            worst[k] = max(worst[k], abs(a - b) / scale)
        rows += 1

    if rows == 0:
        print("! could not verify feature maths (no complete rows)")
        return

    # The slope-derived features are differences of nearby points, so the
    # CSV's 4-decimal rounding is amplified in them. Direct readings get a
    # tight tolerance; slopes get a wider one or they cry wolf.
    loose = {"rs_norm", "rsh_norm", "step_ratio"}
    offenders = []
    for k, name in enumerate(FEATURES):
        limit = 0.08 if name in loose else 0.02
        if worst[k] > limit:
            offenders.append((name, worst[k], limit))

    if offenders:
        print("! FEATURE MISMATCH between raw points and reported features:")
        for name, d, lim in offenders:
            print(f"    {name:<12} worst relative difference {d:.1%} (limit {lim:.0%})")
        print("  The firmware and tools/features.py disagree. Fix before trusting results.")
    else:
        print(f"data integrity OK: features reproduce from raw points "
              f"({rows} rows, worst {worst.max():.2%})")


# ==================================================================
#  The three decision methods
# ==================================================================
def fit_threshold(pmax_norm: np.ndarray, is_fault: np.ndarray) -> float:
    """Pick the power cut-off that best separates faulty from clean,
    scored on balanced accuracy so both classes count."""
    best_cut, best_score = float(np.median(pmax_norm)), -1.0
    for cut in np.unique(pmax_norm):
        pred = pmax_norm < cut
        if pred.all() or (~pred).all():
            continue
        score = balanced_accuracy_score(is_fault, pred)
        if score > best_score:
            best_score, best_cut = score, float(cut)
    return best_cut


def fit_rules(X: np.ndarray, y: np.ndarray) -> dict | None:
    clean = X[y == CLASSES.index("clean")]
    if len(clean) == 0:
        return None
    return {"median": np.median(clean, axis=0)}


def predict_rules(model: dict, X: np.ndarray) -> np.ndarray:
    med = model["median"]
    out = []
    for row in X:
        voc, isc, pmax_n, ff, rs_n, rsh_n, step, temp, light = row
        if temp > med[7] + HEAT_DELTA_C:
            out.append("heat")
        elif rs_n > 0 and rs_n > SERIES_FACTOR * med[4]:
            out.append("series")
        elif step > max(STEP_ABS, STEP_FACTOR * med[6]):
            out.append("shade")
        elif pmax_n < DUST_FACTOR * med[2]:
            out.append("dust")
        else:
            out.append("clean")
    return np.array(out)


def cross_validate(X: np.ndarray, y: np.ndarray, max_depth: int):
    counts = np.bincount(y, minlength=len(CLASSES))
    n_splits = int(min(5, counts[counts > 0].min()))
    if n_splits < 2:
        raise SystemExit("need at least 2 samples per class to cross-validate")

    skf = StratifiedKFold(n_splits=n_splits, shuffle=True, random_state=0)
    methods = ["threshold", "rules", "tree", "forest"]
    oof = {m: np.empty(len(y), dtype=object) for m in methods}
    cuts = []

    for train_idx, test_idx in skf.split(X, y):
        Xtr, Xte = X[train_idx], X[test_idx]
        ytr, yte = y[train_idx], y[test_idx]

        is_fault = ytr != CLASSES.index("clean")
        cut = fit_threshold(Xtr[:, FEATURES.index("pmax_norm")], is_fault)
        cuts.append(cut)
        pf = Xte[:, FEATURES.index("pmax_norm")] < cut
        oof["threshold"][test_idx] = np.where(pf, "fault", "clean")

        rules = fit_rules(Xtr, ytr)
        if rules is None:
            oof["rules"][test_idx] = CLASSES[int(np.bincount(ytr).argmax())]
        else:
            oof["rules"][test_idx] = predict_rules(rules, Xte)

        tree = DecisionTreeClassifier(max_depth=max_depth, min_samples_leaf=2,
                                      random_state=0)
        tree.fit(Xtr, ytr)
        oof["tree"][test_idx] = tree.predict(Xte)

        forest = RandomForestClassifier(n_estimators=200, min_samples_leaf=2,
                                        random_state=0)
        forest.fit(Xtr, ytr)
        oof["forest"][test_idx] = forest.predict(Xte)

    return oof, n_splits, cuts


# ==================================================================
#  Export the tree to C
# ==================================================================
def tree_to_c(clf: DecisionTreeClassifier) -> str:
    t = clf.tree_
    lines: list[str] = []

    def rec(node: int, depth: int) -> None:
        pad = "  " * depth
        if t.children_left[node] == -1:
            counts = t.value[node][0]
            total = float(counts.sum())
            k = int(np.argmax(counts)) if total > 0 else 0
            conf = float(counts[k] / total) if total > 0 else 0.0
            lines.append(f"{pad}*conf = {conf:.3f}f; return {k};")
            return
        f = int(t.feature[node])
        thr = float(t.threshold[node])
        lines.append(f"{pad}if (f[{f}] <= {thr:.6f}f) {{")
        rec(int(t.children_left[node]), depth + 1)
        lines.append(f"{pad}}} else {{")
        rec(int(t.children_right[node]), depth + 1)
        lines.append(f"{pad}}}")

    rec(0, 1)
    return "\n".join(lines)


def write_model_h(clf: DecisionTreeClassifier, meta: dict) -> None:
    names = ", ".join(f'"{c}"' for c in CLASSES)
    feature_lines = "\n".join(f"//    f[{k}] {name}" for k, name in enumerate(FEATURES))
    body = tree_to_c(clf)

    text = f"""#pragma once
// ============================================================
//  GENERATED FILE -- do not edit by hand.
//  Produced by tools/analyze.py on {date.today().isoformat()}
//
//  dataset      : {meta['dataset']}
//  samples      : {meta['samples']}
//  cv accuracy  : {meta['cv_accuracy']:.1%} (5-class, cross-validated)
//  tree depth   : {meta['depth']}
//
//  Feature order (must match features.h):
{feature_lines}
// ============================================================

#include <stdint.h>

#define MODEL_NUM_CLASSES {len(CLASSES)}
#define MODEL_FEATURE_COUNT {len(FEATURES)}

static const char* const MODEL_CLASS_NAMES[MODEL_NUM_CLASSES] = {{ {names} }};

static inline const char* model_class_name(int8_t id) {{
  if (id < 0 || id >= MODEL_NUM_CLASSES) return "none";
  return MODEL_CLASS_NAMES[id];
}}

static inline int8_t model_predict(const float* f, float* conf) {{
  float local = 0.0f;
  if (!conf) conf = &local;
  *conf = 0.0f;
{body}
  return -1;   // unreachable
}}
"""
    MODEL_H.write_text(text, encoding="utf-8", newline="\n")
    print(f"wrote {MODEL_H}")


# ==================================================================
#  Reporting
# ==================================================================
def save_fig(fig, path: Path) -> None:
    """Save, but never die on it.

    On Windows an image open in Photos locks the file. Losing the whole
    run -- after the training, before the model export -- because a
    figure could not be written would be a silly way to lose an evening.
    """
    try:
        fig.savefig(path, dpi=200)
        print(f"wrote {path}")
    except OSError as exc:
        print(f"! could not write {path}: {exc}")
        print("  if it is open in another program, close it and run again")
    finally:
        plt.close(fig)


def plot_confusions(results: dict, outdir: Path) -> None:
    names = ["rules", "tree", "forest"]
    fig, axes = plt.subplots(1, 3, figsize=(15, 4.4))
    for ax, name in zip(axes, names):
        m = confusion_matrix(results[name]["y"], results[name]["pred"],
                             labels=list(range(len(CLASSES))))
        im = ax.imshow(m, cmap="Blues")
        ax.set_xticks(range(len(CLASSES)))
        ax.set_yticks(range(len(CLASSES)))
        ax.set_xticklabels(CLASSES, rotation=45, ha="right")
        ax.set_yticklabels(CLASSES)
        ax.set_xlabel("predicted")
        ax.set_ylabel("actual")
        ax.set_title(f"{name}  ({results[name]['diagnose_acc']:.0%})")
        for a in range(m.shape[0]):
            for b in range(m.shape[1]):
                ax.text(b, a, str(m[a, b]), ha="center", va="center",
                        color="white" if m[a, b] > m.max() * 0.55 else "black")
        fig.colorbar(im, ax=ax, fraction=0.046, pad=0.04)
    fig.tight_layout()
    save_fig(fig, outdir / "confusion_matrices.png")


def plot_comparison(results: dict, outdir: Path) -> None:
    names = ["threshold", "rules", "tree", "forest"]
    det = [results[n]["detect_acc"] for n in names]
    dia = [results[n]["diagnose_acc"] for n in names]
    x = np.arange(len(names))
    fig, ax = plt.subplots(figsize=(8, 4.6))
    ax.bar(x - 0.2, det, 0.4, label="Detect fault (binary)", color="#2c5f9e")
    bars = ax.bar(x + 0.2, dia, 0.4, label="Name the fault (5-class)", color="#c9861a")
    for b in bars:
        h = b.get_height()
        if h == 0:
            ax.text(b.get_x() + b.get_width() / 2, 0.02, "n/a",
                    ha="center", va="bottom", fontsize=9)
    ax.set_xticks(x)
    ax.set_xticklabels(names)
    ax.set_ylim(0, 1.05)
    ax.set_ylabel("accuracy")
    ax.set_title("Method comparison on held-out data")
    ax.legend(loc="lower right")
    ax.grid(axis="y", alpha=0.3)
    fig.tight_layout()
    save_fig(fig, outdir / "method_comparison.png")


def main() -> int:
    ap = argparse.ArgumentParser(description="Train and compare fault classifiers")
    ap.add_argument("csv", nargs="?", default=str(DEFAULT_CSV))
    ap.add_argument("--max-depth", type=int, default=5)
    args = ap.parse_args()

    path = Path(args.csv)
    df = load(path)

    if len(df) < 20:
        print(f"! only {len(df)} usable rows. Collect more before believing anything.")

    counts = df["label"].value_counts()
    print(f"loaded {path}")
    print(f"  rows: {len(df)}")
    for c in CLASSES:
        print(f"    {c:<8} {int(counts.get(c, 0))}")

    thin = [c for c in CLASSES if int(counts.get(c, 0)) < 10]
    if thin:
        print(f"! fewer than 10 samples for: {thin}. Accuracy will be unreliable.")

    integrity_check(df)

    X = df[FEATURES].to_numpy(dtype=float)
    if not np.isfinite(X).all():
        # only reachable when one sensor died mid-session
        med = np.nanmedian(X, axis=0)
        med = np.where(np.isfinite(med), med, 0.0)
        X = np.where(np.isfinite(X), X, med)

    y = np.array([CLASSES.index(v) for v in df["label"]])

    oof, n_splits, cuts = cross_validate(X, y, args.max_depth)
    print(f"\ncross-validation: {n_splits}-fold stratified, fitted per fold")
    print(f"  power cut-off chosen per fold: "
          f"{np.mean(cuts):.2f} (pmax_norm)")

    is_fault_true = y != CLASSES.index("clean")
    results = {}
    for name in ["threshold", "rules", "tree", "forest"]:
        raw = np.asarray(oof[name], dtype=object)

        if name == "threshold":
            # this method has only two words in its vocabulary
            pred_fault = raw == "fault"
            pred_ids = None
            dia_acc = 0.0
        else:
            # sklearn returns integer class ids; turn them into names
            names_pred = np.array(
                [CLASSES[int(p)] if isinstance(p, (int, np.integer)) else str(p)
                 for p in raw],
                dtype=object,
            )
            pred_fault = names_pred != "clean"
            pred_ids = [CLASSES.index(p) for p in names_pred]
            dia_acc = accuracy_score(y, pred_ids)

        results[name] = {
            "pred": pred_ids,
            "y": y,
            "diagnose_acc": dia_acc,
            "detect_acc": accuracy_score(is_fault_true, pred_fault),
            "pred_fault": pred_fault,
        }

    # -------- the table -------------------------------------------
    print("\n" + "=" * 66)
    print("  RESULTS  (held-out folds)")
    print("=" * 66)
    print(f"  {'method':<12}{'detect fault':>14}{'name the fault':>17}")
    print("  " + "-" * 64)
    for name in ["threshold", "rules", "tree", "forest"]:
        r = results[name]
        dia = "n/a" if name == "threshold" else f"{r['diagnose_acc']:.1%}"
        print(f"  {name:<12}{r['detect_acc']:>13.1%} {dia:>16}")
    print("=" * 66)
    print("  'detect fault' is the honest head-to-head: every method can")
    print("  answer it. 'name the fault' is the question only rules and")
    print("  a model can answer -- the threshold has no vocabulary for it.")
    print("=" * 66)

    # -------- missed faults, the number that matters ---------------
    for name in ["threshold", "rules", "tree", "forest"]:
        rf = results[name]["pred_fault"]
        missed = int(np.sum(is_fault_true & ~rf))
        total_faults = int(is_fault_true.sum())
        print(f"  {name:<12} missed {missed}/{total_faults} faults "
              f"({missed / max(total_faults, 1):.0%})")

    print("\nper-class detail (tree):")
    print(classification_report(y, results["tree"]["pred"], labels=range(len(CLASSES)),
                                target_names=CLASSES, zero_division=0, digits=3))

    FIGDIR.mkdir(parents=True, exist_ok=True)
    REPDIR.mkdir(parents=True, exist_ok=True)
    plot_confusions(results, FIGDIR)
    plot_comparison(results, FIGDIR)

    # -------- final model on all data ------------------------------
    tree = DecisionTreeClassifier(max_depth=args.max_depth, min_samples_leaf=2,
                                  random_state=0)
    tree.fit(X, y)
    forest = RandomForestClassifier(n_estimators=200, min_samples_leaf=2,
                                    random_state=0)
    forest.fit(X, y)

    print("\nlearned tree (this is what runs on the ESP32):")
    print(export_text(tree, feature_names=FEATURES, decimals=3))

    print("feature importance (forest):")
    order = np.argsort(forest.feature_importances_)[::-1]
    for k in order:
        print(f"    {FEATURES[k]:<12} {forest.feature_importances_[k]:.3f}")

    report = []
    report.append(f"dataset: {path}")
    report.append(f"samples: {len(df)}")
    report.append(f"cross-validation: {n_splits}-fold stratified")
    report.append("")
    report.append(f"{'method':<12}{'detect fault':>14}{'name the fault':>17}")
    for name in ["threshold", "rules", "tree", "forest"]:
        r = results[name]
        dia = "n/a" if name == "threshold" else f"{r['diagnose_acc']:.1%}"
        report.append(f"{name:<12}{r['detect_acc']:>13.1%} {dia:>16}")
    report.append("")
    report.append(classification_report(y, results["tree"]["pred"],
                                        labels=range(len(CLASSES)),
                                        target_names=CLASSES, zero_division=0))
    (REPDIR / "model_report.txt").write_text("\n".join(report), encoding="utf-8")
    print(f"wrote {REPDIR / 'model_report.txt'}")

    # Never let a synthetic model silently become the deployed one.
    if "simulated" in path.name.lower():
        print("\n! synthetic data: model.h left untouched.")
        print("  Re-run on your real CSV to produce the deployed model.")
    else:
        write_model_h(tree, {
            "dataset": str(path.name),
            "samples": len(df),
            "cv_accuracy": results["tree"]["diagnose_acc"],
            "depth": args.max_depth,
        })
        print("\nNext: re-flash the ESP32. It will now name faults on-device.")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
