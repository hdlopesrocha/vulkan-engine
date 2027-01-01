#!/usr/bin/env python3
"""Repeatable Clothes Lab runtime validation capture runner.

Launches the real Vulkan engine agent server (bin/server --vulkan) under the
shared build/GPU lock for each scenario in the manifest, waits for /state,
captures genuine 1280x720 PNGs through /render, records provenance/logs/
device/build metadata and scans server logs for validation errors or device
loss. No image is synthesized or post-processed.

Usage:
  DISPLAY=:93 XAUTHORITY=... python3 scripts/capture_clothes_lab_validation.py \
      [--manifest scripts/clothes_lab_validation_manifest.json] \
      [--out logs/clothes-lab-validation/captures] [--only name,prefix] \
      [--port 8199]
"""
from __future__ import annotations

import argparse
import fcntl
import hashlib
import json
import os
import re
import struct
import subprocess
import sys
import time
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LOCK_PATH = "/tmp/opencode/vulkan-build-gpu.lock"
ERROR_PATTERN = re.compile(
    r"Validation Error|VUID-|VK_ERROR_DEVICE_LOST|device lost|"
    r"AddressSanitizer|Segmentation fault", re.IGNORECASE)


def sha256(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as handle:
        for chunk in iter(lambda: handle.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def png_size(path: Path):
    with path.open("rb") as handle:
        head = handle.read(24)
    if head[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError(f"not a PNG: {path}")
    return struct.unpack(">II", head[16:24])


def read_rss_kb(pid: int) -> int:
    try:
        for line in Path(f"/proc/{pid}/status").read_text().splitlines():
            if line.startswith("VmRSS:"):
                return int(line.split()[1])
    except OSError:
        pass
    return 0


def device_summary() -> str:
    try:
        env = dict(os.environ)
        env.pop("DISPLAY", None)
        out = subprocess.run(
            ["vulkaninfo", "--summary"], capture_output=True, text=True,
            timeout=40, env=env)
        return out.stdout + out.stderr
    except Exception as exc:  # pragma: no cover - diagnostic only
        return f"vulkaninfo unavailable: {exc}\n"


def git_head() -> str:
    try:
        return subprocess.run(
            ["git", "-C", str(ROOT), "rev-parse", "HEAD"],
            capture_output=True, text=True, timeout=10).stdout.strip()
    except Exception:
        return ""


def start_server(scene: str, port: int, env_overrides: dict,
                 log_path: Path, direct_app: bool = False):
    env = dict(os.environ)
    env.update(env_overrides)
    if direct_app:
        # Hidden OS window but live ImGui UI for /render?ui=1 captures. Do not
        # set VULKAN_HIDE_UI here: its presence (not its value) disables UI.
        env.pop("VULKAN_HIDE_UI", None)
        env.setdefault("VULKAN_HIDE_WINDOW", "1")
    else:
        env.setdefault("VULKAN_HIDE_UI", "1")
    env["VULKAN_GRAPHICS_QUALITY"] = "maximum"
    env.setdefault("VULKAN_NO_VIDEO", "1")
    # Keep RADV/default device; never force llvmpipe.
    env.pop("VK_ICD_FILENAMES", None)
    env.pop("VK_DRIVER_FILES", None)
    log = log_path.open("w")
    if direct_app:
        cmd = [str(ROOT / "bin" / "app"), f"--serve={port}", "--local",
               "--scene", scene]
    else:
        cmd = [str(ROOT / "bin" / "server"), "--vulkan", "--port", str(port),
               "--scene", scene]
    proc = subprocess.Popen(cmd, cwd=str(ROOT / "bin"), env=env,
                            stdout=log, stderr=subprocess.STDOUT)
    return proc, log


def wait_ready(port: int, proc, timeout: float = 300.0):
    deadline = time.time() + timeout
    last_error = ""
    state = None
    while time.time() < deadline:
        if proc.poll() is not None:
            raise RuntimeError(
                f"server exited early with code {proc.returncode}")
        try:
            with urllib.request.urlopen(
                    f"http://127.0.0.1:{port}/state", timeout=3) as resp:
                state = json.loads(resp.read().decode())
                return state
        except Exception as exc:
            last_error = str(exc)
        time.sleep(1.0)
    raise RuntimeError(f"server not ready within {timeout}s: {last_error}")


def capture_shot(port: int, shot: dict, out_path: Path):
    query = [f"format={shot.get('format', 'png')}"]
    for key in ("pos", "target", "fov", "quat", "up"):
        if key in shot and shot[key] is not None:
            query.append(f"{key}={shot[key]}")
    query.append("ui=1" if shot.get("ui") else "ui=0")
    url = f"http://127.0.0.1:{port}/render?" + "&".join(query)
    t0 = time.time()
    with urllib.request.urlopen(url, timeout=240) as resp:
        data = resp.read()
        width = resp.headers.get("X-Render-Width")
        height = resp.headers.get("X-Render-Height")
    elapsed = time.time() - t0
    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_bytes(data)
    actual = png_size(out_path)
    if actual != (1280, 720):
        raise RuntimeError(f"{out_path.name}: unexpected size {actual}")
    return {
        "file": str(out_path.relative_to(ROOT)),
        "sha256": sha256(out_path),
        "bytes": len(data),
        "width": actual[0],
        "height": actual[1],
        "headerWidth": width,
        "headerHeight": height,
        "elapsedSeconds": round(elapsed, 3),
        "query": "&".join(query),
    }


def stop_server(proc, log):
    if proc.poll() is None:
        proc.terminate()
        try:
            proc.wait(timeout=15)
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.wait(timeout=10)
    log.close()


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument(
        "--manifest",
        default=str(ROOT / "scripts" / "clothes_lab_validation_manifest.json"))
    parser.add_argument(
        "--out", default=str(ROOT / "logs" / "clothes-lab-validation" /
                             "captures"))
    parser.add_argument("--only", default="",
                        help="comma-separated scenario names/prefixes")
    parser.add_argument("--port", type=int, default=8199)
    args = parser.parse_args()

    manifest = json.loads(Path(args.manifest).read_text())
    scenarios = manifest["scenarios"]
    manifest_path = Path(args.manifest).resolve()
    if args.only:
        filters = [f for f in args.only.split(",") if f]
        scenarios = [s for s in scenarios
                     if any(s["name"] == f or s["name"].startswith(f)
                            for f in filters)]
    if not scenarios:
        print("no scenarios matched", file=sys.stderr)
        return 2

    out_dir = Path(args.out).resolve()
    out_dir.mkdir(parents=True, exist_ok=True)
    lock_file = open(LOCK_PATH, "w")
    print(f"waiting for shared lock {LOCK_PATH}", flush=True)
    fcntl.flock(lock_file, fcntl.LOCK_EX)
    print("lock acquired", flush=True)

    summary = {
        "format": "clothes-lab-validation-captures-v1",
        "baselineHead": git_head(),
        "manifest": str(manifest_path.relative_to(ROOT))
        if manifest_path.is_relative_to(ROOT) else str(manifest_path),
        "graphicsQuality": "maximum",
        "device": device_summary(),
        "app": {
            "path": "bin/app",
            "sha256": sha256(ROOT / "bin" / "app")
            if (ROOT / "bin" / "app").exists() else "",
            "mtime": int((ROOT / "bin" / "app").stat().st_mtime)
            if (ROOT / "bin" / "app").exists() else 0,
        },
        "scenarios": [],
        "validationErrors": [],
        "exitCode": 0,
    }

    for scenario in scenarios:
        name = scenario["name"]
        sdir = out_dir / name
        sdir.mkdir(parents=True, exist_ok=True)
        log_path = sdir / "server.log"
        env_overrides = {str(k): str(v)
                         for k, v in scenario.get("env", {}).items()}
        scene = scenario.get(
            "scene", "../assets/scenes/clothes-lab.vkscene")
        entry = {
            "name": name,
            "description": scenario.get("description", ""),
            "category": scenario.get("category", ""),
            "scene": scene,
            "env": env_overrides,
            "shots": [],
            "serverExitCode": None,
            "maxRssKB": 0,
            "validationError": False,
            "validationLines": [],
        }
        print(f"=== {name}: {scene} env={env_overrides}", flush=True)
        proc = None
        log = None
        try:
            proc, log = start_server(scene, args.port, env_overrides,
                                     log_path,
                                     bool(scenario.get("directApp")))
            state = wait_ready(args.port, proc)
            (sdir / "state.json").write_text(
                json.dumps(state, indent=2, sort_keys=True))
            entry["maxRssKB"] = max(entry["maxRssKB"], read_rss_kb(proc.pid))
            for shot in scenario["shots"]:
                ext = "jpg" if shot.get("format") in ("jpg", "jpeg") else "png"
                dest = sdir / f"{shot['name']}.{ext}"
                result = capture_shot(args.port, shot, dest)
                result["name"] = shot["name"]
                result["shot"] = shot
                entry["shots"].append(result)
                entry["maxRssKB"] = max(
                    entry["maxRssKB"], read_rss_kb(proc.pid))
                print(f"  {shot['name']}: {result['width']}x{result['height']}"
                      f" {result['elapsedSeconds']:.2f}s "
                      f"sha={result['sha256'][:12]}", flush=True)
        except Exception as exc:
            entry["error"] = str(exc)
            summary["exitCode"] = 1
            print(f"  ERROR: {exc}", flush=True)
        finally:
            if proc is not None:
                stop_server(proc, log)
                entry["serverExitCode"] = proc.returncode
            text = log_path.read_text(errors="replace") \
                if log_path.exists() else ""
            lines = [ln for ln in text.splitlines()
                     if ERROR_PATTERN.search(ln)]
            if lines:
                entry["validationError"] = True
                entry["validationLines"] = lines[:40]
                summary["validationErrors"].append(
                    {"scenario": name, "lines": lines[:40]})
                summary["exitCode"] = 1
            # Record the ClothesLab configuration line for provenance.
            cfg = [ln for ln in text.splitlines()
                   if "[ClothesLab]" in ln][:10]
            entry["clothesLabLog"] = cfg
        summary["scenarios"].append(entry)
        (out_dir / "summary.json").write_text(
            json.dumps(summary, indent=2, sort_keys=True))

    (out_dir / "summary.json").write_text(
        json.dumps(summary, indent=2, sort_keys=True))
    print(f"wrote {out_dir / 'summary.json'}; "
          f"validationErrors={len(summary['validationErrors'])}", flush=True)
    return summary["exitCode"]


if __name__ == "__main__":
    raise SystemExit(main())
