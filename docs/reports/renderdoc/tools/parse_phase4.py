#!/usr/bin/env python3
"""Parse the phase-4 headless benchmark logs into report CSVs.

Input:  logs/perf/phase4/<case>.log (ignored run logs)
Output: docs/reports/renderdoc/data/phase4/{summary.csv,load_phases.csv,
        forest_units.csv,frame_stats.csv,measurements.txt}

The logs are produced with VULKAN_BENCH_REPORT=1 and a fixed camera; see
docs/reports/renderdoc/scene_forest_performance.tex for the exact matrix.
"""
import csv
import glob
import os
import re
import statistics

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(
    os.path.abspath(__file__)))))
LOG_DIR = os.path.join(ROOT, "logs", "perf", "phase4")
OUT_DIR = os.path.join(ROOT, "docs", "renderdoc", "data", "phase4")

CASES = [
    ("main_default", "Main", "global", "default"),
    ("main_cork", "Main", "global", "cork"),
    ("main_notrees", "Main", "none", "default"),
    ("lisbon_default", "Lisbon", "scene", "default"),
    ("lisbon_close", "Lisbon", "scene", "close"),
    ("lisbon_notrees", "Lisbon", "none", "default"),
    ("madeira_default", "Madeira", "scene", "default"),
    ("madeira_close", "Madeira", "scene", "close"),
    ("madeira_notrees", "Madeira", "none", "default"),
    ("test_default", "Test", "none", "default"),
]

BENCH_RE = re.compile(
    r"^\[Bench\] frames=(\d+) gpu=([0-9.]+) post=([0-9.]+) sky=([0-9.]+) "
    r"cpu_update=([0-9.]+) cpu_record=([0-9.]+) cull=([0-9.]+) "
    r"brush=([0-9.]+) video=([0-9.]+) cards=([0-9.]+) impostors=([0-9.]+) "
    r"traversal=([0-9.]+) solid=([0-9.]+) veg=([0-9.]+)")
NUM = r"[0-9eE+.-]+"
GPU_RE = re.compile(
    rf"^\[gpu\] total=({NUM}) sky=({NUM}) solid=({NUM}) veg=({NUM}) "
    rf"post=({NUM}) imgui=({NUM}) octreeT=({NUM}) octreeS=({NUM}) "
    rf"sdf=({NUM}) cull=({NUM}) brush=({NUM}) video=({NUM}) "
    rf"cards=({NUM}) impostors=({NUM}) fps=({NUM})")
TABLE_RE = re.compile(r"SDF raymarch table: (\d+) nodes across (\d+) terrain layer")
REV_RE = re.compile(
    r"\[OctreeRaymarchRenderer\] revision (\d+) shared: (\d+) nodes, "
    r"(\d+) roots, (\d+) pool entries, device-local upload ([0-9.]+) ms")
PUB_RE = re.compile(
    r"\[raymarch\] published revision (\d+): (\d+) nodes, build ([0-9.]+) ms "
    r"\(([^)]+)\), publish ([0-9.]+) ms \(upload ([0-9.]+) ms\)")
FRAME_RE = re.compile(r"^\[frame\] ([0-9.]+) ms")
UNIT_RE = re.compile(
    r"\[(GlobalTrees|LisbonForest|MadeiraForest)\] ([^:]+): (\d+) instances, "
    r"(\d+) source nodes, (\d+) foliage clusters, height ([0-9.]+) m, "
    r"leaf ([0-9.]+) m, stamped in ([0-9.]+) s")
LOAD_RE = re.compile(r"\[load\] (Lisbon|Madeira) forest "
                     r"(placement|bake|stamp|total) ([0-9.]+) ms")
GLOBAL_RE = re.compile(r"\[load\] global trees (total|published) ([0-9.]+) ms")
LOADER_RE = re.compile(r"\[load\] loader total ([0-9.]+) ms")
SCENE_LOAD_RE = re.compile(r"LocalScene::loadScene Ok! ([0-9.]+)s")
ERROR_RE = re.compile(r"Validation Error|VUID-|DEVICE_LOST")


def parse_log(path):
    text = open(path, errors="replace").read()
    lines = text.splitlines()
    data = {
        "bench": None,
        "gpu": None,
        "table_nodes": 0,
        "roots": 0,
        "table_build_ms": 0.0,
        "table_upload_ms": 0.0,
        "table_publish_ms": 0.0,
        "table_revision": 0,
        "first_table": None,
        "full_table": None,
        "scene_load_ms": 0.0,
        "loader_ms": 0.0,
        "global_total_ms": 0.0,
        "global_published_ms": 0.0,
        "forest": {},
        "units": [],
        "frames": [],
        "validation": "clean",
    }
    for line in lines:
        m = BENCH_RE.match(line)
        if m:
            data["bench"] = [float(x) for x in m.groups()]
        m = GPU_RE.match(line)
        if m:
            data["gpu"] = [float(x) for x in m.groups()]
        m = SCENE_LOAD_RE.search(line)
        if m:
            data["scene_load_ms"] = float(m.group(1)) * 1000.0
        m = LOADER_RE.search(line)
        if m:
            data["loader_ms"] = float(m.group(1))
        m = LOAD_RE.search(line)
        if m:
            scope, phase, value = m.groups()
            data["forest"].setdefault(scope, {})[phase] = float(value)
        m = GLOBAL_RE.search(line)
        if m:
            kind, value = m.groups()
            data["global_total_ms" if kind == "total" else
                 "global_published_ms"] = float(value)
        m = UNIT_RE.search(line)
        if m:
            data["units"].append(m.groups())
        m = FRAME_RE.match(line)
        if m:
            data["frames"].append(float(m.group(1)))
        m = ERROR_RE.search(line)
        if m:
            data["validation"] = "ERROR"
        # Track every table/revision; summary uses the last full revision.
        m = TABLE_RE.search(line)
        if m:
            nodes, roots = int(m.group(1)), int(m.group(2))
            data["table_nodes"] = nodes
            data["roots"] = roots
        m = REV_RE.search(line)
        if m:
            data["table_revision"] = int(m.group(1))
            data["roots"] = int(m.group(3))
            data["table_upload_ms"] = float(m.group(5))
        m = PUB_RE.search(line)
        if m:
            data["table_revision"] = int(m.group(1))
            data["table_nodes"] = int(m.group(2))
            data["table_build_ms"] = float(m.group(3))
            data["table_publish_ms"] = float(m.group(5))
            data["table_upload_ms"] = float(m.group(6))
            row = (int(m.group(1)), int(m.group(2)), float(m.group(3)),
                   float(m.group(5)), float(m.group(6)))
            if data["first_table"] is None:
                data["first_table"] = row
            data["full_table"] = row
    return data


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    summary = []
    load_rows = []
    unit_rows = []
    frame_rows = []
    measurement_lines = []

    for case, scene, forest_kind, camera in CASES:
        path = os.path.join(LOG_DIR, case + ".log")
        if not os.path.exists(path):
            print("missing", path)
            continue
        d = parse_log(path)
        bench = d["bench"]
        gpu = d["gpu"]
        forest = d["forest"].get(scene, {})
        global_total = d["global_total_ms"]
        global_pub = d["global_published_ms"]
        if forest_kind == "none":
            global_total = 0.0
            global_pub = 0.0
        scene_load = d["scene_load_ms"] or d["loader_ms"]
        if scene == "Main":
            scene_load = d["loader_ms"] or scene_load

        frames = d["frames"]
        frame_stats = None
        if frames:
            frames_sorted = sorted(frames)
            p90 = frames_sorted[max(0, int(0.9 * (len(frames_sorted) - 1)))]
            frame_stats = (len(frames), statistics.median(frames), p90,
                           max(frames))
            frame_rows.append([case, scene, camera, len(frames)] +
                              ["%.3f" % v for v in frame_stats[1:]])

        row = {
            "case": case,
            "scene": scene,
            "forest": forest_kind,
            "camera": camera,
            "scene_load_ms": "%.1f" % scene_load,
            "forest_placement_ms": "%.1f" % forest.get("placement", 0.0),
            "forest_bake_ms": "%.1f" % forest.get("bake", 0.0),
            "forest_stamp_ms": "%.1f" % forest.get("stamp", 0.0),
            "forest_total_ms": "%.1f" % forest.get("total", 0.0),
            "global_forest_total_ms": "%.1f" % global_total,
            "global_forest_published_ms": "%.1f" % global_pub,
            "table_nodes": d["table_nodes"],
            "roots": d["roots"],
            "table_build_ms": "%.1f" % d["table_build_ms"],
            "table_upload_ms": "%.1f" % d["table_upload_ms"],
            "bench_frames": int(bench[0]) if bench else 0,
            "bench_gpu_ms": "%.3f" % bench[1] if bench else "",
            "bench_traversal_ms": "%.3f" % bench[11] if bench else "",
            "bench_solid_ms": "%.3f" % bench[12] if bench else "",
            "bench_veg_ms": "%.3f" % bench[13] if bench else "",
            "bench_cpu_update_ms": "%.3f" % bench[4] if bench else "",
            "bench_cpu_record_ms": "%.3f" % bench[5] if bench else "",
            "bench_cards_ms": "%.3f" % bench[9] if bench else "",
            "bench_impostors_ms": "%.3f" % bench[10] if bench else "",
            "gpu_ms": "%.3f" % gpu[0] if gpu else "",
            "gpu_traversal_ms": "%.3f" % gpu[6] if gpu else "",
            "gpu_shading_ms": "%.3f" % gpu[7] if gpu else "",
            "gpu_solid_ms": "%.3f" % gpu[2] if gpu else "",
            "gpu_veg_ms": "%.3f" % gpu[3] if gpu else "",
            "gpu_sky_ms": "%.3f" % gpu[1] if gpu else "",
            "gpu_post_ms": "%.3f" % gpu[4] if gpu else "",
            "frame_printed": frame_stats[0] if frame_stats else 0,
            "frame_median_ms": "%.1f" % frame_stats[1] if frame_stats else "",
            "frame_p90_ms": "%.1f" % frame_stats[2] if frame_stats else "",
            "frame_max_ms": "%.1f" % frame_stats[3] if frame_stats else "",
            "validation": d["validation"],
        }
        summary.append(row)

        load_rows.append({
            "case": case,
            "scene": scene,
            "terrain_load_ms": "%.1f" % max(0.0, scene_load - forest.get("total", 0.0)),
            "forest_placement_ms": "%.1f" % forest.get("placement", 0.0),
            "forest_bake_ms": "%.1f" % forest.get("bake", 0.0),
            "forest_stamp_ms": "%.1f" % forest.get("stamp", 0.0),
            "forest_total_ms": "%.1f" % forest.get("total", 0.0),
            "global_forest_total_ms": "%.1f" % global_total,
            "global_forest_published_ms": "%.1f" % global_pub,
            "table_build_ms": "%.1f" % d["table_build_ms"],
            "table_upload_ms": "%.1f" % d["table_upload_ms"],
        })

        for unit in d["units"]:
            owner, layer, instances, nodes, clusters, height, leaf, stamp = unit
            unit_rows.append([case, owner, layer.strip(), instances, nodes,
                              clusters, height, leaf, stamp])

        measurement_lines.append("=== %s (%s, %s camera, %s forest)" %
                                 (case, scene, camera, forest_kind))
        for line in open(path, errors="replace"):
            if any(key in line for key in (
                    "[load] loader total", "LocalScene::loadScene Ok!",
                    "[load] global trees", "[load] Lisbon forest",
                    "[load] Madeira forest", "SDF raymarch table",
                    "OctreeRaymarchRenderer] revision", "[raymarch] published",
                    "[Bench]", "[gpu]", "Validation Error", "VUID-",
                    "DEVICE_LOST")):
                measurement_lines.append(line.rstrip())
        measurement_lines.append("")

    def write_csv(name, rows, fieldnames=None):
        if not rows:
            return
        if fieldnames is None:
            fieldnames = list(rows[0].keys())
        with open(os.path.join(OUT_DIR, name), "w", newline="") as f:
            w = csv.DictWriter(f, fieldnames=fieldnames)
            w.writeheader()
            w.writerows(rows)

    write_csv("summary.csv", summary)
    write_csv("load_phases.csv", load_rows)
    with open(os.path.join(OUT_DIR, "forest_units.csv"), "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["case", "owner", "layer", "instances", "source_nodes",
                    "foliage_clusters", "height_m", "leaf_m", "stamp_s"])
        w.writerows(unit_rows)
    with open(os.path.join(OUT_DIR, "frame_stats.csv"), "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["case", "scene", "camera", "printed_frames",
                    "median_ms", "p90_ms", "max_ms"])
        w.writerows(frame_rows)
    with open(os.path.join(OUT_DIR, "measurements.txt"), "w") as f:
        f.write("\n".join(measurement_lines) + "\n")
    print("wrote", OUT_DIR, "cases", len(summary))


if __name__ == "__main__":
    main()
