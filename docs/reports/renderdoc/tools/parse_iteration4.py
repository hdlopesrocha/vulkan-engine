#!/usr/bin/env python3
"""Parse the iteration-4 headless benchmark logs into report CSVs.

Input: logs/perf/iteration4/<case>.log (one fresh run per case). Output:
docs/reports/renderdoc/data/iteration4/{summary,gpu_passes,frame_stats,load_phases}.csv
and measurements.txt.

Runs use VULKAN_BENCH_REPORT=1 VULKAN_HIDE_UI=1 VULKAN_BENCH_EXIT_AFTER=<n>
VULKAN_GENERATE_SCENE=<scene>. [Bench] is the steady-state average, the last
[gpu] snapshot supplies fps and [frame] lines supply wall time. Missing logs
are skipped; incomplete logs keep blank fields.
"""
import csv
import math
import os
import re
import statistics

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(
    os.path.abspath(__file__)))))
LOG_DIR = os.path.join(ROOT, "logs", "perf", "iteration4")
OUT_DIR = os.path.join(ROOT, "docs", "renderdoc", "data", "iteration4")
CASES = [tuple(item.split("/")) for item in (
    "main_default/Main/global/default main_cork/Main/global/cork "
    "main_notrees/Main/none/default test_default/Test/none/default "
    "lisbon_default/Lisbon/scene/default lisbon_notrees/Lisbon/none/default "
    "madeira_default/Madeira/scene/default "
    "madeira_notrees/Madeira/none/default").split()]
NUM = r"[0-9eE+.-]+"
KV_RE = re.compile(r"([A-Za-z_]+)=(" + NUM + r")")
FRAME_RE = re.compile(r"^\[frame\] (" + NUM + r") ms")
LOADER_RE = re.compile(r"\[load\] loader total (" + NUM + r") ms")
SCENE_LOAD_RE = re.compile(r"LocalScene::loadScene Ok!\s*(" + NUM + r")s")
TABLE_RE = re.compile(r"SDF raymarch table: (\d+) nodes across (\d+) terrain layer")
PUB_RE = re.compile(
    r"\[raymarch\] published revision (\d+): (\d+) nodes, build (" + NUM +
    r") ms \(([^)]+)\), publish (" + NUM + r") ms \(upload (" + NUM + r") ms\)")
FOREST_RE = re.compile(r"\[load\] (Lisbon|Madeira) forest (placement|bake|stamp|total) (" + NUM + r") ms")
GLOBAL_RE = re.compile(r"\[load\] global trees (total|published) (" + NUM + r") ms")
GLOBAL_PLACED_RE = re.compile(r"\[GlobalTrees\] placed and stamped in (" + NUM + r") s")
IMPOSTOR_RE = re.compile(r"\[TreeImpostor\] bake quality: (.*)")
ERROR_RE = re.compile(r"Validation Error|VUID-")
CAPTURE_MARK = "[Bench] capture frame reached"
EVIDENCE = (
    "[Bench] frames=", "SDF raymarch table", "[raymarch] published",
    "[GlobalTrees] placed", "[GlobalTrees] published", "[load] loader total",
    "[load] global trees total", "[load] global trees published",
    "[load] Lisbon forest", "[load] Madeira forest",
    "LocalScene::loadScene Ok!", "[TreeImpostor] bake quality:",
    "Validation Error", "VUID-",
)
SUMMARY_FIELDS = (
    "case scene forest camera frames load_ms forest_ms table_nodes roots "
    "table_build_ms table_publish_ms table_upload_ms gpu_ms traversal_ms solid_ms "
    "veg_ms sky_ms post_ms cull_ms brush_ms video_ms cards_ms impostors_ms "
    "cpu_update_ms cpu_record_ms frame_median_ms frame_p95_ms validation_errors "
    "impostor_note").split()
BENCH_KEYS = ("gpu traversal solid veg sky post cull brush video cards impostors "
              "cpu_update cpu_record").split()
PASS_FIELDS = ("traversal solid vegetation sky post cull brush video cards "
               "impostors").split()
AB_CASES = [tuple(item.split("/")) for item in (
    "main_default_noval/main_default/validation_off "
    "main_noshadows/main_default/no_shadows "
    "test_noshadows/test_default/no_shadows "
    "main_repeat/main_default/repeat "
    "lisbon_noshadows/lisbon_default/no_shadows "
    "lisbon_norefl/lisbon_default/no_reflections "
    "madeira_norefl/madeira_default/no_reflections "
    "test_steps256/test_default/max_steps_256 "
    "main_steps256/main_default/max_steps_256 "
    "lisbon_steps256/lisbon_default/max_steps_256").split()]
AB_FIELDS = ("case base_case variant gpu_ms traversal_ms solid_ms cpu_update_ms "
             "cpu_record_ms delta_gpu_ms delta_traversal_ms delta_solid_ms "
             "delta_cpu_record_ms").split()

def kv(line, tag):
    if not line.startswith(tag):
        return None
    return {k: float(v) for k, v in KV_RE.findall(line)}

def parse_log(path):
    d = {k: None for k in (
        "bench", "gpu", "last_gpu", "table_nodes", "roots", "table_build_ms",
        "table_publish_ms", "table_upload_ms", "loader_ms", "scene_load_ms",
        "global_total_ms", "global_published_ms", "global_placed_s")}
    d.update(frames=[], evidence=[], forest={}, impostor_note="",
             validation_errors=0)
    capture_seen = False
    with open(path, errors="replace") as handle:
        for raw in handle:
            text = raw.rstrip("\r\n").lstrip()
            if CAPTURE_MARK in text:
                capture_seen = True
            bench = kv(text, "[Bench]")
            if bench is not None:
                d["bench"] = bench
            if text.startswith("[gpu] total="):
                d["gpu"] = kv(text, "[gpu]")
                d["last_gpu"] = text
            match = FRAME_RE.match(text)
            if match and not capture_seen:
                d["frames"].append(float(match.group(1)))
            match = SCENE_LOAD_RE.search(text)
            if match:
                d["scene_load_ms"] = float(match.group(1)) * 1000.0
            match = LOADER_RE.search(text)
            if match:
                d["loader_ms"] = float(match.group(1))
            match = TABLE_RE.search(text)
            if match:
                d["table_nodes"], d["roots"] = int(match.group(1)), int(match.group(2))
            match = PUB_RE.search(text)
            if match:
                d["table_nodes"] = int(match.group(2))
                d["table_build_ms"] = float(match.group(3))
                d["table_publish_ms"] = float(match.group(5))
                d["table_upload_ms"] = float(match.group(6))
            match = FOREST_RE.search(text)
            if match:
                scope, phase, value = match.groups()
                d["forest"].setdefault(scope, {})[phase] = float(value)
            match = GLOBAL_RE.search(text)
            if match:
                kind, value = match.groups()
                key = "global_total_ms" if kind == "total" else "global_published_ms"
                d[key] = float(value)
            match = GLOBAL_PLACED_RE.search(text)
            if match:
                d["global_placed_s"] = float(match.group(1))
            match = IMPOSTOR_RE.search(text)
            if match:
                d["impostor_note"] = text
            if ERROR_RE.search(text):
                d["validation_errors"] += 1
            if any(token in text for token in EVIDENCE):
                d["evidence"].append(text)
    return d

def num_text(value, digits=1):
    return "" if value is None else ("%.*f" % (digits, value))

def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    summary, passes, frame_rows, skipped = [], [], [], []
    bench_by_case, ab_rows, ab_skipped = {}, [], []
    evidence = [
        "# Iteration-4 headless benchmark measurements",
        "# Extracted verbatim from the raw run logs in logs/perf/iteration4/.",
        "# Runs: VULKAN_BENCH_REPORT=1 VULKAN_HIDE_UI=1 "
        "VULKAN_BENCH_EXIT_AFTER=<n> VULKAN_GENERATE_SCENE=<scene>",
        "# [Bench] = steady-state averages; [gpu] below = last snapshot "
        "printed by the run.",
        "# [frame] lines are sparse slow-frame samples; frame_stats wall_ms = "
        "1000/fps from the last [gpu] line.",
        "",
    ]
    for case, scene, forest_kind, camera in CASES:
        path = os.path.join(LOG_DIR, case + ".log")
        if not os.path.isfile(path):
            skipped.append((case, "log missing: " + path))
            continue
        d = parse_log(path)
        bench = d["bench"] or {}
        bench_by_case[case] = bench
        if d["scene_load_ms"] is not None and scene != "Main":
            load_ms = d["scene_load_ms"]
        else:
            load_ms = d["loader_ms"] if d["loader_ms"] is not None else d["scene_load_ms"]
        if forest_kind == "none":
            forest_ms = 0.0
        elif scene == "Main":
            forest_ms = d["global_total_ms"]
            if forest_ms is None and d["global_placed_s"] is not None:
                forest_ms = d["global_placed_s"] * 1000.0
        else:
            forest_ms = d["forest"].get(scene, {}).get("total")
            if forest_ms is None:
                forest_ms = d["global_total_ms"]
        samples = d["frames"][-100:]
        median = statistics.median(samples) if samples else None
        ordered = sorted(samples)
        slow = (ordered[max(0, min(len(ordered) - 1,
                                   int(math.ceil(0.95 * len(ordered))) - 1))]
                if samples else None)
        row = {
            "case": case, "scene": scene, "forest": forest_kind,
            "camera": camera, "frames": int(bench["frames"]) if bench else "",
            "load_ms": num_text(load_ms), "forest_ms": num_text(forest_ms),
            "table_nodes": d["table_nodes"] if d["table_nodes"] is not None else "",
            "roots": d["roots"] if d["roots"] is not None else "",
            "table_build_ms": num_text(d["table_build_ms"]),
            "table_publish_ms": num_text(d["table_publish_ms"]),
            "table_upload_ms": num_text(d["table_upload_ms"]),
            "frame_median_ms": num_text(median), "frame_p95_ms": num_text(slow),
            "validation_errors": d["validation_errors"],
            "impostor_note": d["impostor_note"],
        }
        row.update({k + "_ms": num_text(bench.get(k), 3) for k in BENCH_KEYS})
        summary.append(row)
        passes += [{"case": case, "pass": name, "ms": num_text(
            bench.get("veg" if name == "vegetation" else name), 3)}
            for name in PASS_FIELDS]
        fps = (d["gpu"] or {}).get("fps")
        frame_rows.append({
            "case": case, "frames": len(samples),
            "frame_median_ms": num_text(median), "frame_p95_ms": num_text(slow),
            "gpu_ms": num_text(bench.get("gpu"), 3),
            "cpu_update_ms": num_text(bench.get("cpu_update"), 3),
            "cpu_record_ms": num_text(bench.get("cpu_record"), 3),
            "fps": num_text(fps, 2),
            "wall_ms": num_text(1000.0 / fps, 2) if fps else ""})
        evidence.append("=== %s (%s, %s camera, %s forest)" %
                        (case, scene, camera, forest_kind))
        evidence.append("# frame wall samples: %d of %s benchmark frames" %
                        (len(samples), int(bench["frames"]) if bench else "?"))
        lines = [next((line for line in d["evidence"]
                       if line.startswith("[Bench] frames=")), None), d["last_gpu"]]
        lines += [line for line in d["evidence"]
                  if not line.startswith("[Bench] frames=")]
        evidence += list(dict.fromkeys(line for line in lines if line)) + [""]

    frame_by_case = {row["case"]: row for row in frame_rows}
    load_rows = [{k: row[k] for k in (
        "case", "scene", "load_ms", "forest_ms", "table_build_ms",
        "table_publish_ms", "table_upload_ms", "table_nodes", "roots")}
        for row in summary]

    for case, base, variant in AB_CASES:
        path = os.path.join(LOG_DIR, case + ".log")
        if not os.path.isfile(path):
            ab_skipped.append((case, "log missing: " + path))
            continue
        bench = parse_log(path)["bench"] or {}
        base_bench = bench_by_case.get(base)
        if base_bench is None:
            ab_skipped.append((case, "base case missing: " + base))
            continue

        def delta(key):
            value, reference = bench.get(key), base_bench.get(key)
            return (value - reference
                    if value is not None and reference is not None else None)
        ab_rows.append({
            "case": case, "base_case": base, "variant": variant,
            "gpu_ms": num_text(bench.get("gpu"), 3),
            "traversal_ms": num_text(bench.get("traversal"), 3),
            "solid_ms": num_text(bench.get("solid"), 3),
            "cpu_update_ms": num_text(bench.get("cpu_update"), 3),
            "cpu_record_ms": num_text(bench.get("cpu_record"), 3),
            "delta_gpu_ms": num_text(delta("gpu"), 3),
            "delta_traversal_ms": num_text(delta("traversal"), 3),
            "delta_solid_ms": num_text(delta("solid"), 3),
            "delta_cpu_record_ms": num_text(delta("cpu_record"), 3)})

    def write_csv(name, fields, rows):
        with open(os.path.join(OUT_DIR, name), "w", newline="") as handle:
            writer = csv.DictWriter(handle, fieldnames=fields)
            writer.writeheader()
            writer.writerows(rows)

    write_csv("summary.csv", SUMMARY_FIELDS, summary)
    write_csv("gpu_passes.csv", ["case", "pass", "ms"], passes)
    write_csv("frame_stats.csv", ["case", "frames", "frame_median_ms",
                                  "frame_p95_ms", "gpu_ms", "cpu_update_ms",
                                  "cpu_record_ms", "fps", "wall_ms"],
              frame_rows)
    write_csv("load_phases.csv", ["case", "scene", "load_ms", "forest_ms",
                                  "table_build_ms", "table_publish_ms",
                                  "table_upload_ms", "table_nodes", "roots"],
              load_rows)
    write_csv("ab_cases.csv", AB_FIELDS, ab_rows)
    evidence += ["# skipped %s: %s" % item for item in skipped]
    evidence += ["# skipped A/B %s: %s" % item for item in ab_skipped]
    with open(os.path.join(OUT_DIR, "measurements.txt"), "w") as handle:
        handle.write("\n".join(evidence).rstrip() + "\n")

    for case, reason in skipped:
        print("skipped %-16s %s" % (case, reason))
    for case, reason in ab_skipped:
        print("skipped A/B %-16s %s" % (case, reason))
    print()
    print("%-16s %6s %8s %8s %8s %8s %8s %8s %9s %8s %8s %9s" % (
        "case", "frames", "gpu_ms", "trav_ms", "solid_ms", "veg_ms",
        "cpu_upd", "cpu_rec", "wall_ms", "load_s", "forest_s", "nodes"))

    def seconds(text):
        return "%.2f" % (float(text) / 1000.0) if text else "-"
    for row in summary:
        print("%-16s %6s %8s %8s %8s %8s %8s %8s %9s %8s %8s %9s" % (
            row["case"], row["frames"] or "-", row["gpu_ms"] or "-",
            row["traversal_ms"] or "-", row["solid_ms"] or "-",
            row["veg_ms"] or "-", row["cpu_update_ms"] or "-",
            row["cpu_record_ms"] or "-",
            frame_by_case[row["case"]]["wall_ms"] or "-",
            seconds(row["load_ms"]), seconds(row["forest_ms"]),
            row["table_nodes"] or "-"))
    if ab_rows:
        print("\nA/B deltas (variant - base, negative = faster)")
        print("%-20s %-16s %-15s %8s %8s %8s %8s %8s" % (
            "case", "base", "variant", "gpu", "dGPU", "dTrav", "dSolid",
            "dCPUrec"))
        for row in ab_rows:
            print("%-20s %-16s %-15s %8s %8s %8s %8s %8s" % (
                row["case"], row["base_case"], row["variant"],
                row["gpu_ms"], row["delta_gpu_ms"],
                row["delta_traversal_ms"], row["delta_solid_ms"],
                row["delta_cpu_record_ms"]))
    print("\nwrote", OUT_DIR, "cases", len(summary), "skipped", len(skipped))

if __name__ == "__main__":
    main()
