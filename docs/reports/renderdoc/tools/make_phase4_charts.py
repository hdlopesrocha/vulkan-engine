#!/usr/bin/env python3
"""Generate the phase-4 report charts from the committed CSVs/JSON."""
import csv
import json
import os

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(
    os.path.abspath(__file__)))))
DATA = os.path.join(ROOT, "docs", "renderdoc", "data", "phase4")
OUT = os.path.join(ROOT, "docs", "renderdoc", "figures", "phase4")
os.makedirs(OUT, exist_ok=True)

plt.rcParams.update({
    "font.size": 9,
    "axes.titlesize": 10,
    "axes.labelsize": 9,
    "legend.fontsize": 8,
    "xtick.labelsize": 8,
    "ytick.labelsize": 8,
    "figure.dpi": 150,
    "savefig.dpi": 150,
    "savefig.bbox": "tight",
})

C_TERRAIN = "#4C72B0"
C_PLACE = "#55A868"
C_BAKE = "#C44E52"
C_STAMP = "#8172B2"
C_TABLE = "#CCB974"
C_UPLOAD = "#64B5CD"
C_SOLID = "#DD8452"
C_VEG = "#55A868"
C_SKY = "#64B5CD"
C_POST = "#8172B2"
C_OTHER = "#BBBBBB"


def read_csv(name):
    with open(os.path.join(DATA, name), newline="") as f:
        return list(csv.DictReader(f))


SUMMARY = {r["case"]: r for r in read_csv("summary.csv")}
LOAD = {r["case"]: r for r in read_csv("load_phases.csv")}
with open(os.path.join(DATA, "forest_units.csv"), newline="") as _f:
    UNITS = list(csv.reader(_f))[1:]
CAPTURE = json.load(open(os.path.join(DATA, "capture_stats.json")))


def f(row, key):
    try:
        return float(row[key])
    except (KeyError, TypeError, ValueError):
        return 0.0


def load_breakdown():
    fig, (ax1, ax2) = plt.subplots(
        1, 2, figsize=(12.5, 4.2),
        gridspec_kw={"width_ratios": [1.25, 1], "wspace": 0.38})
    scenes = ["lisbon_default", "madeira_default"]
    labels = ["Lisbon", "Madeira"]
    parts = [
        ("terrain / roads / landmarks", "terrain_load_ms", C_TERRAIN),
        ("forest placement", "forest_placement_ms", C_PLACE),
        ("forest bake", "forest_bake_ms", C_BAKE),
        ("forest stamp", "forest_stamp_ms", C_STAMP),
        ("table build", "table_build_ms", C_TABLE),
        ("table upload", "table_upload_ms", C_UPLOAD),
    ]
    y = np.arange(len(scenes))
    left = np.zeros(len(scenes))
    for label, key, color in parts:
        vals = np.array([f(LOAD[c], key) / 1000.0 for c in scenes])
        ax1.barh(y, vals, left=left, color=color, label=label,
                 edgecolor="white", linewidth=0.4)
        left += vals
    ax1.set_yticks(y, labels)
    ax1.set_xlabel("seconds")
    ax1.set_title("Scene load (forest is part of the content build)")
    ax1.grid(axis="x", alpha=0.25)
    for i, c in enumerate(scenes):
        ax1.text(left[i] * 0.52, i, f"{left[i]:.1f}s", va="center",
                 ha="center", fontsize=9, color="white", fontweight="bold")

    main = ["main_default", "main_notrees"]
    main_labels = ["Main, forest", "Main, no trees"]
    y2 = np.arange(len(main))
    loader = np.array([f(LOAD[c], "terrain_load_ms") / 1000.0 for c in main])
    global_forest = np.array([f(LOAD[c], "global_forest_total_ms") / 1000.0
                              for c in main])
    build = np.array([f(LOAD[c], "table_build_ms") / 1000.0 for c in main])
    upload = np.array([f(LOAD[c], "table_upload_ms") / 1000.0 for c in main])
    ax2.barh(y2, loader, color=C_TERRAIN, label="Main loader",
             edgecolor="white", linewidth=0.4)
    ax2.barh(y2, global_forest, left=loader, color=C_BAKE,
             hatch="//", label="global forest (concurrent)",
             edgecolor="white", linewidth=0.4)
    ax2.barh(y2, build, left=loader + global_forest, color=C_TABLE,
             label="table build", edgecolor="white", linewidth=0.4)
    ax2.barh(y2, upload, left=loader + global_forest + build,
             color=C_UPLOAD, label="table upload", edgecolor="white",
             linewidth=0.4)
    ax2.set_yticks(y2, main_labels)
    ax2.set_xlabel("seconds (global forest overlaps the loader)")
    ax2.set_title("Main: lazy global forest")
    ax2.grid(axis="x", alpha=0.25)
    for i, c in enumerate(main):
        ax2.text(1.0, i + 0.30,
                 f"loader {loader[i]:.1f}s, content {max(loader[i], global_forest[i]):.1f}s",
                 va="bottom", fontsize=7.5)
    ax2.set_xlim(0, max(loader + global_forest + build + upload) * 1.28)
    fig.suptitle("Load budget: scene forest vs lazy global forest", y=1.02)
    ax1.legend(loc="upper left", bbox_to_anchor=(-0.02, -0.16), ncol=3,
               frameon=False)
    ax2.legend(loc="upper left", bbox_to_anchor=(-0.02, -0.16), ncol=2,
               frameon=False)
    fig.subplots_adjust(bottom=0.30)
    fig.savefig(os.path.join(OUT, "load_breakdown.png"))
    plt.close(fig)


def frame_budget():
    cases = ["main_default", "main_cork", "lisbon_default", "lisbon_close",
             "madeira_default", "madeira_close", "test_default"]
    labels = ["Main default", "Main cork", "Lisbon default", "Lisbon close",
              "Madeira default", "Madeira close", "Test"]
    traversal, solid, veg, sky, post, other = [], [], [], [], [], []
    for c in cases:
        s = SUMMARY[c]
        t = f(s, "bench_traversal_ms")
        so = f(s, "bench_solid_ms")
        v = f(s, "bench_veg_ms")
        sk = f(s, "gpu_sky_ms")
        po = f(s, "gpu_post_ms")
        total = f(s, "bench_gpu_ms")
        traversal.append(t)
        solid.append(so)
        veg.append(v)
        sky.append(sk)
        post.append(po)
        other.append(max(0.0, total - t - so - v - sk - po))
    y = np.arange(len(cases))
    fig, ax = plt.subplots(figsize=(10.5, 4.4))
    left = np.zeros(len(cases))
    for vals, label, color in [
            (traversal, "traversal", C_TERRAIN),
            (solid, "solid / shading", C_SOLID),
            (veg, "vegetation", C_VEG),
            (sky, "sky", C_SKY),
            (post, "post", C_POST),
            (other, "other", C_OTHER)]:
        ax.barh(y, vals, left=left, color=color, label=label,
                edgecolor="white", linewidth=0.4)
        left += np.array(vals)
    ax.set_yticks(y, labels)
    ax.invert_yaxis()
    ax.set_xlabel("GPU milliseconds per frame ([Bench] / [gpu])")
    ax.set_title("Steady frame budget at 1280x720")
    ax.grid(axis="x", alpha=0.25)
    ax.legend(loc="lower right", frameon=False, ncol=3)
    for i, c in enumerate(cases):
        ax.text(left[i] + 8, i, f"{f(SUMMARY[c], 'bench_gpu_ms'):.0f} ms",
                va="center", fontsize=8)
    ax.set_xlim(0, max(left) * 1.15)
    fig.savefig(os.path.join(OUT, "frame_budget.png"))
    plt.close(fig)


def forest_ab():
    pairs = [("Main", "main_default", "main_notrees"),
             ("Lisbon", "lisbon_default", "lisbon_notrees"),
             ("Madeira", "madeira_default", "madeira_notrees")]
    labels = [p[0] for p in pairs]
    forest = [f(SUMMARY[p[1]], "bench_gpu_ms") for p in pairs]
    none = [f(SUMMARY[p[2]], "bench_gpu_ms") for p in pairs]
    x = np.arange(len(labels))
    w = 0.35
    fig, ax = plt.subplots(figsize=(7.5, 4.0))
    b1 = ax.bar(x - w / 2, forest, w, color=C_BAKE, label="forest")
    b2 = ax.bar(x + w / 2, none, w, color="#9E9E9E", label="VULKAN_NO_TREES=1")
    ax.set_xticks(x, labels)
    ax.set_ylabel("GPU ms per frame")
    ax.set_title("Forest frame cost A/B (same camera)")
    ax.grid(axis="y", alpha=0.25)
    ax.legend(frameon=False)
    for i, (a, b) in enumerate(zip(forest, none)):
        delta = (a - b) / b * 100.0 if b else 0.0
        ax.text(i, max(a, b) * 1.04, f"+{delta:.1f}%", ha="center", fontsize=8)
        ax.text(i - w / 2, a + 8, f"{a:.0f}", ha="center", fontsize=7)
        ax.text(i + w / 2, b + 8, f"{b:.0f}", ha="center", fontsize=7)
    ax.set_ylim(0, max(forest + none) * 1.18)
    fig.savefig(os.path.join(OUT, "forest_ab.png"))
    plt.close(fig)


def tree_cache_reuse():
    with open(os.path.join(DATA, "tree_cache_followup.csv"), newline="") as f:
        rows = list(csv.DictReader(f))
    labels = [r["case"] + (" (incl. cache)" if r["case"] == "Main" else "")
              for r in rows]
    before = [float(r["before_ms"]) / 1000.0 for r in rows]
    after = [float(r["reused_ms"]) / 1000.0 for r in rows]
    x = np.arange(len(labels))
    w = 0.35
    fig, ax = plt.subplots(figsize=(7.5, 4.0))
    ax.bar(x - w / 2, before, w, color="#9E9E9E", label="pre-cache build")
    ax.bar(x + w / 2, after, w, color=C_STAMP,
           label="warm tree-model cache")
    ax.set_xticks(x, labels)
    ax.set_ylabel("forest build seconds")
    ax.set_title("Shared tree-model cache: forest build")
    ax.grid(axis="y", alpha=0.25)
    ax.legend(frameon=False)
    for i, (a, b) in enumerate(zip(before, after)):
        ax.text(i - w / 2, a + 0.4, f"{a:.1f}", ha="center", fontsize=7)
        ax.text(i + w / 2, b + 0.4, f"{b:.1f}", ha="center", fontsize=7)
    ax.set_ylim(0, max(before + after) * 1.18)
    fig.savefig(os.path.join(OUT, "tree_cache_reuse.png"))
    plt.close(fig)


def root_culling():
    with open(os.path.join(DATA, "root_culling_followup.csv"), newline="") as f:
        rows = list(csv.DictReader(f))
    labels = [r["case"] for r in rows]
    before = [float(r["before_ms"]) for r in rows]
    after = [float(r["after_ms"]) for r in rows]
    roots_before = [r["before_roots"] for r in rows]
    roots_after = [r["after_roots"] for r in rows]
    x = np.arange(len(labels))
    w = 0.35
    fig, ax = plt.subplots(figsize=(7.5, 4.0))
    ax.bar(x - w / 2, before, w, color="#9E9E9E",
           label="before root/card culling")
    ax.bar(x + w / 2, after, w, color=C_BAKE, label="after tail culling")
    ax.set_xticks(x, [f"{l}\n{int(b)} -> {int(a)} roots"
                      for l, b, a in zip(labels, roots_before, roots_after)])
    ax.set_ylabel("GPU ms per frame")
    ax.set_title("Scene-forest root and card tail culling")
    ax.grid(axis="y", alpha=0.25)
    ax.legend(frameon=False)
    for i, (a, b) in enumerate(zip(before, after)):
        ax.text(i - w / 2, a + 18, f"{a:.2f}", ha="center", fontsize=7)
        ax.text(i + w / 2, b + 18, f"{b:.2f}", ha="center", fontsize=7)
    ax.set_ylim(0, max(before + after) * 1.16)
    fig.savefig(os.path.join(OUT, "root_culling.png"))
    plt.close(fig)


def scene_budget():
    cases = ["main_default", "lisbon_default", "madeira_default", "test_default"]
    labels = ["Main", "Lisbon", "Madeira", "Test"]
    nodes = [int(SUMMARY[c]["table_nodes"]) / 1e6 for c in cases]
    roots = [int(SUMMARY[c]["roots"]) for c in cases]
    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(9.5, 3.8))
    bars = ax1.bar(labels, nodes, color=[C_TERRAIN, C_BAKE, C_STAMP, C_OTHER])
    ax1.set_ylabel("raymarch nodes (millions)")
    ax1.set_title("Full raymarch table")
    ax1.grid(axis="y", alpha=0.25)
    for b, n in zip(bars, nodes):
        ax1.text(b.get_x() + b.get_width() / 2, n + 0.04,
                 f"{n:.3f}M" if n >= 0.01 else f"{n * 1e6:.0f}", ha="center",
                 fontsize=8)
    ax1.axhline(3.145728, color=C_SOLID, linestyle="--", linewidth=1,
                label="NODE_CAP = 3.146M")
    ax1.legend(frameon=False, loc="upper right")
    ax1.set_ylim(0, max(max(nodes), 3.145728) * 1.15)
    bars2 = ax2.bar(labels, roots, color=[C_TERRAIN, C_BAKE, C_STAMP, C_OTHER])
    ax2.axhline(16, color=C_SOLID, linestyle="--", linewidth=1,
                label="RM_MAX_ROOTS = 16")
    ax2.set_ylabel("raymarch roots")
    ax2.set_title("Root budget")
    ax2.set_ylim(0, 18)
    ax2.legend(frameon=False, loc="upper right")
    ax2.grid(axis="y", alpha=0.25)
    for b, r in zip(bars2, roots):
        ax2.text(b.get_x() + b.get_width() / 2, r + 0.4, str(r),
                 ha="center", fontsize=8)
    fig.suptitle("Scene table and root budget", y=1.02)
    fig.savefig(os.path.join(OUT, "scene_budget.png"))
    plt.close(fig)


def forest_units():
    owners = [("LisbonForest", "Lisbon"), ("MadeiraForest", "Madeira")]
    layers = []
    values = {}
    for case, owner, layer, *_rest in UNITS:
        if owner not in values:
            values[owner] = {}
        values[owner][layer] = float(_rest[-1])
        if layer not in layers:
            layers.append(layer)
    x = np.arange(len(layers))
    w = 0.38
    fig, ax = plt.subplots(figsize=(10.5, 4.0))
    for i, (owner, label) in enumerate(owners):
        vals = [values.get(owner, {}).get(layer, 0.0) for layer in layers]
        ax.bar(x + (i - 0.5) * w, vals, w, label=label)
    ax.set_xticks(x, layers, rotation=25, ha="right")
    ax.set_ylabel("stamp seconds")
    ax.set_title("Per-layer forest stamp cost (parallel units)")
    ax.grid(axis="y", alpha=0.25)
    ax.legend(frameon=False)
    fig.savefig(os.path.join(OUT, "forest_units.png"))
    plt.close(fig)


def renderdoc_events():
    commands = [
        ("draws", CAPTURE["draws"]),
        ("dispatches", CAPTURE["dispatches"]),
        ("pipeline barriers", CAPTURE["pipeline_barriers"]),
        ("pipeline binds", CAPTURE["pipeline_binds"]),
        ("descriptor binds", CAPTURE["descriptor_binds"]),
        ("render scopes", CAPTURE["begin_rendering"]),
        ("command buffers", CAPTURE["command_buffers"]),
        ("queue submits", CAPTURE["queue_submits"]),
    ]
    resources = [
        ("images", CAPTURE["images"]),
        ("buffers", CAPTURE["buffers"]),
        ("shader modules", CAPTURE["shader_modules"]),
        ("graphics pipelines", CAPTURE["graphics_pipelines"]),
        ("compute pipelines", CAPTURE["compute_pipelines"]),
    ]
    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(10.5, 3.8))
    for ax, rows, title in [(ax1, commands, "Command inventory"),
                            (ax2, resources, "Created resources")]:
        labels = [r[0] for r in rows][::-1]
        vals = [r[1] for r in rows][::-1]
        ax.barh(labels, vals, color=C_TERRAIN)
        ax.set_title(title)
        ax.grid(axis="x", alpha=0.25)
        for i, v in enumerate(vals):
            ax.text(v + max(vals) * 0.02, i, str(v), va="center", fontsize=8)
        ax.set_xlim(0, max(vals) * 1.18)
    fig.suptitle("RenderDoc capture frame 4356: event/resource counts",
                 y=1.03)
    fig.savefig(os.path.join(OUT, "renderdoc_events.png"))
    plt.close(fig)


def main():
    load_breakdown()
    frame_budget()
    forest_ab()
    tree_cache_reuse()
    root_culling()
    scene_budget()
    forest_units()
    renderdoc_events()
    print("wrote charts to", OUT)


if __name__ == "__main__":
    main()
