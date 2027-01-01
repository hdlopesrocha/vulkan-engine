#!/usr/bin/env python3
"""Task M7 bounded GPU tile-local primary-ordering experiment driver.

Runs the real debug app headlessly at Maximum quality (1280x720, fixed Test
scene/camera, frozen clock, fixed ready-frame budget) in an isolated run CWD.
Warmups populate the shared pipeline cache; measured baseline (production
fullscreen trace) and tile-local (16x16 Morton-ordered tile quads) runs are
interleaved. Captures genuine exit screenshots, compares pixels with
scripts/png_diff.py, executes an instrumented counter pair using the identical
OCTREE_TRAVERSAL_STATS flat trace fragment module plus VULKAN_VISIBILITY_STATS,
runs a default-off proof pair, and executes GPU-assisted validation runs for
both arms. All logs, PNGs, raw JSON and CSV stay under --out; GPU work is
serialized by the caller under /tmp/opencode/vulkan-build-gpu.lock.
"""
from __future__ import annotations

import argparse
import csv
import hashlib
import json
import math
import os
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BIN = ROOT / "bin"
DEFAULT_OUT = ROOT / "logs" / "morton-coherent-ray-batching" / "m7-gpu-tile-local-prototype"


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as handle:
        for chunk in iter(lambda: handle.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def read_text(path: Path) -> str:
    try:
        return path.read_text(encoding="utf-8", errors="replace")
    except OSError:
        return ""


def parse_value(token: str):
    try:
        if re.fullmatch(r"[-+]?\d+", token):
            return int(token)
        return float(token)
    except ValueError:
        return token


def parse_kv(text: str) -> dict:
    out = {}
    for token in text.split():
        if "=" not in token:
            continue
        key, value = token.split("=", 1)
        out[key] = parse_value(value)
    return out


BENCH_RE = re.compile(r"^\[Bench\] frames=(\d+)\s+(.*)$", re.MULTILINE)
M7_RE = re.compile(r"^\[M7 Bench\] frames=(\d+)\s+(.*)$", re.MULTILINE)
VIS_GLOBAL_RE = re.compile(
    r"^\[OctreeRaymarchRenderer\] visibility stats:\s+(.*)$", re.MULTILINE)
VIS_CLASS_RE = re.compile(
    r"^\[OctreeRaymarchRenderer\] visibility class=(\w+)\s+(.*)$", re.MULTILINE)
VIS_TOTAL_RE = re.compile(
    r"^\[OctreeRaymarchRenderer\] visibility totals:\s+(.*)$", re.MULTILINE)
TRAVERSAL_RE = re.compile(
    r"^\[OctreeRaymarchRenderer\] traversal stats:\s+(.*)$", re.MULTILINE)
CACHE_ID_RE = re.compile(
    r"ven_([0-9a-f]+)-dev_([0-9a-f]+)-drv_([0-9a-f]+)-api_([0-9.]+)")
VALIDATION_TAG_RE = re.compile(
    r"Validation Error|VUID-|ERROR: |DEVICE_LOST|device lost|context is lost")


def scan_validation(text: str) -> list[str]:
    return [line for line in text.splitlines() if VALIDATION_TAG_RE.search(line)]


def parse_log(path: Path) -> dict:
    text = read_text(path)
    bench = {}
    m7 = {}
    match = BENCH_RE.search(text)
    if match:
        bench = {"frames": int(match.group(1)), **parse_kv(match.group(2))}
    match = M7_RE.search(text)
    if match:
        m7 = {"frames": int(match.group(1)), **parse_kv(match.group(2))}
    vis_globals = {}
    match = VIS_GLOBAL_RE.search(text)
    if match:
        vis_globals = parse_kv(match.group(1))
    vis_classes = {}
    for m in VIS_CLASS_RE.finditer(text):
        vis_classes[m.group(1)] = parse_kv(m.group(2))
    vis_totals = {}
    match = VIS_TOTAL_RE.search(text)
    if match:
        vis_totals = parse_kv(match.group(1))
    traversal = {}
    match = TRAVERSAL_RE.search(text)
    if match:
        traversal = parse_kv(match.group(1))
    cache_id = CACHE_ID_RE.search(text)
    active_tile = "tile-local primary active" in text
    active_stats = "traversal stats trace active" in text
    fallback_tile = "tile-local primary fallback=" in text
    fallback_stats = "traversal stats trace fallback" in text
    compiled_tile = re.findall(
        r"\[OctreeRaymarchRenderer\] tile-local traversal pipeline=(\S+) "
        r"\(([^,]+), compiled in (\d+) ms\)", text)
    compiled_stats = re.findall(
        r"\[OctreeRaymarchRenderer\] traversal pipeline=(\S+) \(flat-stats, "
        r"compiled in (\d+) ms\)", text)
    return {
        "log": str(path),
        "bench": bench,
        "m7": m7,
        "visibility_globals": vis_globals,
        "visibility_classes": vis_classes,
        "visibility_totals": vis_totals,
        "traversal": traversal,
        "cache_identity": {
            "vendor_id": f"0x{cache_id.group(1)}" if cache_id else None,
            "device_id": f"0x{cache_id.group(2)}" if cache_id else None,
            "driver_version_hex": cache_id.group(3) if cache_id else None,
            "api_version": cache_id.group(4) if cache_id else None,
        },
        "tile_local_active": active_tile,
        "stats_trace_active": active_stats,
        "tile_local_fallback": fallback_tile,
        "stats_trace_fallback": fallback_stats,
        "tile_pipeline_compiles": [
            {"pipeline": p, "label": label, "ms": int(ms)}
            for p, label, ms in compiled_tile
        ],
        "stats_pipeline_compiles": [
            {"pipeline": p, "ms": int(ms)} for p, ms in compiled_stats
        ],
        "validation_lines": scan_validation(text),
    }


def percentile(values: list[float], p: float) -> float | None:
    if not values:
        return None
    ordered = sorted(values)
    if len(ordered) == 1:
        return ordered[0]
    rank = (len(ordered) - 1) * p / 100.0
    lo = math.floor(rank)
    hi = math.ceil(rank)
    if lo == hi:
        return ordered[lo]
    return ordered[lo] + (ordered[hi] - ordered[lo]) * (rank - lo)


def stats(values: list[float]) -> dict:
    if not values:
        return {}
    mean = sum(values) / len(values)
    variance = (sum((v - mean) ** 2 for v in values) / (len(values) - 1)
                if len(values) > 1 else 0.0)
    q25 = percentile(values, 25.0)
    q75 = percentile(values, 75.0)
    return {
        "n": len(values),
        "mean": mean,
        "median": percentile(values, 50.0),
        "p95": percentile(values, 95.0),
        "min": min(values),
        "max": max(values),
        "stddev": math.sqrt(variance),
        "iqr": (q75 - q25) if q25 is not None and q75 is not None else None,
    }


def setup_run_cwd(out: Path) -> Path:
    cwd = out / "run-cwd"
    if cwd.exists():
        shutil.rmtree(cwd)
    cwd.mkdir(parents=True)
    skip = {
        "screenshot.png", "pipeline_cache.bin", "procedural_materials.bin",
        "surface_effects.json", "imgui.ini", "app", "server", "cache",
    }
    app_path = (BIN / "app").resolve()
    for entry in BIN.iterdir():
        name = entry.name
        if name in skip:
            continue
        os.symlink(entry.resolve(), cwd / name)
    os.symlink(app_path, cwd / "app")
    cache = BIN / "pipeline_cache.bin"
    if cache.is_file():
        shutil.copy2(cache, cwd / "pipeline_cache.bin")
    cache_store = BIN / "cache"
    if cache_store.is_dir():
        # Copy the persistent pipeline-cache store so this experiment cannot
        # mutate bin/cache and each run group owns its warm-cache state.
        shutil.copytree(cache_store, cwd / "cache")
    return cwd


def display_works(display: str, xauthority: str | None) -> bool:
    env = os.environ.copy()
    env.pop("WAYLAND_DISPLAY", None)
    env["DISPLAY"] = display
    if xauthority:
        env["XAUTHORITY"] = xauthority
    try:
        return subprocess.run(["xdpyinfo", "-display", display],
                              env=env, stdout=subprocess.DEVNULL,
                              stderr=subprocess.DEVNULL, timeout=4,
                              check=False).returncode == 0
    except Exception:  # noqa: BLE001
        return False


def start_xwayland(out: Path, run_id: str) -> tuple[subprocess.Popen, str, str]:
    """Start a private nested Xwayland on the active Wayland session.

    The user's primary :0 display can be stale/unresponsive while a nested
    Xwayland preserves DRI3/Present for the real RADV GPU (plain Xvfb would
    fall back to software llvmpipe and is intentionally not used).
    """
    xauth = shutil.which("xauth")
    if not xauth:
        raise RuntimeError("xauth is required to start a private Xwayland")
    for num in range(100, 130):
        display = f":{num}"
        if Path(f"/tmp/.X{num}-lock").exists() or \
                Path(f"/tmp/.X11-unix/X{num}").exists():
            continue
        auth_file = out / f"xwayland-xauth-{run_id}-{num}"
        try:
            auth_file.unlink()
        except FileNotFoundError:
            pass
        subprocess.run([
            xauth, "-f", str(auth_file), "add", display, ".",
            "0123456789abcdef0123456789abcdef"],
            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=False)
        log_path = out / f"xwayland-{run_id}-{num}.log"
        log_handle = open(log_path, "w", encoding="utf-8")
        proc = subprocess.Popen([
            "Xwayland", display, "-rootless", "-noreset", "-accessx",
            "-core", "-auth", str(auth_file)],
            stdout=log_handle, stderr=subprocess.STDOUT)
        deadline = time.monotonic() + 8.0
        while time.monotonic() < deadline:
            if proc.poll() is not None:
                break
            if display_works(display, str(auth_file)):
                return proc, display, str(auth_file)
            time.sleep(0.2)
        if proc.poll() is None:
            proc.terminate()
            try:
                proc.wait(timeout=3)
            except subprocess.TimeoutExpired:
                proc.kill()
        log_handle.close()
    raise RuntimeError("could not start a private nested Xwayland display")


def base_env(display: str, xauthority: str) -> dict[str, str]:
    env = {k: v for k, v in os.environ.items()
           if not k.startswith("VULKAN_") and k != "WAYLAND_DISPLAY"}
    env.update({
        "DISPLAY": display,
        "XAUTHORITY": xauthority,
        "ALERT_MODE": "off",
        "VULKAN_HIDE_UI": "1",
        "VULKAN_HIDE_WINDOW": "1",
        "VULKAN_REMOTE": "off",
        "VULKAN_GRAPHICS_QUALITY": "maximum",
        "VULKAN_WINDOW_WIDTH": "1280",
        "VULKAN_WINDOW_HEIGHT": "720",
        "VULKAN_GENERATE_SCENE": "test",
        "VULKAN_TEST_SCENE_CLEAN": "1",
        "VULKAN_NO_TREES": "1",
        "VULKAN_CAMERA_PATH": "static",
        "VULKAN_CLOUD_TIME": "0",
        "VULKAN_SIM_PAUSED": "1",
        "VULKAN_BENCH_REPORT": "1",
        "VULKAN_TILE_LOCAL_PRIMARY_BENCH": "1",
    })
    return env


def run_app(cwd: Path, out: Path, name: str, env: dict[str, str],
            frames: int, timeout: float) -> dict:
    log_path = out / f"{name}.log"
    png_path = out / f"{name}.png"
    shot = cwd / "screenshot.png"
    if shot.exists():
        shot.unlink()
    run_env = env.copy()
    run_env["VULKAN_BENCH_EXIT_AFTER"] = str(frames)
    cmd = [str(cwd / "app"), "--local"]
    with open(log_path, "wb") as log_handle:
        try:
            proc = subprocess.run(cmd, cwd=cwd, env=run_env, stdout=log_handle,
                                  stderr=subprocess.STDOUT, timeout=timeout)
            rc = proc.returncode
        except subprocess.TimeoutExpired:
            rc = -9
    if shot.is_file():
        shutil.copy2(shot, png_path)
    parsed = parse_log(log_path)
    parsed["name"] = name
    parsed["returncode"] = rc
    parsed["requested_frames"] = frames
    parsed["png"] = str(png_path) if png_path.is_file() else None
    parsed["png_sha256"] = sha256_file(png_path) if png_path.is_file() else None
    parsed["command"] = cmd
    parsed["env"] = {k: v for k, v in run_env.items() if k.startswith("VULKAN_")}
    if rc != 0:
        parsed["error"] = f"app exited rc={rc}"
    elif parsed["validation_lines"]:
        parsed["error"] = "validation diagnostics found"
    return parsed


def arm_env(arm: str, mode: str, display: str,
            xauthority: str) -> dict[str, str]:
    env = base_env(display, xauthority)
    env["VULKAN_TILE_LOCAL_PRIMARY_BENCH"] = "1"
    if arm == "tile_local":
        env["VULKAN_TILE_LOCAL_PRIMARY"] = "1"
    if mode == "counters":
        env["VULKAN_TILE_LOCAL_PRIMARY_STATS"] = "1"
        env["VULKAN_VISIBILITY_STATS"] = "1"
    elif mode == "validation":
        env["VULKAN_GPU_ASSISTED"] = "1"
    return env


def png_diff(a: Path, b: Path) -> dict:
    proc = subprocess.run(
        [sys.executable, str(ROOT / "scripts" / "png_diff.py"),
         str(a), str(b)],
        capture_output=True, text=True, check=False)
    text = (proc.stdout + proc.stderr).strip()
    result = {"tool": "scripts/png_diff.py", "raw": text,
              "returncode": proc.returncode}
    if proc.returncode == 0:
        m = re.search(
            r"pixels=(\d+)x(\d+)\s+mean=([0-9.]+)\s+differing=([0-9.]+)\s+max=(\d+)",
            text)
        if m:
            result.update({
                "width": int(m.group(1)), "height": int(m.group(2)),
                "mean": float(m.group(3)),
                "differing_pct": float(m.group(4)),
                "max": int(m.group(5)),
            })
    return result


def gather_environment(out: Path, cwd: Path, args, display: str,
                       xauthority: str, xwayland_log: Path | None) -> dict:
    def cmd_text(cmd: list[str]) -> str:
        try:
            return subprocess.run(cmd, capture_output=True, text=True,
                                  timeout=15, check=False).stdout.strip()
        except Exception as exc:  # noqa: BLE001
            return f"error: {exc}"

    shader_paths = [
        "bin/shaders/renderer/octree/TileLocalTrace.vert.spv",
        "bin/shaders/renderer/octree/OctreeRaymarchTraceStatsFlat.frag.spv",
        "bin/shaders/renderer/octree/OctreeRaymarchTraceFlat.frag.spv",
        "bin/shaders/renderer/octree/OctreeRaymarchTrace.frag.spv",
        "bin/shaders/renderer/Fullscreen.vert.spv",
    ]
    return {
        "timestamp_utc": subprocess.run(
            ["date", "-u", "+%Y-%m-%dT%H:%M:%SZ"],
            capture_output=True, text=True, check=False).stdout.strip(),
        "hostname": os.uname().nodename,
        "kernel": os.uname().release,
        "machine": os.uname().machine,
        "cpu_model": next((line.split(":", 1)[1].strip()
                           for line in read_text(Path("/proc/cpuinfo")).splitlines()
                           if line.startswith("model name")), "unknown"),
        "logical_cpus": os.cpu_count(),
        "lscpu": cmd_text(["lscpu"]),
        "git_head": cmd_text(["git", "-C", str(ROOT), "rev-parse", "HEAD"]),
        "git_status_short": cmd_text(["git", "-C", str(ROOT), "status", "--short"]),
        "binary": {
            "path": str(BIN / "app"),
            "sha256": sha256_file(BIN / "app"),
            "bytes": (BIN / "app").stat().st_size,
        },
        "shaders": {
            path: {
                "exists": (ROOT / path).is_file(),
                "sha256": sha256_file(ROOT / path) if (ROOT / path).is_file() else None,
                "bytes": (ROOT / path).stat().st_size if (ROOT / path).is_file() else None,
            } for path in shader_paths
        },
        "pipeline_cache": {
            "source": str(BIN / "pipeline_cache.bin"),
            "source_exists": (BIN / "pipeline_cache.bin").is_file(),
            "source_bytes": (BIN / "pipeline_cache.bin").stat().st_size
            if (BIN / "pipeline_cache.bin").is_file() else 0,
            "run_cwd_copy": str(cwd / "pipeline_cache.bin"),
            "run_cwd_copy_exists": (cwd / "pipeline_cache.bin").is_file(),
            "run_cwd_copy_bytes": (cwd / "pipeline_cache.bin").stat().st_size
            if (cwd / "pipeline_cache.bin").is_file() else 0,
        },
        "gpu_sysfs": {
            "vendor": read_text(Path("/sys/class/drm/card1/device/vendor")).strip(),
            "device": read_text(Path("/sys/class/drm/card1/device/device")).strip(),
        },
        "display": {
            "display": display,
            "xauthority": xauthority,
            "xwayland_log": str(xwayland_log) if xwayland_log else None,
            "note": "private nested Xwayland on active Wayland session (DRI3/Present -> real RADV GPU)",
        },
        "args": vars(args),
        "gpu_environment_policy": {
            "scene": "Test (clean, Cube)",
            "resolution": "1280x720",
            "quality": "maximum",
            "camera_path": "static (scene default camera)",
            "cloud_time": "0",
            "sim_paused": "1",
            "diagnostics": "debug build with validation layers; VULKAN_GPU_ASSISTED=1 for validation pair",
            "hardware_counters": "unavailable (perf_event_paranoid=4, no rgp/umr/CAP_PERFMON)",
        },
    }


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--out", default=str(DEFAULT_OUT))
    parser.add_argument("--frames", type=int, default=32)
    parser.add_argument("--repeats", type=int, default=5)
    parser.add_argument("--counter-frames", type=int, default=16)
    parser.add_argument("--counter-repeats", type=int, default=2)
    parser.add_argument("--validation-frames", type=int, default=4)
    parser.add_argument("--default-off-frames", type=int, default=8)
    parser.add_argument("--warmup-frames", type=int, default=4)
    parser.add_argument("--timeout", type=float, default=1800.0)
    parser.add_argument("--display", default="")
    parser.add_argument("--xauthority", default="")
    args = parser.parse_args()
    out = Path(args.out).resolve()
    out.mkdir(parents=True, exist_ok=True)
    xwayland_proc = None
    xwayland_log = None
    display = args.display or os.environ.get("DISPLAY", ":0")
    xauthority = args.xauthority or os.environ.get("XAUTHORITY", "")
    if not (args.display and display_works(display, xauthority or None)):
        xwayland_proc, display, xauthority = start_xwayland(
            out, time.strftime("%H%M%S"))
        xwayland_log = next(out.glob("xwayland-*.log"), None)
    subdirs = {
        "warmup": out / "warmup",
        "timings": out / "timings",
        "captures": out / "captures",
        "counters": out / "counters",
        "default_off": out / "default-off",
        "validation": out / "validation",
    }
    for path in subdirs.values():
        path.mkdir(parents=True, exist_ok=True)
    cwd = setup_run_cwd(out)
    summary = {
        "schema": "m7-gpu-tile-local-primary-v1",
        "status": "running",
        "environment": gather_environment(out, cwd, args, display, xauthority,
                                          xwayland_log),
        "runs": {},
        "aggregate": {},
        "diff": {},
        "counters_equal": None,
        "validation_clean": None,
        "default_off_proof": {},
    }
    summary_path = out / "summary.json"
    try:
        # Pipeline warmups (timing module and stats module, both arms) share one
        # isolated pipeline cache; their compile lines are kept as evidence.
        for arm in ("baseline", "tile_local"):
            for mode in ("timing", "counters"):
                r = run_app(cwd, subdirs["warmup"], f"{arm}.{mode}",
                            arm_env(arm, mode, display, xauthority),
                            args.warmup_frames, args.timeout)
                summary["runs"][f"warmup/{arm}.{mode}"] = r
                if r["returncode"] != 0:
                    raise RuntimeError(f"warmup {arm}/{mode} failed: {r.get('error')}")

        # Interleaved measured matrix.
        timing_runs = {"baseline": [], "tile_local": []}
        header = [
            "arm", "rep", "requested_frames", "frames", "tile_local", "stats",
            "traversal_mean", "traversal_median", "traversal_p95",
            "traversal_stddev", "gpu_mean", "gpu_median", "gpu_p95",
            "gpu_stddev", "solid_shade_mean", "solid_shade_median",
            "wall_rc", "log", "png",
        ]
        csv_path = subdirs["timings"] / "results.csv"
        with open(csv_path, "w", newline="", encoding="utf-8") as csv_handle:
            writer = csv.writer(csv_handle)
            writer.writerow(header)
            for rep in range(1, args.repeats + 1):
                order = ["baseline", "tile_local"] if rep % 2 == 1 \
                    else ["tile_local", "baseline"]
                for arm in order:
                    name = f"{arm}.{rep}"
                    r = run_app(cwd, subdirs["timings"], name,
                                arm_env(arm, "timing", display, xauthority),
                                args.frames, args.timeout)
                    summary["runs"][f"timings/{name}"] = r
                    timing_runs[arm].append(r)
                    # Preserve every capture, and the canonical rep-1 pair.
                    if r.get("png"):
                        shutil.copy2(r["png"], subdirs["captures"] / f"{name}.png")
                    m7 = r.get("m7", {})
                    bench = r.get("bench", {})
                    writer.writerow([
                        arm, rep, args.frames, m7.get("frames", ""),
                        m7.get("tile_local", ""), m7.get("stats", ""),
                        m7.get("traversal_mean", ""), m7.get("traversal_median", ""),
                        m7.get("traversal_p95", ""), m7.get("traversal_stddev", ""),
                        m7.get("gpu_mean", ""), m7.get("gpu_median", ""),
                        m7.get("gpu_p95", ""), m7.get("gpu_stddev", ""),
                        m7.get("solid_shade_mean", ""),
                        m7.get("solid_shade_median", ""), r["returncode"],
                        r["log"], r.get("png") or "",
                    ])
                    csv_handle.flush()
                    if r["returncode"] != 0:
                        raise RuntimeError(f"timing {name} failed: {r.get('error')}")
                    if not m7:
                        raise RuntimeError(f"timing {name} missing [M7 Bench]")
                    if r["visibility_totals"]:
                        # Timing arms have visibility stats disabled.
                        raise RuntimeError(f"timing {name} unexpectedly has stats")
                    if arm == "tile_local":
                        if not r["tile_local_active"]:
                            raise RuntimeError(f"tile_local arm {name} did not activate: "
                                               f"fallback={r['tile_local_fallback']}")
                    else:
                        if r["tile_local_active"]:
                            raise RuntimeError(f"baseline arm {name} activated tile-local")

        # Cross-repetition aggregate over the per-run measured summaries.
        for arm, runs in timing_runs.items():
            if not runs:
                continue
            summary["aggregate"][arm] = {
                "traversal_median_across_runs": stats([
                    float(r["m7"]["traversal_median"]) for r in runs]),
                "traversal_mean_across_runs": stats([
                    float(r["m7"]["traversal_mean"]) for r in runs]),
                "gpu_median_across_runs": stats([
                    float(r["m7"]["gpu_median"]) for r in runs]),
                "gpu_mean_across_runs": stats([
                    float(r["m7"]["gpu_mean"]) for r in runs]),
                "solid_shade_median_across_runs": stats([
                    float(r["m7"]["solid_shade_median"]) for r in runs]),
                "frames": [r["m7"]["frames"] for r in runs],
            }

        # Pixel parity and noise floor from the genuine Maximum captures.
        cap_dir = subdirs["captures"]
        base1 = cap_dir / "baseline.1.png"
        tile1 = cap_dir / "tile_local.1.png"
        summary["diff"]["baseline_vs_tile_rep1"] = png_diff(base1, tile1)
        if args.repeats >= 2:
            summary["diff"]["baseline_vs_baseline_rep1_rep2"] = png_diff(
                base1, cap_dir / "baseline.2.png")
            summary["diff"]["tile_vs_tile_rep1_rep2"] = png_diff(
                tile1, cap_dir / "tile_local.2.png")
        shutil.copy2(base1, cap_dir / "baseline.png")
        shutil.copy2(tile1, cap_dir / "tile_local_morton.png")
        summary["diff"]["canonical_baseline_vs_tile_local"] = summary["diff"][
            "baseline_vs_tile_rep1"]

        # Instrumented work-counter matrix: identical stats fragment module in
        # both arms, plus identical visibility stats env. Counter budget and
        # interleaved repeats quantify the run-to-run visibility-counter noise
        # floor observed in the pre-measurement smoke attempt.
        counter_runs = {"baseline": [], "tile_local": []}
        for rep in range(1, args.counter_repeats + 1):
            order = ["baseline", "tile_local"] if rep % 2 == 1 \
                else ["tile_local", "baseline"]
            for arm in order:
                name = f"{arm}.{rep}"
                r = run_app(cwd, subdirs["counters"], name,
                            arm_env(arm, "counters", display, xauthority),
                            args.counter_frames, args.timeout)
                summary["runs"][f"counters/{name}"] = r
                counter_runs[arm].append(r)
                if r["returncode"] != 0:
                    raise RuntimeError(f"counters {name} failed: {r.get('error')}")
                if not r["stats_trace_active"] and not r["tile_local_active"]:
                    raise RuntimeError(f"counters {name} stats trace inactive")
                if not r["traversal"] or not r["visibility_totals"]:
                    raise RuntimeError(f"counters {name} missing stats output")
                if arm == "tile_local" and not r["tile_local_active"]:
                    raise RuntimeError(f"counters {name} did not activate")
        base_c = counter_runs["baseline"][0]
        tile_c = counter_runs["tile_local"][0]
        all_counter = counter_runs["baseline"] + counter_runs["tile_local"]
        pixels_per_frame = 1280 * 720

        def active_frames(run: dict) -> int:
            rays = run["traversal"].get("rays", 0)
            return int(rays // pixels_per_frame) if rays % pixels_per_frame == 0 else 0

        def normalized_traversal(run: dict) -> dict:
            active = active_frames(run)
            if active <= 0:
                return {}
            out = {}
            for key, value in run["traversal"].items():
                if key == "maxIters":
                    out[key] = value
                elif isinstance(value, int):
                    out[key] = value // active if value % active == 0 else value / active
                else:
                    out[key] = value / active
            return out

        traversal_raw_all_equal = all(
            r["traversal"] == base_c["traversal"] for r in all_counter)
        normalized_all_equal = all(
            normalized_traversal(r) == normalized_traversal(base_c)
            for r in all_counter)
        traversal_all_equal = normalized_all_equal
        visibility_exact_equal = all(
            r["visibility_globals"] == base_c["visibility_globals"] and
            r["visibility_totals"] == base_c["visibility_totals"] and
            r["visibility_classes"] == base_c["visibility_classes"]
            for r in counter_runs["tile_local"])
        summary["counters"] = {
            "tile_morton_traversal": {
                "active_frames_per_run": {r["name"]: active_frames(r) for r in all_counter},
                "baseline_rep1": base_c["traversal"],
                "tile_local_rep1": tile_c["traversal"],
                "raw_totals_exact_equal_all_runs": traversal_raw_all_equal,
                "per_active_frame_exact_equal_all_runs": normalized_all_equal,
                "normalized_rep1": normalized_traversal(base_c),
            },
            "visibility_rep1": {
                "baseline_globals": base_c["visibility_globals"],
                "tile_local_globals": tile_c["visibility_globals"],
                "baseline_totals": base_c["visibility_totals"],
                "tile_local_totals": tile_c["visibility_totals"],
                "baseline_classes": base_c["visibility_classes"],
                "tile_local_classes": tile_c["visibility_classes"],
                "exact_equal": visibility_exact_equal,
                "note": ("Visibility counters accumulate across all rendered "
                         "frames (including pre-ready frames) and vary "
                         "run-to-run; compare per-active-frame normalized "
                         "analysis and same-frame-count repeats."),
            },
            "run_to_run": [
                {
                    "run": r["name"],
                    "active_frames": active_frames(r),
                    "traversal": r["traversal"],
                    "normalized_traversal": normalized_traversal(r),
                    "visibility_globals": r["visibility_globals"],
                    "visibility_totals": r["visibility_totals"],
                    "visibility_classes": r["visibility_classes"],
                } for r in all_counter
            ],
        }
        summary["counters_equal"] = traversal_all_equal and visibility_exact_equal
        summary["traversal_counters_exact_equal"] = traversal_all_equal
        summary["traversal_counters_raw_totals_exact_equal"] = traversal_raw_all_equal
        summary["visibility_counters_exact_equal"] = visibility_exact_equal

        # Default-off proof: unset vs explicit 0 with identical short budget.
        default_off = {}
        for label, value in (("unset", None), ("zero", "0")):
            env = base_env(display, xauthority)
            env["VULKAN_TILE_LOCAL_PRIMARY_BENCH"] = "1"
            if value is not None:
                env["VULKAN_TILE_LOCAL_PRIMARY"] = value
            r = run_app(cwd, subdirs["default_off"], label, env,
                        args.default_off_frames, args.timeout)
            summary["runs"][f"default-off/{label}"] = r
            default_off[label] = r
            if r["returncode"] != 0:
                raise RuntimeError(f"default-off {label} failed: {r.get('error')}")
            if r["tile_local_active"] or r["stats_trace_active"]:
                raise RuntimeError(f"default-off {label} activated opt-in path")
            text = read_text(Path(r["log"]))
            if ("tile-local primary prototype" in text or
                    "tile-local traversal pipeline" in text):
                raise RuntimeError(f"default-off {label} loaded M7 opt-in path")
        summary["default_off_proof"] = {
            "unset_png": default_off["unset"].get("png"),
            "zero_png": default_off["zero"].get("png"),
            "diff": png_diff(Path(default_off["unset"]["png"]),
                             Path(default_off["zero"]["png"])),
            "unset_sha256": default_off["unset"].get("png_sha256"),
            "zero_sha256": default_off["zero"].get("png_sha256"),
            "unset_tile_local_active": default_off["unset"]["tile_local_active"],
            "zero_tile_local_active": default_off["zero"]["tile_local_active"],
            "unset_compile_absent": not default_off["unset"]["tile_pipeline_compiles"],
            "zero_compile_absent": not default_off["zero"]["tile_pipeline_compiles"],
            "production_trace_variant_seen": all(
                "shader variant trace=flat" in read_text(Path(r["log"]))
                for r in default_off.values()),
        }
        # Parity gate against the measured run-to-run noise floor (the unseen
        # default-off pair and same-arm repeats), with explicit absolute caps.
        diffs = summary["diff"]
        noise_diffs = [
            v for k, v in diffs.items()
            if k in ("baseline_vs_baseline_rep1_rep2",
                     "tile_vs_tile_rep1_rep2")
        ]
        noise_diffs.append(summary["default_off_proof"]["diff"])
        noise_valid = [d for d in noise_diffs if "mean" in d]
        canonical = summary["diff"]["baseline_vs_tile_rep1"]
        if "mean" in canonical and noise_valid:
            noise_mean = max(d["mean"] for d in noise_valid)
            noise_diff = max(d["differing_pct"] for d in noise_valid)
            noise_max = max(d["max"] for d in noise_valid)
            summary["parity"] = {
                "baseline_vs_tile": canonical,
                "noise_floor_mean": noise_mean,
                "noise_floor_differing_pct": noise_diff,
                "noise_floor_max": noise_max,
                "mean_limit": max(0.05, noise_mean * 1.5),
                "differing_limit_pct": max(0.10, noise_diff * 1.5),
                "max_limit": max(512, noise_max),
                "within_noise": (
                    canonical["mean"] <= max(0.05, noise_mean * 1.5) and
                    canonical["differing_pct"] <= max(0.10, noise_diff * 1.5) and
                    canonical["max"] <= max(512, noise_max)),
            }

        # GPU-assisted validation pair (Maximum, fixed budget).
        validation_runs = {}
        for arm in ("baseline", "tile_local"):
            r = run_app(cwd, subdirs["validation"], arm,
                        arm_env(arm, "validation", display, xauthority),
                        args.validation_frames, args.timeout)
            summary["runs"][f"validation/{arm}"] = r
            validation_runs[arm] = r
        all_logs = list(out.rglob("*.log"))
        validation_lines = []
        by_log = {}
        for log_path in sorted(all_logs):
            lines = scan_validation(read_text(log_path))
            if lines:
                by_log[str(log_path)] = lines
                validation_lines.extend(lines)
        summary["validation_clean"] = all(
            r["returncode"] == 0 and not r["validation_lines"]
            for r in validation_runs.values()) and not validation_lines
        summary["validation_by_log"] = by_log
        if validation_runs["tile_local"]["returncode"] != 0:
            raise RuntimeError(
                f"validation tile_local failed rc={validation_runs['tile_local']['returncode']}")
        if validation_runs["baseline"]["returncode"] != 0:
            raise RuntimeError(
                f"validation baseline failed rc={validation_runs['baseline']['returncode']}")
        if not validation_runs["tile_local"]["tile_local_active"]:
            raise RuntimeError("validation tile_local did not activate")
        if not summary["validation_clean"]:
            raise RuntimeError(f"validation diagnostics found: {by_log}")
        summary["status"] = "complete"
        summary_path.write_text(json.dumps(summary, indent=2) + "\n",
                                encoding="utf-8")
        print(f"M7 GPU experiment complete: {out}")
        print(f"  counters_equal={summary['counters_equal']} "
              f"traversal_normalized_equal="
              f"{summary['traversal_counters_exact_equal']} "
              f"traversal_raw_equal="
              f"{summary['traversal_counters_raw_totals_exact_equal']} "
              f"visibility_exact={summary['visibility_counters_exact_equal']}")
        print(f"  validation_clean={summary['validation_clean']}")
        print(f"  parity_within_noise={summary.get('parity', {}).get('within_noise')}")
        print(f"  pixel_diff={summary['diff']['baseline_vs_tile_rep1']['raw']}")
        return 0
    except Exception as exc:  # noqa: BLE001
        summary["status"] = "failed"
        summary["error"] = str(exc)
        summary_path.write_text(json.dumps(summary, indent=2) + "\n",
                                encoding="utf-8")
        print(f"M7 GPU experiment FAILED: {exc}", file=sys.stderr)
        return 1
    finally:
        if xwayland_proc is not None and xwayland_proc.poll() is None:
            xwayland_proc.terminate()
            try:
                xwayland_proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                xwayland_proc.kill()


if __name__ == "__main__":
    sys.exit(main())
