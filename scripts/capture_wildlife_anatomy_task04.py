#!/usr/bin/env python3
"""Genuine Maximum-quality Vulkan Engine capture of Task 04 wildlife
articulation, species gait and ground-contact diagnostics.

Uses the unchanged frozen diagnostic scene
`assets/scenes/wildlife-anatomy-baseline.vkscene`, the production
WildlifeRenderer (Task 04 pose layer + builder), the diagnostic-only
`/render?wbehavior=..&wphase=..&wspeed=..&waltitude=..` pose override query
and the Task 04 animation camera manifest. One process per species captures all
its deterministic stills and temporal phase sequences (same scene/lighting/
origin/heading/scale/quality). Frozen Task 01/03 evidence is never modified.
Run from the repository root under the shared GPU lock:
  flock -w 7200 /tmp/opencode/vulkan-build-gpu.lock \
      python3 scripts/capture_wildlife_anatomy_task04.py
"""
from __future__ import annotations

import argparse
import hashlib
import json
import math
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

from PIL import Image

SPECIES = [
    "red_deer", "roe_deer", "wild_boar", "european_hare", "gray_wolf",
    "red_fox", "pheasant", "mallard_duck", "common_hawk", "hedgehog",
    "common_lizard", "common_frog", "bumblebee",
]

# Catalogue locomotion speeds (m/s) matching WildlifeSpeciesCatalog.cpp.
WALK_SPEED = {
    "red_deer": 1.4, "roe_deer": 1.1, "wild_boar": 1.0, "european_hare": 1.2,
    "gray_wolf": 1.6, "red_fox": 1.1, "pheasant": 0.9, "mallard_duck": 0.7,
    "common_hawk": 0.4, "hedgehog": 0.35, "common_lizard": 0.45,
    "common_frog": 0.18, "bumblebee": 0.12,
}
RUN_SPEED = {
    "red_deer": 5.5, "roe_deer": 6.8, "wild_boar": 4.2, "european_hare": 12.0,
    "gray_wolf": 7.5, "red_fox": 8.0, "pheasant": 4.2, "mallard_duck": 2.0,
    "common_hawk": 1.0, "hedgehog": 1.6, "common_lizard": 2.4,
    "common_frog": 0.8, "bumblebee": 0.25,
}
FLYERS = {"pheasant", "mallard_duck", "common_hawk", "bumblebee"}

# Temporal sequences: >=8 evenly spaced deterministic phases per representative
# gait/wing family (full cycle for walking/bounding/hopping/undulation; full
# wingbeat cycle for bird/bee flight using their explicit wing frequency scale).
TEMPORAL_SEQUENCES = [
    {"id": "red_deer_walk", "species": "red_deer", "gait": "quadruped_walk",
     "behavior": "walking", "speed": "walk", "altitude": 0.0,
     "view": "diag_side", "phaseRange": 2.0 * math.pi, "wingFreq": 1.0},
    {"id": "red_deer_trot", "species": "red_deer", "gait": "quadruped_trot",
     "behavior": "running", "speed": 0.65, "altitude": 0.0,
     "view": "diag_side", "phaseRange": 2.0 * math.pi, "wingFreq": 1.0},
    {"id": "gray_wolf_gallop", "species": "gray_wolf", "gait": "quadruped_gallop",
     "behavior": "running", "speed": 0.85, "altitude": 0.0,
     "view": "diag_side", "phaseRange": 2.0 * math.pi, "wingFreq": 1.0},
    {"id": "european_hare_bound", "species": "european_hare", "gait": "hare_bound",
     "behavior": "running", "speed": 0.85, "altitude": 0.0,
     "view": "diag_side", "phaseRange": 2.0 * math.pi, "wingFreq": 1.0},
    {"id": "common_frog_hop", "species": "common_frog", "gait": "frog_hop",
     "behavior": "running", "speed": 0.85, "altitude": 0.0,
     "view": "diag_side", "phaseRange": 2.0 * math.pi, "wingFreq": 1.0},
    {"id": "pheasant_walk", "species": "pheasant", "gait": "bird_walk",
     "behavior": "walking", "speed": "walk", "altitude": 0.0,
     "view": "diag_side", "phaseRange": 2.0 * math.pi, "wingFreq": 1.0},
    {"id": "mallard_duck_waddle", "species": "mallard_duck", "gait": "duck_waddle",
     "behavior": "walking", "speed": "walk", "altitude": 0.0,
     "view": "diag_front", "phaseRange": 2.0 * math.pi, "wingFreq": 1.0},
    {"id": "common_hawk_walk", "species": "common_hawk", "gait": "raptor_walk",
     "behavior": "walking", "speed": "walk", "altitude": 0.0,
     "view": "diag_side", "phaseRange": 2.0 * math.pi, "wingFreq": 1.0},
    {"id": "common_hawk_wingbeat", "species": "common_hawk", "gait": "flight",
     "behavior": "running", "speed": 0.85, "altitude": 0.45,
     "view": "diag_three_quarter", "phaseRange": 2.0 * math.pi / 1.8,
     "wingFreq": 1.8},
    {"id": "bumblebee_tripod", "species": "bumblebee", "gait": "insect_tripod",
     "behavior": "walking", "speed": "walk", "altitude": 0.0,
     "view": "diag_dorsal", "phaseRange": 2.0 * math.pi, "wingFreq": 1.0},
    {"id": "bumblebee_wingbeat", "species": "bumblebee", "gait": "flight",
     "behavior": "running", "speed": 0.85, "altitude": 0.45,
     "view": "diag_dorsal", "phaseRange": 2.0 * math.pi / 4.0, "wingFreq": 4.0},
    {"id": "common_lizard_undulation", "species": "common_lizard",
     "gait": "reptile_undulation", "behavior": "walking", "speed": "walk",
     "altitude": 0.0, "view": "diag_dorsal", "phaseRange": 2.0 * math.pi,
     "wingFreq": 1.0},
    {"id": "hedgehog_walk", "species": "hedgehog", "gait": "quadruped_walk",
     "behavior": "walking", "speed": "walk", "altitude": 0.0,
     "view": "diag_side", "phaseRange": 2.0 * math.pi, "wingFreq": 1.0},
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


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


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


def speed_for(species: str, spec: str) -> float:
    if spec == "walk":
        return WALK_SPEED[species]
    return float(spec) * RUN_SPEED[species]


def start_session(root: Path, logs_dir: Path, species: str, run_id: str,
                  timeout: float = 240.0):
    run_dir = logs_dir / "runs" / run_id
    run_dir.mkdir(parents=True, exist_ok=True)
    log_path = run_dir / "server.log"
    port = free_port(8350 + (SPECIES.index(species) * 7) % 90)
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
        "VULKAN_WILDLIFE_BASELINE_LAYOUT": "single",
        "VULKAN_WILDLIFE_BASELINE_SPECIES": species,
        "VULKAN_WILDLIFE_BASELINE_BEHAVIOR": "idle",
        "VULKAN_WILDLIFE_BASELINE_RENDER_QUALITY": "2",
        "VULKAN_WILDLIFE_BASELINE_NEAR_LOD": "1000",
        "VULKAN_WILDLIFE_BASELINE_FAR_LOD": "4000",
        "VULKAN_WILDLIFE_BASELINE_MAX_BODIES": "2048",
    })
    cmd = [
        "./app", f"--serve={port}", "--local", "--scene",
        "assets/scenes/wildlife-anatomy-baseline.vkscene",
    ]
    log_file = open(log_path, "wb")
    proc = subprocess.Popen(cmd, cwd=root / "bin", env=env,
                            stdout=log_file, stderr=subprocess.STDOUT,
                            start_new_session=True)
    ready = wait_for(
        log_path,
        ["[WildlifeBaseline] build", "[raymarch] published revision"],
        proc, timeout=timeout)
    if not ready:
        try:
            if proc.poll() is None:
                os.killpg(proc.pid, signal.SIGTERM)
        except Exception:
            pass
        log_file.close()
        raise RuntimeError(f"session {run_id} failed to become ready; see {log_path}")
    url_base = f"http://127.0.0.1:{port}"
    deadline = time.time() + 90
    state = None
    while time.time() < deadline:
        try:
            state = http_get(url_base + "/state", timeout=5.0)
            break
        except Exception:
            if proc.poll() is not None:
                raise RuntimeError(f"app exited before HTTP ready (rc={proc.returncode})")
            time.sleep(1.0)
    if state is None:
        raise RuntimeError("HTTP /state did not become ready")
    (run_dir / "state.json").write_bytes(state)
    time.sleep(1.5)
    return {
        "proc": proc, "log_file": log_file, "log_path": log_path,
        "url_base": url_base, "run_dir": run_dir, "port": port,
        "command": cmd, "env": {k: env[k] for k in sorted(env)
                                if k.startswith("VULKAN_")},
    }


def stop_session(session):
    proc = session["proc"]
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
    session["log_file"].close()


def capture_render(session, camera, pose, png_path: Path, jpg_path: Path,
                   jpeg_quality: int = 92):
    pos = ",".join(str(float(v)) for v in camera["position"])
    target = ",".join(str(float(v)) for v in camera["target"])
    query = urllib.parse.urlencode({
        "format": "png", "width": "1280", "height": "720", "ui": "0",
        "pos": pos, "target": target, "fov": str(float(camera["fovDeg"])),
        "wbehavior": pose["behavior"],
        "wphase": str(float(pose["phaseRad"])),
        "wspeed": str(float(pose["speedMps"])),
        "waltitude": str(float(pose["altitudeMeters"])),
    })
    png = http_get(f"{session['url_base']}/render?{query}", timeout=420.0)
    w, h = png_info(png)
    png_path.parent.mkdir(parents=True, exist_ok=True)
    png_path.write_bytes(png)
    jpg_path.parent.mkdir(parents=True, exist_ok=True)
    with Image.open(png_path) as img:
        rgb = img.convert("RGB")
        rgb.save(jpg_path, format="JPEG", quality=jpeg_quality, optimize=True)
    return {
        "width": w, "height": h, "pngBytes": len(png),
        "pngSha256": sha256_bytes(png),
        "jpgBytes": jpg_path.stat().st_size,
        "jpgSha256": sha256_bytes(jpg_path.read_bytes()),
        "capturedUtc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
    }


def build_shots(species: str):
    stills = []
    def add_still(name, behavior, speed_spec, phase, alt, gait, view, note):
        stills.append({
            "id": f"{species}__{name}", "kind": "still", "name": name,
            "species": species, "behavior": behavior,
            "speedMps": speed_for(species, "walk") if speed_spec == "walk" else (
                0.0 if speed_spec == 0 else float(speed_spec) * RUN_SPEED[species]),
            "phaseRad": phase, "altitudeMeters": alt, "gait": gait,
            "view": view, "note": note,
        })
    add_still("idle", "idle", 0, 0.0, 0.0, "idle", "diag_three_quarter",
              "zero-speed Task 03 rest fallback")
    add_still("walk", "walking", "walk", 0.65, 0.0, "walk_profile",
              "diag_three_quarter", "species walking profile")
    add_still("fast", "running", 0.85, 0.72, 0.0,
              "hare_bound" if species == "european_hare" else
              ("frog_hop" if species == "common_frog" else
               ("insect_tripod_fast" if species == "bumblebee" else
                ("flight_ground" if species in FLYERS else "fast_profile"))),
              "diag_three_quarter", "species fast gait appropriate")
    add_still("resting", "resting", 0, 0.0, 0.0, "rest", "diag_three_quarter",
              "Task 03 resting rest fallback")
    add_still("grazing", "grazing", 0, 0.0, 0.0, "grazing_posture",
              "diag_side", "articulated neck/head grazing posture")
    add_still("alert", "stalking", 0, 0.0, 0.0, "alert_posture",
              "diag_three_quarter", "articulated alert/escaping posture (non-flying)")
    if species in FLYERS:
        view = "diag_dorsal" if species == "bumblebee" else "diag_three_quarter"
        add_still("flight", "running", 0.70, 1.10, 0.45, "flight", view,
                  "extended articulated wings / wingbeat phase")
        add_still("landing_recovery", "walking", "walk", 0.80, 0.15,
                  "flight_landing_transition", "diag_three_quarter",
                  "partial wing fold/tuck landing transition (deterministic)")
    temporal = []
    for seq in TEMPORAL_SEQUENCES:
        if seq["species"] != species:
            continue
        frames = []
        count = 8
        for k in range(count):
            phase = seq["phaseRange"] * k / count
            frames.append({
                "id": f"{seq['id']}__phase{k:02d}",
                "kind": "temporal", "sequence": seq["id"], "frameIndex": k,
                "frameCount": count, "species": species,
                "behavior": seq["behavior"],
                "speedMps": speed_for(species, seq["speed"]),
                "phaseRad": phase,
                "cycleFraction": (k / count),
                "wingPhaseRad": phase * seq["wingFreq"],
                "altitudeMeters": seq["altitude"],
                "gait": seq["gait"], "view": seq["view"],
                "note": f"{seq['gait']} full-cycle phase {k}/{count}",
            })
        temporal.append({"sequence": seq, "frames": frames})
    return stills, temporal


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--app", default="bin/app")
    parser.add_argument(
        "--camera-config",
        default="docs/reports/wildlife_anatomy_biomechanics_task04_assets/animation_camera_config.json")
    parser.add_argument(
        "--out-dir",
        default="logs/wildlife-anatomy-biomechanics-task04/animation_captures")
    parser.add_argument(
        "--committed-dir",
        default="docs/reports/wildlife_anatomy_biomechanics_task04_assets")
    parser.add_argument("--only", default="", help="comma-separated species ids")
    parser.add_argument("--kind", default="all", choices=["all", "stills", "temporal"])
    parser.add_argument("--skip-existing", action="store_true")
    args = parser.parse_args()
    root = Path(__file__).resolve().parent.parent
    os.chdir(root)
    out_dir = Path(args.out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)
    committed_dir = Path(args.committed_dir)
    committed_dir.mkdir(parents=True, exist_ok=True)
    cfg_path = Path(args.camera_config)
    cfg_bytes = cfg_path.read_bytes()
    cfg = json.loads(cfg_bytes)
    only = {s for s in args.only.split(",") if s}
    manifest_path = committed_dir / "metadata" / "animation_metadata.json"
    manifest = {
        "schema": "wildlife-anatomy-biomechanics-task04-animation-capture-v1",
        "createdUtc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        "gitHead": git_head(root),
        "app": str(args.app),
        "scene": "assets/scenes/wildlife-anatomy-baseline.vkscene",
        "renderer": ("production WildlifeRenderer -> WildlifePoseInput -> "
                     "WildlifeGaitController -> WildlifePoseSolver -> "
                     "WildlifeAnatomyBuilder; diagnostic-only /render "
                     "wbehavior/wphase/wspeed/waltitude override"),
        "qualityPreset": "maximum",
        "resolution": [1280, 720],
        "cameraConfig": str(cfg_path),
        "cameraConfigSha256": sha256_bytes(cfg_bytes),
        "frozenReference": "docs/reports/wildlife_anatomy_biomechanics_baseline_assets/camera_config.json",
        "task03Reference": "docs/reports/wildlife_anatomy_biomechanics_task03_assets/",
        "workingTreeNote": ("Captured from the Task 04 isolated worktree with the "
                            "task implementation applied (uncommitted at capture "
                            "time); frozen Task 01/03 assets untouched."),
        "groundNormal": [0.0, 1.0, 0.0],
        "heading": [1.0, 0.0],
        "lod": "near",
        "runs": [],
        "stills": [],
        "temporalSequences": [],
    }
    if manifest_path.exists() and args.skip_existing:
        try:
            old = json.loads(manifest_path.read_text())
            if args.only or args.kind != "all":
                manifest = old
        except Exception:
            pass

    for species in SPECIES:
        if only and species not in only:
            continue
        stills, temporal_groups = build_shots(species)
        all_frames = list(stills)
        for grp in temporal_groups:
            all_frames.extend(grp["frames"])
        run_frames = []
        for shot in all_frames:
            if args.kind == "stills" and shot["kind"] != "still":
                continue
            if args.kind == "temporal" and shot["kind"] != "temporal":
                continue
            still_rel = Path("animation") / f"{shot['id']}.jpg"
            temporal_rel = Path("temporal") / f"{shot['id']}.jpg"
            rel = still_rel if shot["kind"] == "still" else temporal_rel
            png_path = out_dir / f"{shot['id']}.png"
            jpg_path = committed_dir / rel
            if not (args.skip_existing and jpg_path.exists()):
                run_frames.append((shot, png_path, jpg_path, rel))
        if not run_frames:
            continue
        run_id = species
        print(f"session {species}: {len(run_frames)} frames", flush=True)
        session = None
        try:
            session = start_session(root, out_dir, species, run_id)
            entry = {
                "runId": run_id, "speciesId": species, "port": session["port"],
                "command": session["command"], "env": session["env"],
                "serverLog": str(session["log_path"]),
                "status": "captured", "frames": [],
            }
            for shot, png_path, jpg_path, rel in run_frames:
                camera = cfg["species"][species]["views"][shot["view"]]
                pose = {
                    "behavior": shot["behavior"],
                    "phaseRad": shot["phaseRad"],
                    "speedMps": shot["speedMps"],
                    "altitudeMeters": shot["altitudeMeters"],
                }
                info = capture_render(session, camera, pose, png_path, jpg_path)
                record = dict(shot)
                record.update({
                    "file": str(png_path),
                    "committedFile": str(jpg_path),
                    "camera": {
                        "view": shot["view"],
                        "position": camera["position"],
                        "target": camera["target"],
                        "fovDeg": camera["fovDeg"],
                    },
                    "groundNormal": [0.0, 1.0, 0.0],
                    "heading": [1.0, 0.0],
                    "lod": "near",
                    "renderQuality": 2,
                    "sourcePngFile": str(png_path),
                    **info,
                })
                entry["frames"].append(record)
                print(f"  {shot['id']} {info['width']}x{info['height']} "
                      f"{info['jpgBytes']}B rgb_jpg", flush=True)
            text = session["log_path"].read_text(encoding="utf-8", errors="replace")
            entry["diagnosticLines"] = [
                ln for ln in text.splitlines()
                if "[WildlifeBaseline]" in ln or "[raymarch] published revision" in ln
            ][:48]
            manifest["runs"] = [r for r in manifest["runs"] if r.get("runId") != run_id]
            manifest["runs"].append(entry)
            # Update flat stills/temporal frame records.
            for rec in entry["frames"]:
                if rec["kind"] == "still":
                    manifest["stills"] = [
                        s for s in manifest["stills"]
                        if s.get("id") != rec["id"]
                    ] + [rec]
                else:
                    # Replace matching temporal frame in existing group/list.
                    pass
            for seq in temporal_groups:
                sid = seq["sequence"]["id"]
                existing = None
                for grp in manifest["temporalSequences"]:
                    if grp.get("sequenceId") == sid:
                        existing = grp
                        break
                if existing is None:
                    existing = {
                        "sequenceId": sid,
                        "sequence": seq["sequence"],
                        "speedMps": speed_for(species, seq["sequence"]["speed"]),
                        "frames": [],
                    }
                    manifest["temporalSequences"].append(existing)
                for rec in entry["frames"]:
                    if rec.get("sequence") == sid:
                        existing["frames"] = [
                            f for f in existing["frames"]
                            if f.get("frameIndex") != rec["frameIndex"]
                        ] + [rec]
                existing["frames"].sort(key=lambda f: f["frameIndex"])
            manifest["temporalSequences"].sort(key=lambda g: g["sequenceId"])
            manifest_path.parent.mkdir(parents=True, exist_ok=True)
            manifest_path.write_text(json.dumps(manifest, indent=2) + "\n")
        except Exception as exc:  # noqa: BLE001
            print(f"FAILED {species}: {exc}", file=sys.stderr, flush=True)
            return 1
        finally:
            if session is not None:
                stop_session(session)

    still_count = len(manifest["stills"])
    temporal_frames = sum(len(g["frames"]) for g in manifest["temporalSequences"])
    manifest["stillCount"] = still_count
    manifest["temporalSequenceCount"] = len(manifest["temporalSequences"])
    manifest["temporalFrameCount"] = temporal_frames
    manifest_path.parent.mkdir(parents=True, exist_ok=True)
    manifest_path.write_text(json.dumps(manifest, indent=2) + "\n")
    # Separate temporal animation manifest (supplementary).
    temporal_manifest = {
        "schema": "wildlife-anatomy-biomechanics-task04-temporal-animation-manifest-v1",
        "createdUtc": manifest["createdUtc"],
        "gitHead": manifest["gitHead"],
        "renderer": manifest["renderer"],
        "scene": manifest["scene"],
        "qualityPreset": "maximum",
        "resolution": manifest["resolution"],
        "phasePolicy": ("Deterministic evenly spaced phases 0..full cycle "
                        "(2*pi for gait cycles; 2*pi/wingFreq for wingbeats)."),
        "sequenceCount": len(manifest["temporalSequences"]),
        "frameCount": temporal_frames,
        "sequences": manifest["temporalSequences"],
    }
    (committed_dir / "metadata" / "temporal_animation_manifest.json").write_text(
        json.dumps(temporal_manifest, indent=2) + "\n")
    print(f"done: stills={still_count} temporalSequences={len(manifest['temporalSequences'])} "
          f"temporalFrames={temporal_frames}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
