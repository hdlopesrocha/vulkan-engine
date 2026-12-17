#!/usr/bin/env python3
"""Summarize a callgrind profile into report CSVs and charts data.

Usage:
  python3 docs/reports/renderdoc/tools/parse_callgrind_iteration4.py \
      logs/perf/iteration4/callgrind_test.out test

Runs callgrind_annotate twice (self cost and inclusive cost), writes
docs/reports/renderdoc/data/iteration4/callgrind_<tag>_{self,inclusive,categories}.csv
and prints the top entries.
"""
import csv
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(
    os.path.dirname(os.path.abspath(__file__)))))
OUT_DIR = os.path.join(ROOT, "docs", "renderdoc", "data", "iteration4")

ENTRY_RE = re.compile(r"^\s*([\d,]+)\s+\(\s*([\d.]+)%\)\s+(.+?)\s*$")
TOTAL_RE = re.compile(r"^\s*([\d,]+)\s+\(100\.0%\)\s+PROGRAM TOTALS")

CATEGORIES = [
    ("debug/backtracesyms", "Backtrace symbolization"),
    ("elf/", "Runtime / unwinder"),
    ("libgcc", "Runtime / unwinder"),
    ("libav", "Media decode"),
    ("libstb", "Media decode"),
    ("/usr/include/", "STL / templates"),
    ("MyApp.cpp", "App"),
    ("bin/app", "Engine (unsplit)"),
    ("space/", "Octree / meshing"),
    ("sdf/", "SDF primitives"),
    ("models/", "Models / trees"),
    ("scenes/", "Scene loaders"),
    ("vulkan/", "Vulkan engine"),
    ("math/", "Math"),
    ("utils/", "Utils"),
    ("weather/", "Weather"),
    ("painters/", "Painters"),
    ("services/", "Services"),
    ("events/", "Events"),
    ("app/", "App"),
    ("/usr/", "System / STL"),
    ("libc", "System / STL"),
    ("libstdc++", "System / STL"),
    ("libvulkan", "Driver"),
    ("radeon", "Driver"),
    ("mesa", "Driver"),
    ("amd", "Driver"),
    ("drm", "Driver"),
]


def annotate(path, inclusive):
    cmd = ["callgrind_annotate", "--threshold=99", "--show-percs=yes",
           "--auto=no"]
    if inclusive:
        cmd.append("--inclusive=yes")
    cmd.append(path)
    res = subprocess.run(cmd, capture_output=True, text=True, check=True)
    return res.stdout


def parse(text):
    total = 0
    rows = []
    for line in text.splitlines():
        m = TOTAL_RE.match(line)
        if m:
            total = int(m.group(1).replace(",", ""))
            continue
        m = ENTRY_RE.match(line)
        if not m:
            continue
        cost = int(m.group(1).replace(",", ""))
        pct = float(m.group(2))
        target = m.group(3)
        # "instr" lines and non-function entries are filtered by cost == 0
        if cost == 0 or target.startswith("PROGRAM TOTALS"):
            continue
        if ":" in target:
            file_part, _, func = target.rpartition(":")
        else:
            file_part, func = target, target
        rows.append({"cost": cost, "pct": pct,
                     "function": func.strip(),
                     "file": file_part.strip()})
    # dedupe identical function+file, keep the first (annotate sorts by cost)
    seen = set()
    out = []
    for r in rows:
        key = (r["function"], r["file"])
        if key in seen:
            continue
        seen.add(key)
        out.append(r)
    return total, out


def category(path):
    for needle, name in CATEGORIES:
        if needle in path:
            return name
    if path in ("", "???"):
        return "Unknown"
    return "Other"


def write_csv(path, rows):
    with open(path, "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=list(rows[0].keys()))
        w.writeheader()
        w.writerows(rows)


def main():
    if len(sys.argv) not in (2, 3):
        print(__doc__)
        return 2
    profile = sys.argv[1]
    tag = sys.argv[2] if len(sys.argv) == 3 else "profile"
    if not os.path.isabs(profile):
        profile = os.path.join(ROOT, profile)
    if not os.path.exists(profile):
        print("missing profile:", profile)
        return 1
    os.makedirs(OUT_DIR, exist_ok=True)

    out = {}
    for kind, inclusive in (("self", False), ("inclusive", True)):
        total, rows = parse(annotate(profile, inclusive))
        out[kind] = (total, rows)
        table = []
        for i, r in enumerate(rows[:200], 1):
            table.append({"rank": i, "function": r["function"],
                          "file": r["file"], "category": category(r["file"]),
                          "cost": r["cost"], "pct": "%.2f" % r["pct"]})
        write_csv(os.path.join(OUT_DIR, "callgrind_%s_%s.csv" % (tag, kind)),
                  table)

    # category rollup from self costs
    totals = {}
    for r in out["self"][1]:
        c = category(r["file"])
        totals[c] = totals.get(c, 0) + r["cost"]
    grand = sum(totals.values()) or 1
    cat_rows = [{"category": k, "cost": v,
                 "pct": "%.2f" % (100.0 * v / grand)}
                for k, v in sorted(totals.items(), key=lambda kv: -kv[1])]
    write_csv(os.path.join(OUT_DIR, "callgrind_%s_categories.csv" % tag),
              cat_rows)

    print("%s: %s instructions, %d functions" %
          (tag, f"{out['self'][0]:,}", len(out["self"][1])))
    print("\nTop self-cost functions:")
    for r in out["self"][1][:15]:
        print("  %7.2f%%  %-55s %s" % (r["pct"], r["function"], r["file"]))
    print("\nTop categories:")
    for r in cat_rows[:8]:
        print("  %7s%%  %s" % (r["pct"], r["category"]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
