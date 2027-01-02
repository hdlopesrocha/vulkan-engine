#!/usr/bin/env python3
"""Genuine Maximum-quality Vulkan Engine capture of the Task 03 supplementary
anatomical inspection views (front/rear/dorsal/low-side per species).

Uses the unchanged frozen diagnostic scene
`assets/scenes/wildlife-anatomy-baseline.vkscene`, the production
WildlifeRenderer and the dedicated Task 03 supplementary camera manifest.
Frozen Task 01/02 cameras, scene and evidence are never modified. Run under
the shared GPU lock from the repository root:
  flock -w 7200 /tmp/opencode/vulkan-build-gpu.lock \
      python3 scripts/capture_wildlife_anatomy_task03_supplementary.py
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import signal
import socket
import struct
import subprocess
import sys
import time
import urllib.parse
import urllib.request
from pathlib import Path

SPECIES = [
    "red_deer", "roe_deer", "wild_boar", "european_hare", "gray_wolf",
    "red_fox", "pheasant", "mallard_duck", "common_hawk", "hedgehog",
    "common_lizard", "common_frog", "bumblebee",
]


def free_port(preferred: int) -> int:
    for port in [preferred, preferred + 1, preferred + 2, preferred + 3, 0]:
        if port == 0:
            with socket.socket() as s:
                s.bind(("127.0.0.1", 0))
                return s.getsockname()[1]
        with socket.socket() as s:
            try:
                s.bind(("127.0.0.1", port))
                return port
            except OSError:
                continue
    raise RuntimeError("no free port")


def http_get(url: str, timeout: float = 30.0) -> bytes:
    with urllib.request.urlopen(url, timeout=timeout) as resp:
        return resp.read()


def png_info(data: bytes):
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("not a PNG")
    w, h = struct.unpack(">II", data[16:24])
    return w, h


def git_head(root: Path) -> str:
    try:
        return subprocess.check_output(
            ["git", "rev-parse", "HEAD"], cwd=root, text=True).strip()
    except Exception:
        return "unknown"


def wait_for(path: Path, needles, proc, timeout=240.0):
    deadline = time.time() + timeout
    while time.time() < deadline:
        text = path.read_text(encoding="utf-8", errors="replace") if path.exists() else ""
        if all(n in text for n in needles):
            return True
        if proc.poll() is not None:
            return False
        time.sleep(1.0)
    return False


def run_session(root: Path, out_dir: Path, run_id: str, env_extra: dict,
                views: dict, manifest_entry: dict, timeout: float = 240.0) -> dict:
    run_dir = out_dir / "runs" / run_id
    run_dir.mkdir(parents=True, exist_ok=True)
    log_path = run_dir / "server.log"
    port = free_port(8270 + (abs(hash(run_id)) % 80))
    env = os.environ.copy()
    if Path("/tmp/.X11-unix/X93").exists() and Path("/tmp/opencode/t02-xauth").exists():
        env["DISPLAY"] = ":93"
        env["XAUTHORITY"] = "/tmp/opencode/t02-xauth"
        env.pop("WAYLAND_DISPLAY", None)
    env.update({
        "VULKAN_GRAPHICS_QUALITY": "maximum",
        "VULKAN_NO_AUDIO": "1",
        "VULKAN_SIM_PAUSED": "1",
        "VULKAN_TIME": "Noon",
        "VULKAN_HIDE_WINDOW": "1",
        "VULKAN_HIDE_UI": "1",
        "VULKAN_WINDOW_WIDTH": "1280",
        "VULKAN_WINDOW_HEIGHT": "720",
        "VULKAN_SERVE_PORT": str(port),
    })
    env.update(env_extra)
    cmd = [
        "./app", f"--serve={port}", "--local", "--scene",
        "assets/scenes/wildlife-anatomy-baseline.vkscene",
    ]
    result = dict(manifest_entry)
    result.update({
        "runId": run_id, "port": port, "command": cmd,
        "env": {k: env[k] for k in sorted(env) if k.startswith("VULKAN_")},
        "views": [], "status": "started",
    })
    log_file = open(log_path, "wb")
    proc = subprocess.Popen(cmd, cwd=root / "bin", env=env,
                            stdout=log_file, stderr=subprocess.STDOUT,
                            start_new_session=True)
    try:
        ready_log = wait_for(
            log_path,
            ["[WildlifeBaseline] build", "[raymarch] published revision"],
            proc, timeout=timeout)
        if not ready_log:
            if proc.poll() is not None:
                raise RuntimeError(
                    f"app exited before ready (rc={proc.returncode}); see {log_path}")
            raise RuntimeError(f"timeout waiting for scene/raymarch ready; see {log_path}")
        url_base = f"http://127.0.0.1:{port}"
        deadline = time.time() + 90
        state = None
        while time.time() < deadline:
            try:
                state = http_get(url_base + "/state", timeout=5.0)
                break
            except Exception:
                if proc.poll() is not None:
                    raise RuntimeError(
                        f"app exited before HTTP ready (rc={proc.returncode})")
                time.sleep(1.0)
        if state is None:
            raise RuntimeError("HTTP /state did not become ready")
        (run_dir / "state.json").write_bytes(state)
        time.sleep(2.0)
        for view_name, view in views.items():
            pos = ",".join(str(float(v)) for v in view["position"])
            target = ",".join(str(float(v)) for v in view["target"])
            fov = str(float(view["fovDeg"]))
            query = urllib.parse.urlencode({
                "format": "png", "width": "1280", "height": "720",
                "ui": "0", "pos": pos, "target": target, "fov": fov,
            })
            png = http_get(f"{url_base}/render?{query}", timeout=420.0)
            w, h = png_info(png)
            fname = f"{run_id}__{view_name}.png"
            fpath = out_dir / fname
            fpath.write_bytes(png)
            sha = hashlib.sha256(png).hexdigest()
            result["views"].append({
                "view": view_name, "file": fname,
                "camera": {"position": view["position"],
                           "target": view["target"], "fovDeg": view["fovDeg"]},
                "width": w, "height": h, "bytes": len(png),
                "sha256": sha,
                "capturedUtc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
            })
            print(f"captured {fname} {w}x{h} {len(png)} B sha256={sha[:16]}...", flush=True)
        text = log_path.read_text(encoding="utf-8", errors="replace")
        result["diagnosticLines"] = [
            line for line in text.splitlines()
            if "[WildlifeBaseline]" in line or "[raymarch] published revision" in line
        ][:24]
        result["serverLog"] = str(log_path)
        result["status"] = "captured"
        return result
    except Exception as exc:  # noqa: BLE001
        result["status"] = "failed"
        result["error"] = str(exc)
        text = log_path.read_text(encoding="utf-8", errors="replace") if log_path.exists() else ""
        result["diagnosticLines"] = [
            line for line in text.splitlines()
            if "[WildlifeBaseline]" in line or "error" in line.lower() or
               "validation" in line.lower() or "device lost" in line.lower()
        ][:80]
        print(f"FAILED {run_id}: {exc}", file=sys.stderr, flush=True)
        return result
    finally:
        try:
            if proc.poll() is None:
                os.killpg(proc.pid, signal.SIGTERM)
                try:
                    proc.wait(timeout=15)
                except subprocess.TimeoutExpired:
                    os.killpg(proc.pid, signal.SIGKILL)
                    proc.wait(timeout=10)
        except Exception:
            pass
        log_file.close()


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--app", default="bin/app")
    parser.add_argument(
        "--camera-config",
        default="docs/reports/wildlife_anatomy_biomechanics_task03_assets/supplementary_camera_config.json")
    parser.add_argument(
        "--out-dir",
        default="logs/wildlife-anatomy-biomechanics-task03/supplementary_captures")
    parser.add_argument("--only", default="")
    args = parser.parse_args()
    root = Path(__file__).resolve().parent.parent
    os.chdir(root)
    out_dir = Path(args.out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)
    cfg_path = Path(args.camera_config)
    cfg_bytes = cfg_path.read_bytes()
    cfg = json.loads(cfg_bytes)
    only = {s for s in args.only.split(",") if s}
    manifest_path = out_dir / "supplementary_metadata.json"
    manifest = {
        "schema": "wildlife-anatomy-biomechanics-task03-supplementary-capture-v1",
        "createdUtc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        "gitHead": git_head(root),
        "app": str(args.app),
        "scene": "assets/scenes/wildlife-anatomy-baseline.vkscene",
        "renderer": "production WildlifeRenderer Task 03 species-specific anatomy into shared DynamicSdfBodyGpu override via WildlifeBaselineRuntime diagnostic snapshot",
        "qualityPreset": "maximum",
        "resolution": [1280, 720],
        "cameraConfig": str(cfg_path),
        "cameraConfigSha256": hashlib.sha256(cfg_bytes).hexdigest(),
        "frozenReference": cfg.get("frozenReference"),
        "kind": "supplementary_anatomical_inspection",
        "runs": [],
    }
    for sid in cfg["speciesOrder"]:
        if only and sid not in only:
            continue
        views = cfg["species"][sid]["views"]
        env_extra = {
            "VULKAN_WILDLIFE_BASELINE_LAYOUT": "single",
            "VULKAN_WILDLIFE_BASELINE_SPECIES": sid,
            "VULKAN_WILDLIFE_BASELINE_BEHAVIOR": "idle",
            "VULKAN_WILDLIFE_BASELINE_RENDER_QUALITY": "2",
            "VULKAN_WILDLIFE_BASELINE_NEAR_LOD": "1000",
            "VULKAN_WILDLIFE_BASELINE_FAR_LOD": "4000",
            "VULKAN_WILDLIFE_BASELINE_MAX_BODIES": "2048",
        }
        entry = {
            "kind": "supplementary_species_views", "speciesId": sid,
            "behavior": "idle", "scale": 1.0, "heading": [1.0, 0.0],
            "positionsNote": "single animal at world origin, elevation 0, groundNormal +Y",
            "renderQuality": 2, "nearLodDistanceMeters": 1000.0,
            "farLodDistanceMeters": 4000.0, "maxRenderBodies": 2048,
        }
        rec = run_session(root, out_dir, sid, env_extra, views, entry)
        manifest["runs"] = [r for r in manifest["runs"] if r.get("runId") != sid]
        manifest["runs"].append(rec)
        manifest_path.write_text(json.dumps(manifest, indent=2) + "\n")
    captured = sum(1 for r in manifest["runs"] if r.get("status") == "captured")
    failed = sum(1 for r in manifest["runs"] if r.get("status") != "captured")
    print(f"done runs: captured={captured} failed={failed}")
    return 0 if failed == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
