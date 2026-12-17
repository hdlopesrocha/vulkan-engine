#!/usr/bin/env python3
"""Generate the iteration-4 report charts from the parsed CSVs."""
import csv
import os

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import matplotlib.ticker as mticker
import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(
    os.path.abspath(__file__)))))
DATA = os.path.join(ROOT, "docs", "renderdoc", "data", "iteration4")
OUT = os.path.join(ROOT, "docs", "renderdoc", "figures", "iteration4")
os.makedirs(OUT, exist_ok=True)

NAMES = ("main_default main_cork main_notrees test_default lisbon_default "
         "lisbon_notrees madeira_default madeira_notrees").split()
LABELS = ("Main default|Main cork|Main no trees|Test|Lisbon default|"
          "Lisbon no trees|Madeira default|Madeira no trees").split("|")
CASES = list(zip(NAMES, LABELS))

plt.rcParams.update({
    "font.size": 9, "axes.titlesize": 10.5, "axes.labelsize": 9,
    "legend.fontsize": 8, "xtick.labelsize": 8, "ytick.labelsize": 8,
    "figure.dpi": 160, "savefig.dpi": 160, "savefig.bbox": "tight",
    "figure.facecolor": "white", "axes.facecolor": "white",
    "savefig.facecolor": "white", "text.usetex": False,
})

C_TRAV = "#0072B2"
C_SOLID = "#E69F00"
C_VEG = C_FOREST = "#009E73"
C_SKY = "#56B4E9"
C_POST = "#CC79A7"

def read_csv(name):
    path = os.path.join(DATA, name)
    if not os.path.exists(path):
        print("warning: missing", path)
        return []
    with open(path, newline="") as handle:
        return list(csv.DictReader(handle))

def f(row, key):
    try:
        return float(row.get(key))
    except (TypeError, ValueError):
        return None

SUMMARY = {r["case"]: r for r in read_csv("summary.csv")}
LOAD = {r["case"]: r for r in read_csv("load_phases.csv")}
FRAMES = {r["case"]: r for r in read_csv("frame_stats.csv")}
AB = {r["case"]: r for r in read_csv("ab_cases.csv")}
for _case, _label in CASES:
    if _case not in SUMMARY:
        print("warning: %s missing from summary.csv; skipped" % _case)

def pick(getter, predicate, need):
    rows = [(case, label, getter[case]) for case, label in CASES
            if case in getter and predicate(getter[case])]
    for case, _label in CASES:
        if case in getter and not predicate(getter[case]):
            print("warning: %s lacks %s; skipped" % (case, need))
    return rows

def finish(fig, name):
    fig.tight_layout()
    fig.savefig(os.path.join(OUT, name))
    plt.close(fig)

def gpu_budget():
    rows = pick(SUMMARY, lambda r: (f(r, "gpu_ms") or 0) > 0, "gpu_ms")
    if not rows:
        return
    y = np.arange(len(rows))
    parts = [
        ("traversal", "traversal_ms", C_TRAV),
        ("solid / shading", "solid_ms", C_SOLID),
        ("vegetation", "veg_ms", C_VEG), ("sky", "sky_ms", C_SKY),
        ("post", "post_ms", C_POST)]
    fig, ax = plt.subplots(figsize=(8.4, 4.5))
    left = np.zeros(len(rows))
    for name, key, color in parts:
        values = np.array([f(row, key) or 0.0 for _c, _l, row in rows])
        ax.barh(y, values, left=left, color=color, label=name,
                edgecolor="white", linewidth=0.5)
        left += values
    totals = np.array([f(row, "gpu_ms") for _c, _l, row in rows])
    for i, total in enumerate(totals):
        ax.text(max(left[i], total) + 2.0, i, "%.1f ms" % total,
                va="center", fontsize=8)
    ax.set_yticks(y, [p[1] for p in rows])
    ax.invert_yaxis()
    ax.set_xlabel("GPU milliseconds per frame ([Bench] steady-state average)")
    ax.set_title("Steady-state GPU frame budget by pass")
    ax.set_xlim(0, max(float(totals.max()), float(left.max())) * 1.18)
    ax.grid(axis="x", alpha=0.25)
    ax.set_axisbelow(True)
    ax.legend(ncol=5, loc="upper center", bbox_to_anchor=(0.5, -0.16),
              frameon=False)
    finish(fig, "gpu_budget.png")

def cpu_budget():
    rows = pick(SUMMARY, lambda r: all(f(r, k) is not None for k in
                                       ("cpu_update_ms", "cpu_record_ms",
                                        "gpu_ms")), "CPU/GPU budget")
    if not rows:
        return
    x = np.arange(len(rows))
    width = 0.26
    update = np.array([f(row, "cpu_update_ms") for _c, _l, row in rows])
    record = np.array([f(row, "cpu_record_ms") for _c, _l, row in rows])
    gpu = np.array([f(row, "gpu_ms") for _c, _l, row in rows])
    fig, ax = plt.subplots(figsize=(8.4, 4.5))
    bars = [
        (x - width, update, "cpu_update", C_TRAV),
        (x, record, "cpu_record", C_SOLID),
        (x + width, gpu, "GPU total", C_POST),
    ]
    for offset, values, name, color in bars:
        ax.bar(offset, values, width, color=color, label=name,
               edgecolor="white", linewidth=0.4)
        for xi, value in zip(offset, values):
            ax.text(xi, value * 1.08, "%.1f" % value, ha="center",
                    va="bottom", fontsize=6.5, rotation=90)
    ax.set_xticks(x, [p[1] for p in rows], rotation=20, ha="right")
    ax.set_yscale("log")
    ax.set_ylim(0.2, max(float(gpu.max()), float(record.max())) * 2.4)
    ax.set_ylabel("milliseconds per frame (log scale)")
    ax.set_title("CPU update/record vs total GPU time")
    ax.grid(axis="y", which="major", alpha=0.25)
    ax.grid(axis="y", which="minor", alpha=0.10)
    ax.set_axisbelow(True)
    ax.legend(frameon=False, ncol=3, loc="upper center",
              bbox_to_anchor=(0.5, -0.28))
    finish(fig, "cpu_budget.png")

def scene_load():
    pairs = [("Main", "main_default", "main_notrees"),
             ("Lisbon", "lisbon_default", "lisbon_notrees"),
             ("Madeira", "madeira_default", "madeira_notrees")]
    rows = []
    for label, with_case, without_case in pairs:
        with_row, without_row = LOAD.get(with_case), LOAD.get(without_case)
        if (with_row is None or without_row is None or
                f(with_row, "load_ms") is None or f(without_row, "load_ms") is None):
            print("warning: %s load pair missing; skipped" % label)
            continue
        rows.append((label, f(with_row, "load_ms"), f(without_row, "load_ms"),
                     f(with_row, "forest_ms") or 0.0))
    if not rows:
        return
    labels = [row[0] for row in rows]
    with_forest = np.array([row[1] for row in rows])
    without_forest = np.array([row[2] for row in rows])
    forest = np.array([row[3] for row in rows])
    span = max(with_forest.max(), without_forest.max(), forest.max())
    x = np.arange(len(rows))
    width = 0.34
    fig, ax = plt.subplots(figsize=(8.4, 4.5))
    ax.bar(x - width / 2, with_forest, width, color=C_TRAV,
           label="load with forest", edgecolor="white", linewidth=0.4)
    ax.bar(x + width / 2, without_forest, width, color="#999999",
           label="load without forest", edgecolor="white", linewidth=0.4)
    for i in range(len(rows)):
        for xpos, value in ((x[i] - width / 2, with_forest[i]),
                            (x[i] + width / 2, without_forest[i])):
            ax.text(xpos, value * 1.012, "%s ms" % format(int(value), ","),
                    ha="center", va="bottom", fontsize=7)
        ax.text(x[i], max(with_forest[i], without_forest[i]) + span * 0.075,
                "forest %+d ms" % int(with_forest[i] - without_forest[i]),
                ha="center", va="bottom", fontsize=8, fontweight="bold",
                color=C_FOREST)
        ax.scatter(x[i] + 0.40, forest[i], marker="D", s=20, color="#555555",
                   zorder=4, label="forest build timer (async)" if i == 0 else None)
        ax.annotate("build %s ms" % format(int(forest[i]), ","),
                    (x[i] + 0.40, forest[i]), xytext=(4, 0),
                    textcoords="offset points", va="center", fontsize=7,
                    color="#444444")
    ax.set_xticks(x, labels)
    ax.set_ylabel("milliseconds")
    ax.set_title("Scene load: forest cost")
    ax.set_ylim(0, max(with_forest.max(), without_forest.max(), forest.max()) * 1.18)
    ax.set_xlim(-0.55, len(rows) + 0.25)
    ax.grid(axis="y", alpha=0.25)
    ax.set_axisbelow(True)
    ax.legend(ncol=3, loc="upper center", bbox_to_anchor=(0.5, -0.16),
              frameon=False)
    finish(fig, "scene_load.png")

def raymarch_vs_nodes():
    rows = pick(SUMMARY, lambda r: (f(r, "table_nodes") or 0) > 0 and
                f(r, "traversal_ms") is not None, "table_nodes/traversal_ms")
    if not rows:
        return
    offsets = {
        "main_default": (-10, 8, "right"), "main_cork": (10, 6, "left"),
        "main_notrees": (-10, -12, "right"), "test_default": (12, 5, "left"),
        "lisbon_default": (-10, 8, "right"), "lisbon_notrees": (-10, -14, "right"),
        "madeira_default": (10, 8, "left"), "madeira_notrees": (10, -14, "left")}
    fig, ax = plt.subplots(figsize=(8.4, 4.5))
    xs, ys = [], []
    for case, label, row in rows:
        nodes = f(row, "table_nodes")
        trav = f(row, "traversal_ms")
        xs.append(nodes)
        ys.append(trav)
        color = "#999999" if row["scene"] == "Test" else "#0072B2"
        ax.scatter([nodes], [trav], s=48, color=color, edgecolor="white",
                   linewidth=0.6, zorder=3)
        dx, dy, align = offsets.get(case, (10, 6, "left"))
        suffix = {"test_default": " (%s nodes)" % format(int(nodes), ","),
                  "main_default": " (%.2fM nodes)" % (nodes / 1e6)}.get(case, "")
        ax.annotate(label + suffix, (nodes, trav),
                    textcoords="offset points", xytext=(dx, dy),
                    ha=align, fontsize=7.5)
    ax.set_xscale("log")
    ax.set_xlim(min(xs) * 0.45, max(xs) * 4.0)
    ax.set_ylim(min(ys) * 0.70, max(ys) * 1.18)
    ax.xaxis.set_major_formatter(
        mticker.FuncFormatter(lambda v, _pos: format(int(v), ",")))
    ax.set_xlabel("raymarch table nodes (log scale)")
    ax.set_ylabel("GPU traversal ms per frame")
    ax.set_title("Steady traversal time vs raymarch table size (log scale)\n"
                 "Test keeps a tiny table but still pays a fixed full-screen cost")
    ax.grid(True, which="major", alpha=0.25)
    ax.set_axisbelow(True)
    finish(fig, "raymarch_vs_nodes.png")

def frame_vs_wall():
    rows = pick(FRAMES, lambda r: f(r, "gpu_ms") is not None and
                f(r, "wall_ms") is not None, "gpu_ms/wall_ms")
    if not rows:
        return
    x = np.arange(len(rows))
    width = 0.36
    gpu = np.array([f(row, "gpu_ms") for _c, _l, row in rows])
    wall = np.array([f(row, "wall_ms") for _c, _l, row in rows])
    fig, ax = plt.subplots(figsize=(8.4, 4.5))
    for offset, values, name, color in (
            (x - width / 2, gpu, "GPU time ([Bench])", C_TRAV),
            (x + width / 2, wall, "wall time (1000/fps)", C_SOLID)):
        ax.bar(offset, values, width, color=color, label=name,
               edgecolor="white", linewidth=0.4)
        for xi, value in zip(offset, values):
            ax.text(xi, value * 1.02, "%.1f" % value, ha="center",
                    va="bottom", fontsize=7)
    ax.set_xticks(x, [p[1] for p in rows], rotation=20, ha="right")
    ax.set_ylabel("milliseconds per frame")
    ax.set_title("GPU vs wall frame time (last [gpu] snapshot)\n"
                 "wall = 1000/fps; median/p95 in frame_stats.csv are sparse "
                 "slow-frame samples")
    ax.set_ylim(0, max(float(gpu.max()), float(wall.max())) * 1.15)
    ax.grid(axis="y", alpha=0.25)
    ax.set_axisbelow(True)
    ax.legend(frameon=False, loc="upper right")
    finish(fig, "frame_vs_wall.png")

AB_GROUPS = [
    ("Validation off (Main)", "main_default_noval", ["cpu_record"]),
    ("Shadows off (Main)", "main_noshadows", ["solid", "GPU"]),
    ("Shadows off (Test)", "test_noshadows", ["solid", "GPU"]),
    ("Shadows off (Lisbon)", "lisbon_noshadows", ["solid", "GPU"]),
    ("Reflections off (Lisbon)", "lisbon_norefl", ["solid", "GPU"]),
    ("Reflections off (Madeira)", "madeira_norefl", ["solid", "GPU"]),
    ("Repeat (Main)", "main_repeat", ["GPU", "solid", "cpu_record"]),
    ("256 steps (Test)", "test_steps256", ["traversal"]),
    ("256 steps (Main)", "main_steps256", ["traversal"]),
    ("256 steps (Lisbon)", "lisbon_steps256", ["traversal"]),
]
AB_COLUMNS = {"cpu_record": "delta_cpu_record_ms", "solid": "delta_solid_ms",
              "GPU": "delta_gpu_ms", "traversal": "delta_traversal_ms"}
AB_COLORS = {"cpu_record": C_POST, "solid": C_SOLID, "GPU": C_TRAV,
             "traversal": C_VEG}


def ab_isolation():
    picked = []
    for label, case, metrics in AB_GROUPS:
        if case not in AB:
            print("warning: %s missing from ab_cases.csv; skipped" % case)
            continue
        picked.append((label, AB[case], metrics))
    if not picked:
        return
    max_abs = max(abs(f(row, AB_COLUMNS[metric]))
                  for _label, row, metrics in picked for metric in metrics
                  if f(row, AB_COLUMNS[metric]) is not None)
    if max_abs == 0:
        max_abs = 1.0
    pad = max_abs * 0.015
    fig, ax = plt.subplots(figsize=(8.4, 4.6))
    seen = set()
    for i, (label, row, metrics) in enumerate(picked):
        height = 0.72 / len(metrics)
        for j, metric in enumerate(metrics):
            delta = f(row, AB_COLUMNS[metric])
            if delta is None:
                continue
            offset = (j - (len(metrics) - 1) / 2) * height
            ax.barh(i + offset, delta, height * 0.9,
                    color=AB_COLORS[metric],
                    label=metric if metric not in seen else None)
            seen.add(metric)
            text = (("%+.2f" if abs(delta) < 1 else "%+.1f") % delta) + " ms"
            ax.text(delta + (pad if delta >= 0 else -pad), i + offset,
                    text, ha="left" if delta >= 0 else "right",
                    va="center", fontsize=7)
    ax.axvline(0, color="#333333", linewidth=0.8)
    ax.set_yticks(np.arange(len(picked)), [p[0] for p in picked])
    ax.invert_yaxis()
    ax.set_xlim(-max_abs * 1.45, max_abs * 1.45)
    ax.set_xlabel("delta milliseconds (variant - baseline)")
    ax.set_title("A/B deltas vs baseline (negative = faster)")
    ax.grid(axis="x", alpha=0.25)
    ax.set_axisbelow(True)
    ax.legend(ncol=4, loc="upper center", bbox_to_anchor=(0.5, -0.16),
              frameon=False)
    finish(fig, "ab_isolation.png")


def main():
    gpu_budget()
    cpu_budget()
    scene_load()
    raymarch_vs_nodes()
    frame_vs_wall()
    ab_isolation()
    old = os.path.join(OUT, "frame_wall.png")
    if os.path.exists(old):
        os.remove(old)
    print("wrote charts to", OUT)

if __name__ == "__main__":
    main()
