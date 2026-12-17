#!/usr/bin/env python3
"""Charts for the iteration-4 callgrind profiles.

Reads docs/reports/renderdoc/data/iteration4/callgrind_<tag>_self.csv and
callgrind_<tag>_categories.csv and writes figures/iteration4/.
"""
import csv
import os

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(
    os.path.dirname(os.path.abspath(__file__)))))
DATA = os.path.join(ROOT, "docs", "renderdoc", "data", "iteration4")
FIGS = os.path.join(ROOT, "docs", "renderdoc", "figures", "iteration4")
os.makedirs(FIGS, exist_ok=True)

PALETTE = ["#4477aa", "#ee6677", "#228833", "#ccbb44", "#66ccee",
           "#aa3377", "#bbbbbb", "#000000"]


def read(path):
    with open(path) as f:
        return list(csv.DictReader(f))


def top_functions(tag, limit=15):
    rows = read(os.path.join(DATA, "callgrind_%s_self.csv" % tag))[:limit]
    rows = rows[::-1]
    names = [r["function"][:48] for r in rows]
    pcts = [float(r["pct"]) for r in rows]
    fig, ax = plt.subplots(figsize=(9.5, 5.2), dpi=160)
    bars = ax.barh(names, pcts, color=PALETTE[0])
    ax.bar_label(bars, fmt="%.2f%%", padding=2, fontsize=7)
    ax.set_xlabel("self cost (% of retired instructions)")
    ax.set_title("callgrind self cost, top %d functions (%s)" % (len(rows), tag))
    ax.set_xlim(0, max(pcts) * 1.25 if pcts else 1)
    ax.grid(axis="x", alpha=0.3)
    ax.tick_params(axis="y", labelsize=7)
    fig.tight_layout()
    out = os.path.join(FIGS, "callgrind_top_%s.png" % tag)
    fig.savefig(out)
    plt.close(fig)
    print("wrote", out)


def categories(tag, limit=9):
    rows = read(os.path.join(DATA, "callgrind_%s_categories.csv" % tag))[:limit]
    labels = [r["category"] for r in rows]
    pcts = [float(r["pct"]) for r in rows]
    fig, ax = plt.subplots(figsize=(9, 4.2), dpi=160)
    bars = ax.bar(labels, pcts, color=PALETTE[:len(rows)])
    ax.bar_label(bars, fmt="%.1f%%", padding=2, fontsize=8)
    ax.set_ylabel("share of self cost (%)")
    ax.set_title("callgrind cost by subsystem (%s)" % tag)
    ax.tick_params(axis="x", rotation=20, labelsize=8)
    ax.grid(axis="y", alpha=0.3)
    fig.tight_layout()
    out = os.path.join(FIGS, "callgrind_categories_%s.png" % tag)
    fig.savefig(out)
    plt.close(fig)
    print("wrote", out)


def main():
    for tag in ("test", "main"):
        self_csv = os.path.join(DATA, "callgrind_%s_self.csv" % tag)
        cat_csv = os.path.join(DATA, "callgrind_%s_categories.csv" % tag)
        if os.path.exists(self_csv):
            top_functions(tag)
        if os.path.exists(cat_csv):
            categories(tag)


if __name__ == "__main__":
    main()
