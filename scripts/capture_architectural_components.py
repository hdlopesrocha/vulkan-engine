#!/usr/bin/env python3
"""Maximum-quality runtime capture harness for TASK A3 reusable architectural
components and geometry system.

Uses the existing production Civilization Labs scene builders and the
`bin/app --serve --headless --local` Maximum-quality agent server at
1280x720. Loads representative residential and religious complete buildings,
captures the lab's full-building framing plus close facade, door/window, roof
transition and structural detail camera views through the existing `/render`
camera-query path (same real SceneDocumentScene/Octree/ModelDocument pipeline,
no separate renderer), and writes logs, PNGs, a structured manifest and
optional baseline-vs-new comparisons under logs/historical-city-task04/runtime/.

Usage (under the shared GPU lock):
  flock -w 7200 /tmp/opencode/vulkan-build-gpu.lock \
      python3 scripts/capture_architectural_components.py \
      --out logs/historical-city-task04/runtime --timeout 600

Baseline before-A3 capture may be produced by passing the archived pre-A3 app:
  ... --app logs/historical-city-task04/runtime/baseline/app-baseline \
      --out logs/historical-city-task04/runtime/baseline --views complete
"""
from __future__ import annotations

import argparse
import json
import math
import os
import sys
import time
from pathlib import Path

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
import capture_civilization_labs as ccl  # noqa: E402

DEFAULT_OUT = ccl.ROOT / "logs" / "historical-city-task04" / "runtime"
BOUNDS_JSON = ccl.ROOT / "logs" / "historical-city-task04" / "measurements" / \
    "architectural_components_measurements.json"

SCENARIOS = [
    # key, lab kind, slug, title, config, front side ('south'|'west'), structural view
    ("res-minho-granite-sobrado", "architecture", "minho-granite-sobrado",
     "Minho granite sobrado (rural residential assembly)",
     {"regionId": "portugal-minho", "styleId": "portuguese-vernacular",
      "typologyId": "casa-de-sobrado", "periodId": "portuguese-19c",
      "year": 1850, "seed": 401}, "south", "stair-external"),
    ("res-beira-whitewashed-house", "architecture", "beira-whitewashed-house",
     "Beira whitewashed house",
     {"regionId": "portugal-beira", "styleId": "portuguese-vernacular",
      "typologyId": "casa-de-sobrado", "periodId": "portuguese-19c",
      "year": 1850, "seed": 402}, "south", "shutters-window"),
    ("res-alentejo-monte", "architecture", "alentejo-monte",
     "Alentejo monte (whitewash, characteristic chimney, azulejo)",
     {"regionId": "portugal-alentejo", "styleId": "portuguese-vernacular",
      "typologyId": "monte", "periodId": "portuguese-19c",
      "year": 1850, "seed": 405}, "south", "chimney-roof"),
    ("res-roman-domus", "architecture", "roman-domus",
     "Roman Iberian domus (courtyard/columns)",
     {"regionId": "portugal", "styleId": "roman-classical", "typologyId": "domus",
      "periodId": "roman-empire", "year": 150, "seed": 407},
     "south", "courtyard-columns"),
    ("rel-romanesque-parish", "religious", "romanesque-parish",
     "Portuguese Romanesque parish church",
     {"regionId": "portugal-minho", "styleId": "portuguese-romanesque",
      "typologyId": "parish-church", "periodId": "portuguese-romanesque",
      "year": 1150, "seed": 302}, "west", "portal-arch"),
    ("rel-gothic-cathedral", "religious", "gothic-cathedral",
     "French Gothic cathedral (pointed arches, flying buttresses)",
     {"regionId": "france", "styleId": "gothic", "typologyId": "cathedral",
      "periodId": "late-middle-ages", "year": 1250, "seed": 304},
     "west", "side-buttresses"),
    ("rel-manueline-monastery", "religious", "manueline-monastery",
     "Manueline monastery (ornament, azulejo, cloister)",
     {"regionId": "portugal-estremadura", "styleId": "portuguese-manueline",
      "typologyId": "monastery", "periodId": "portuguese-manueline",
      "year": 1510, "seed": 305}, "west", "cloister-arcade"),
    ("rel-islamic-mosque", "religious", "islamic-mosque",
     "Islamic hypostyle mosque (horseshoe arcade, sahn)",
     {"regionId": "andalusia", "styleId": "islamic-iberian",
      "typologyId": "mosque", "tradition": "islamic", "periodId": "al-andalus",
      "year": 950, "seed": 309}, "west", "horseshoe-arcade"),
]


def load_bounds(bounds_path: Path) -> dict[str, tuple[list[float], list[float]]]:
    data = json.loads(bounds_path.read_text())
    result = {}
    for entry in data.get("scenarios", []):
        result[entry["key"]] = (entry["boundsMin"], entry["boundsMax"])
    return result


def render_with_camera(base: str, pos, target, fov: float, timeout: float):
    from urllib.request import urlopen
    x, y, z = pos
    tx, ty, tz = target
    url = (f"{base}/render?format=png&ui=0"
           f"&pos={x:.3f},{y:.3f},{z:.3f}"
           f"&target={tx:.3f},{ty:.3f},{tz:.3f}&fov={fov:.2f}")
    started = time.perf_counter()
    with urlopen(url, timeout=timeout) as response:
        data = response.read()
    elapsed = time.perf_counter() - started
    if len(data) < 1024:
        raise RuntimeError(f"render too small: {len(data)} bytes")
    return data, round(elapsed, 3)


def build_views(slug: str, front: str, structural: str, bounds):
    lo, hi = bounds
    width = max(1.0, hi[0] - lo[0])
    depth = max(1.0, hi[2] - lo[2])
    height = max(1.0, hi[1] - lo[1])
    miny = lo[1]
    maxy = hi[1]
    cx = 0.5 * width
    front_sign = 1.0 if front == "south" else -1.0
    front_z = front_sign * 0.5 * depth
    scale = max(width, depth, height)
    views = {}
    # Close facade view (first/front elevation).
    facade_y = miny + 0.45 * height
    facade_dist = max(3.2, min(14.0, max(width, depth) * 0.55))
    views["facade-close"] = (
        [cx + 0.12 * width, facade_y + 0.12 * height,
         front_z + front_sign * facade_dist],
        [cx, facade_y, front_z], 48.0)
    # Door / window close view near the main portal or front entrance.
    door_y = miny + 0.26 * height
    door_dist = max(2.0, min(7.5, width * 0.42))
    views["doors-windows"] = (
        [cx + 0.06 * width, door_y + 0.10 * height,
         front_z + front_sign * door_dist],
        [cx, door_y, front_z], 45.0)
    # Roof transitions/eaves from an elevated south-east/three-quarter angle.
    roof_target_y = maxy - 0.16 * height
    views["roof-eaves"] = (
        [cx + 0.52 * scale, maxy + 0.22 * scale, 0.58 * depth + 0.55 * scale],
        [cx, roof_target_y, 0.0], 46.0)
    if structural == "stair-external":
        views["stair-external"] = (
            [width * 0.78, miny + 0.50 * height, 0.5 * depth + 3.4],
            [width * 0.42, miny + 0.28 * height, 0.5 * depth + 0.4], 46.0)
    elif structural == "shutters-window":
        views["shutters-window"] = (
            [cx - 0.22 * width, miny + 0.30 * height, 0.5 * depth + 2.6],
            [cx - 0.04 * width, miny + 0.28 * height, 0.5 * depth], 42.0)
    elif structural == "chimney-roof":
        views["chimney-roof"] = (
            [cx + 0.38 * width, maxy + 2.4, 0.5 * depth + 0.40 * scale],
            [cx + 0.05 * width, maxy - 0.25 * height, 0.0], 44.0)
    elif structural == "courtyard-columns":
        views["courtyard-columns"] = (
            [width * 0.86, miny + 0.55 * height, 0.55 * depth + 0.35 * scale],
            [cx, miny + 0.22 * height, 0.0], 44.0)
    elif structural == "portal-arch":
        views["portal-arch"] = (
            [cx + 0.6, miny + 0.24 * height, -0.5 * depth - max(2.4, width * 0.26)],
            [cx, miny + 0.25 * height, -0.5 * depth], 42.0)
    elif structural == "side-buttresses":
        views["side-buttresses"] = (
            [width * 0.96, miny + 0.36 * height, -0.14 * depth],
            [cx, miny + 0.34 * height, 0.0], 48.0)
    elif structural == "cloister-arcade":
        views["cloister-arcade"] = (
            [width * 0.88, miny + 0.58 * height, 0.56 * depth + 0.22 * scale],
            [width * 0.78, miny + 0.20 * height, 0.0], 46.0)
    elif structural == "horseshoe-arcade":
        views["horseshoe-arcade"] = (
            [width * 0.86, miny + 0.40 * height, -0.52 * depth - 0.12 * scale],
            [cx, miny + 0.26 * height, -0.05 * depth], 46.0)
    return views


def analyze_image(path: Path) -> dict:
    img = Image.open(path).convert("RGB")
    import numpy as np
    arr = np.asarray(img, dtype=np.float32)
    mean = arr.reshape(-1, 3).mean(axis=0)
    std = arr.reshape(-1, 3).std(axis=0)
    return {
        "width": img.width, "height": img.height,
        "meanRgb": [round(float(v), 2) for v in mean],
        "stdRgb": [round(float(v), 2) for v in std],
        "nonUniform": bool(float(std.mean()) > 2.0),
    }


def compare_png(baseline: Path, current: Path, out_png: Path) -> dict:
    import numpy as np
    a = Image.open(baseline).convert("RGB")
    b = Image.open(current).convert("RGB")
    if a.size != b.size:
        return {"baseline": str(baseline), "sizeMismatch": True}
    aa = np.asarray(a, dtype=np.int16)
    bb = np.asarray(b, dtype=np.int16)
    diff = np.abs(aa - bb)
    side = Image.new("RGB", (a.width * 2, a.height))
    side.paste(a, (0, 0))
    side.paste(b, (a.width, 0))
    out_png.parent.mkdir(parents=True, exist_ok=True)
    side.save(out_png)
    return {
        "baseline": str(baseline),
        "comparisonPng": str(out_png),
        "meanAbsRgbDiff": round(float(diff.mean()), 3),
        "maxChannelDiff": int(diff.max()),
        "changedPixelFractionGt2": round(float((diff.max(axis=2) > 2).mean()), 4),
    }


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--out", default=str(DEFAULT_OUT))
    parser.add_argument("--app", default=str(ccl.APP))
    parser.add_argument("--bounds-json", default=str(BOUNDS_JSON))
    parser.add_argument("--timeout", type=float, default=900.0)
    parser.add_argument("--views", default="all",
                        help="all, complete, or comma-separated view names")
    parser.add_argument("--slugs", default="",
                        help="comma-separated scenario slugs subset")
    parser.add_argument("--baseline-dir", default="",
                        help="directory containing baseline captures/ to compare")
    parser.add_argument("--port", type=int, default=8143)
    args = parser.parse_args()

    out = Path(args.out)
    if not out.is_absolute():
        out = ccl.ROOT / out
    out.mkdir(parents=True, exist_ok=True)
    app = Path(args.app)
    if not app.is_absolute():
        app = ccl.ROOT / app
    if not app.exists():
        raise SystemExit(f"FAIL: missing app binary {app}")
    ccl.APP = app
    bounds = load_bounds(Path(args.bounds_json))
    wanted_views = None if args.views == "all" else {
        v.strip() for v in args.views.split(",") if v.strip()
    }
    wanted_slugs = {s.strip() for s in args.slugs.split(",") if s.strip()}
    baseline_dir = Path(args.baseline_dir) if args.baseline_dir else None
    if baseline_dir and not baseline_dir.is_absolute():
        baseline_dir = ccl.ROOT / baseline_dir

    environment = ccl.collect_environment(out)
    ccl.RUN_CWD = Path("/tmp/opencode/historical-city-task04-cwd")
    ccl.prepare_run_cwd(True)
    xwayland = None
    results = []
    comparisons = []
    all_ok = True
    try:
        xwayland, xdisplay, xauth = ccl.start_xwayland()
        os.environ["XAUTHORITY"] = xauth
        env_extra = {
            "VULKAN_CIVILIZATION_LAB_VIEW": "0",
            "VULKAN_DISABLE_PROCEDURAL_SHADING": "1",
            "VULKAN_DISPLACEMENT": "0",
        }
        server = ccl.AgentServer(out, xdisplay, args.port, "capture-server.log", env_extra)
        try:
            print(f"[components-capture] app={app} starting Maximum agent server ...",
                  flush=True)
            server.start(timeout=max(args.timeout, 1800.0))
            for key, kind, slug, title, config, front, structural in SCENARIOS:
                if wanted_slugs and slug not in wanted_slugs:
                    continue
                if key not in bounds:
                    print(f"[components-capture] skip {slug}: no bounds entry", flush=True)
                    all_ok = False
                    continue
                # Make sure previous content build settled before loading next.
                busy_deadline = time.time() + args.timeout
                while time.time() < busy_deadline:
                    try:
                        state = ccl.http_json(server.base + "/state", timeout=5.0)
                        scene = state.get("scene", {})
                        if not scene.get("contentLoading") and not scene.get("contentBusy"):
                            break
                    except Exception:  # noqa: BLE001
                        pass
                    time.sleep(0.5)
                scene_path = ccl.write_scenario_scene(out, kind, slug, title, config)
                log_offset = server.log_path.stat().st_size if server.log_path.exists() else 0
                started = time.monotonic()
                print(f"[components-capture] {slug} ...", flush=True)
                entry = {
                    "key": key, "kind": kind, "slug": slug, "title": title,
                    "recipe": config, "seed": config.get("seed"),
                    "scene": str(scene_path.relative_to(ccl.ROOT)),
                    "sceneSha256": ccl.sha256_file(scene_path),
                    "capturedUtc": ccl.utc_now(),
                    "quality": "maximum", "resolution": "1280x720",
                    "compatibility": "VULKAN_DISABLE_PROCEDURAL_SHADING=1 VULKAN_DISPLACEMENT=0",
                    "views": [],
                }
                try:
                    response = ccl.send_command(server.ws_url,
                                                {"cmd": "scene.load", "path": str(scene_path)})
                    if not response.get("ok"):
                        raise RuntimeError(f"scene.load rejected: {response}")
                    load_elapsed, text = ccl.wait_scene_ready(
                        server.base, server.proc, server.log_path, log_offset,
                        title, kind, args.timeout)
                    data, render_info = ccl.render_frame(server.base, args.timeout)
                    complete_png = out / "captures" / kind / f"{slug}__complete.png"
                    complete_png.parent.mkdir(parents=True, exist_ok=True)
                    complete_png.write_bytes(data)
                    log_path = out / "logs" / f"{kind}__{slug}.log"
                    log_path.parent.mkdir(parents=True, exist_ok=True)
                    log_path.write_text(text)
                    checks = ccl.analyze_log(text, kind)
                    generation_lines = [
                        line for line in text.splitlines()
                        if line.startswith(ccl.LABS[kind]["generated"])
                    ]
                    width, height = ccl.png_size(data)
                    entry.update({
                        "loadOk": checks["loadOk"],
                        "validationClean": checks["validationClean"],
                        "validationErrors": checks["validationErrors"],
                        "validationWarnings": checks["validationWarnings"],
                        "labErrors": checks["labErrors"],
                        "labGenerationLines": generation_lines,
                        "log": str(log_path.relative_to(ccl.ROOT)),
                        "logOffset": log_offset,
                        "loadSeconds": round(load_elapsed, 3),
                        "durationSeconds": round(time.monotonic() - started, 3),
                        "performance": ccl.parse_performance(text),
                    })
                    if not checks["loadOk"] or not checks["validationClean"] or not generation_lines:
                        # Lab may print an invalid entry; record honestly.
                        pass
                    complete_info = {
                        "view": "complete", "png": str(complete_png.relative_to(ccl.ROOT)),
                        "width": width, "height": height, "bytes": len(data),
                        "sha256": ccl.sha256_bytes(data),
                        "renderSeconds": render_info["seconds"],
                        **analyze_image(complete_png),
                    }
                    entry["views"].append(complete_info)
                    if width != 1280 or height != 720:
                        entry["error"] = f"unexpected complete size {width}x{height}"
                    # Additional camera-query detail views on the same loaded scene.
                    all_views = build_views(slug, front, structural, bounds[key])
                    for view_name, (pos, target, fov) in all_views.items():
                        if wanted_views is not None and view_name not in wanted_views:
                            continue
                        vdata, vseconds = render_with_camera(
                            server.base, pos, target, fov, args.timeout)
                        vpng = out / "captures" / kind / f"{slug}__{view_name}.png"
                        vpng.write_bytes(vdata)
                        vw, vh = ccl.png_size(vdata)
                        entry["views"].append({
                            "view": view_name,
                            "png": str(vpng.relative_to(ccl.ROOT)),
                            "camera": {"position": [round(v, 3) for v in pos],
                                       "target": [round(v, 3) for v in target],
                                       "fov": fov},
                            "width": vw, "height": vh, "bytes": len(vdata),
                            "sha256": ccl.sha256_bytes(vdata),
                            "renderSeconds": vseconds,
                            **analyze_image(vpng),
                        })
                    entry["passed"] = bool(
                        checks["validationClean"] and checks["loadOk"] and
                        generation_lines and width == 1280 and height == 720 and
                        all(v["width"] == 1280 and v["height"] == 720
                            for v in entry["views"]))
                except Exception as e:  # noqa: BLE001
                    entry["passed"] = False
                    entry["error"] = str(e)
                    try:
                        seg = server.log_path.read_text(errors="replace")
                        log_path = out / "logs" / f"{kind}__{slug}.log"
                        log_path.write_text(seg)
                        entry.update(ccl.analyze_log(seg, kind))
                    except Exception:  # noqa: BLE001
                        pass
                all_ok = all_ok and entry.get("passed", False)
                # Baseline comparisons (matching slug + view filenames).
                if baseline_dir and entry.get("passed"):
                    for view in entry.get("views", []):
                        base_png = baseline_dir / "captures" / kind / \
                            f"{slug}__{view['view']}.png"
                        if not base_png.exists():
                            continue
                        cur_png = ccl.ROOT / view["png"]
                        comp_png = out / "comparisons" / \
                            f"{kind}__{slug}__{view['view']}-baseline-vs-after.png"
                        cmp = compare_png(base_png, cur_png, comp_png)
                        cmp.update({"scenario": key, "view": view["view"],
                                    "afterPng": view["png"],
                                    "baselinePng": str(base_png.relative_to(ccl.ROOT))
                                    if str(base_png).startswith(str(ccl.ROOT)) else str(base_png)})
                        comparisons.append(cmp)
                        view["baselineComparison"] = cmp
                results.append(entry)
                print(f"[components-capture] {slug} "
                      f"{'PASS' if entry.get('passed') else 'FAIL'} "
                      f"{entry.get('durationSeconds', 0):.1f}s "
                      f"views={len(entry.get('views', []))}"
                      + (f" error={entry.get('error')}" if entry.get("error") else ""),
                      flush=True)
                manifest = {
                    "format": "historical-architectural-components-runtime-manifest",
                    "version": 1, "quality": "maximum", "resolution": "1280x720",
                    "app": str(app), "appSha256": ccl.sha256_file(app),
                    "compatibility": "VULKAN_DISABLE_PROCEDURAL_SHADING=1 VULKAN_DISPLACEMENT=0",
                    "environment": environment,
                    "updatedUtc": ccl.utc_now(),
                    "scenarios": results,
                    "comparisons": comparisons,
                }
                (out / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
        finally:
            server.stop()
    finally:
        if xwayland is not None:
            xwayland.terminate()
            try:
                xwayland.wait(timeout=5)
            except Exception:  # noqa: BLE001
                xwayland.kill()
    print(f"[components-capture] scenarios={len(results)} allPassed={all_ok} "
          f"comparisons={len(comparisons)}", flush=True)
    return 0 if all_ok and results else 1


if __name__ == "__main__":
    raise SystemExit(main())
