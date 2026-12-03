#!/usr/bin/env python3
"""Render logs/atmosphere-reference/summary.csv as LaTeX table rows.

Usage:
    atmosphere_ref_table.py [logs/atmosphere-reference/summary.csv]

Emits one tabular block per scene:
    configuration | GPU frame (ms) | post (ms) | delta post vs original (ms)

`delta` isolates the atmospheric cost: the composite already existed, so the
post-pass difference against the `none` row is the atmosphere's own work (the
GPU-frame column also carries cloud-sky and cloud-shadow cost, which is
reported separately). Missing rows print as `--` rather than being invented.
"""
import csv
import sys

CONFIGS = ["none", "fog", "fog+scat", "shadow", "all"]
LABEL = {
    "none": "1 original",
    "fog": "2 fog",
    "fog+scat": "3 fog + scattering",
    "shadow": "4 cloud shadow",
    "all": "5 all",
}


def main():
    path = sys.argv[1] if len(sys.argv) > 1 else "logs/atmosphere-reference/summary.csv"
    rows = {}
    with open(path, newline="") as f:
        for r in csv.DictReader(f):
            rows[(r["scene"], r["config"])] = r

    scenes = sorted({k[0] for k in rows})
    for scene in scenes:
        print(f"% ---- scene {scene} ----")
        print(r"\begin{center}")
        print(r"\begin{tabular}{@{}lrrr@{}}")
        print(r"\toprule")
        print(r"Configuration & GPU frame & Post & $\Delta$Post \\")
        print(r" & (ms) & (ms) & (ms) \\")
        print(r"\midrule")
        base = rows.get((scene, "none"))
        try:
            base_post = float(base["post_ms"]) if base and base["post_ms"] else None
        except ValueError:
            base_post = None
        for cfg in CONFIGS:
            r = rows.get((scene, cfg))
            if not r or not r["gpu_ms"]:
                print(rf"{LABEL[cfg]} & -- & -- & -- \\")
                continue
            gpu = float(r["gpu_ms"])
            post = float(r["post_ms"])
            delta = "--" if (base_post is None or cfg == "none") else f"{post - base_post:+.3f}"
            print(rf"{LABEL[cfg]} & {gpu:.3f} & {post:.3f} & {delta} \\")
        print(r"\bottomrule")
        print(r"\end{tabular}")
        print(r"\end{center}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
