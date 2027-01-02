#!/usr/bin/env python3
"""Genuine Maximum-quality Vulkan capture for Task 05 terrain-conforming
wildlife locomotion and full limb-chain contact.

Runs the real engine with the committed diagnostic scene
assets/scenes/wildlife-terrain-validation.vkscene (six analytic heightfield
patches rendered through the existing HeightMapDistanceFunction SDF and sampled
by the read-only WildlifeTerrainPatchProvider). One normalized-display session
per species captures the six terrain contact views plus temporal sequences;
a separate true-scale session per species captures the Task 04 before/after
flat comparison view. Task 01-04 evidence directories are never modified.
Run under the shared GPU lock:
  flock -w 7200 /tmp/opencode/vulkan-build-gpu.lock \
      python3 scripts/capture_wildlife_anatomy_task05.py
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

SPECIES_ORDER = [
    "red_deer", "roe_deer", "wild_boar", "european_hare", "gray_wolf",
    "red_fox", "pheasant", "mallard_duck", "common_hawk", "hedgehog",
    "common_lizard", "common_frog", "bumblebee",
]
DISPLAY_LENGTH = "1.6"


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


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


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


def start_session(root: Path, logs_dir: Path, species: str, session_id: str,
                  normalized: bool, timeout: float = 360.0):
    run_dir = logs_dir / "runs" / session_id
    run_dir.mkdir(parents=True, exist_ok=True)
    log_path = run_dir / "server.log"
    idx = SPECIES_ORDER.index(species)
    port = free_port(8600 + idx * 4 + (0 if normalized else 2))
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
        "VULKAN_WILDLIFE_BASELINE_BEHAVIOR": "walking",
        "VULKAN_WILDLIFE_BASELINE_SCALE": "1.0",
        "VULKAN_WILDLIFE_BASELINE_RENDER_QUALITY": "2",
        "VULKAN_WILDLIFE_BASELINE_NEAR_LOD": "1000",
        "VULKAN_WILDLIFE_BASELINE_FAR_LOD": "4000",
        "VULKAN_WILDLIFE_BASELINE_MAX_BODIES": "2048",
        "VULKAN_WILDLIFE_GROUND_DIAGNOSTICS": "1",
    })
    if normalized:
        env["VULKAN_WILDLIFE_TERRAIN_DISPLAY_LENGTH"] = DISPLAY_LENGTH
    else:
        env.pop("VULKAN_WILDLIFE_TERRAIN_DISPLAY_LENGTH", None)
    cmd = [
        "./app", f"--serve={port}", "--local", "--scene",
        "assets/scenes/wildlife-terrain-validation.vkscene",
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
        raise RuntimeError(f"session {session_id} not ready; see {log_path}")
    url_base = f"http://127.0.0.1:{port}"
    deadline = time.time() + 120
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
    time.sleep(1.0)
    return {
        "proc": proc, "log_file": log_file, "log_path": log_path,
        "url_base": url_base, "run_dir": run_dir, "port": port,
        "command": cmd,
        "env": {k: env[k] for k in sorted(env) if k.startswith("VULKAN_")},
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


def capture_shot(session, shot_id: str, camera: dict, pose: dict,
                 terrain: str, pos_x: float, pos_z: float,
                 raw_dir: Path, jpg_dir: Path, jpg_rel: Path,
                 extra_meta: dict) -> dict:
    pos = ",".join(str(float(v)) for v in camera["position"])
    target = ",".join(str(float(v)) for v in camera["target"])
    query = urllib.parse.urlencode({
        "format": "png", "width": "1280", "height": "720", "ui": "0",
        "pos": pos, "target": target, "fov": str(float(camera["fovDeg"])),
        "wbehavior": pose["behavior"],
        "wphase": str(float(pose["phaseRad"])),
        "wspeed": str(float(pose["speedMps"])),
        "waltitude": str(float(pose["altitudeMeters"])),
        "wterrain": terrain,
        "wposx": str(float(pos_x)),
        "wposz": str(float(pos_z)),
    })
    png = http_get(f"{session['url_base']}/render?{query}", timeout=420.0)
    w, h = png_info(png)
    raw_path = raw_dir / f"{shot_id}.png"
    raw_path.parent.mkdir(parents=True, exist_ok=True)
    raw_path.write_bytes(png)
    jpg_path = jpg_dir / jpg_rel
    jpg_path.parent.mkdir(parents=True, exist_ok=True)
    with Image.open(raw_path) as img:
        img.convert("RGB").save(jpg_path, format="JPEG", quality=92,
                                optimize=True)
    record = {
        "id": shot_id,
        **extra_meta,
        "terrain": terrain,
        "positionX": pos_x,
        "positionZ": pos_z,
        "behavior": pose["behavior"],
        "phaseRad": pose["phaseRad"],
        "speedMpsSubmitted": pose["speedMps"],
        "altitudeMetersSubmitted": pose["altitudeMeters"],
        "camera": camera,
        "renderQuality": 2,
        "resolution": [w, h],
        "sourcePng": str(raw_path),
        "sourcePngSha256": sha256_bytes(png),
        "committedJpeg": str(jpg_path),
        "committedJpegSha256": sha256_bytes(jpg_path.read_bytes()),
        "committedJpegBytes": jpg_path.stat().st_size,
        "width": w,
        "height": h,
        "pngBytes": len(png),
        "capturedUtc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
    }
    print(f"captured {shot_id} {w}x{h} {jpg_path.stat().st_size} B "
          f"jpg_sha={record['committedJpegSha256'][:12]}...", flush=True)
    return record


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--app", default="bin/app")
    parser.add_argument("--camera-config",
                        default="docs/reports/wildlife_anatomy_biomechanics_task05_assets/terrain_camera_config.json")
    parser.add_argument("--out-dir",
                        default="logs/wildlife-anatomy-biomechanics-task05/captures")
    parser.add_argument("--committed-dir",
                        default="docs/reports/wildlife_anatomy_biomechanics_task05_assets")
    parser.add_argument("--only", default="", help="comma-separated species ids")
    parser.add_argument("--mode", default="all",
                        choices=["all", "terrain", "temporal", "comparison"])
    parser.add_argument("--skip-existing", action="store_true")
    args = parser.parse_args()
    root = Path(__file__).resolve().parent.parent
    os.chdir(root)
    out_dir = Path(args.out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)
    committed = Path(args.committed_dir)
    committed.mkdir(parents=True, exist_ok=True)
    cfg_path = Path(args.camera_config)
    cfg_bytes = cfg_path.read_bytes()
    cfg = json.loads(cfg_bytes)
    only = {s for s in args.only.split(",") if s}
    manifest_path = committed / "metadata" / "capture_metadata.json"
    manifest_path.parent.mkdir(parents=True, exist_ok=True)
    manifest = {
        "schema": "wildlife-anatomy-biomechanics-task05-capture-v1",
        "createdUtc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        "gitHead": git_head(root),
        "scene": "assets/scenes/wildlife-terrain-validation.vkscene",
        "sceneDescription": "diagnostic six-patch analytic heightfield SDF rendered by the production HeightMapDistanceFunction + octree path; read-only WildlifeTerrainPatchProvider sampled by the production pose solver",
        "renderer": "production WildlifeRenderer -> WildlifePoseInput -> WildlifeGaitController -> WildlifePoseSolver (terrain full multi-segment solver) -> WildlifeAnatomyBuilder -> shared DynamicSdfBodyGpu",
        "qualityPreset": "maximum",
        "resolution": [1280, 720],
        "cameraConfig": str(cfg_path),
        "cameraConfigSha256": sha256_bytes(cfg_bytes),
        "displayNormalization": {
            "displayLengthMeters": float(cfg["displayLengthMeters"]),
            "note": "Terrain/temporal sessions multiply species dimensions AND speeds by displayLength/bodyLength (profile copies inside WildlifeBaselineRuntime only) so gait ratios are preserved; before/after comparison sessions use true Task 04 scale/camera."
        },
        "sessions": [],
        "shots": [],
    }
    if args.skip_existing and manifest_path.exists():
        try:
            existing = json.loads(manifest_path.read_text())
            for shot in existing.get("shots", []):
                if Path(shot.get("committedJpeg", "")).exists():
                    manifest["shots"].append(shot)
            for session in existing.get("sessions", []):
                logp = Path(session.get("serverLog", ""))
                if logp.exists():
                    manifest["sessions"].append(session)
        except Exception:
            pass

    def write_manifest():
        manifest["shotCount"] = len(manifest["shots"])
        manifest["perturbationNote"] = (
            "No image is fabricated or edited: every committed JPEG is a q92 resave "
            "of the genuine Maximum renderer PNG whose SHA-256 is recorded.")
        manifest_path.write_text(json.dumps(manifest, indent=2) + "\n")

    for species in SPECIES_ORDER:
        if only and species not in only:
            continue
        want_terrain = args.mode in ("all", "terrain", "temporal")
        want_comparison = args.mode in ("all", "comparison")
        if want_terrain:
            session_id = f"terrain__{species}"
            # Build shot list first so skip-existing works without starting app.
            shots = []
            if args.mode in ("all", "terrain"):
                for terrain in cfg["terrainOrder"]:
                    if args.skip_existing and (committed / "terrain" /
                            f"{species}__{terrain}.jpg").exists():
                        continue
                    shots.append({
                        "kind": "terrain", "shot_id": f"{species}__{terrain}",
                        "terrain": terrain,
                        "camera": cfg["terrainViews"][species][terrain],
                        "pose": {
                            "behavior": "walking",
                            "phaseRad": 0.65,
                            "speedMps": cfg["species"][species]["walkSpeed"],
                            "altitudeMeters": 0.0,
                        },
                        "posX": cfg["patchLayout"]["centers"][
                            cfg["terrainOrder"].index(terrain)][0],
                        "posZ": cfg["patchLayout"]["centers"][
                            cfg["terrainOrder"].index(terrain)][1],
                        "jpgRel": Path("terrain") / f"{species}__{terrain}.jpg",
                        "meta": {"species": species, "kind": "terrain_contact",
                                 "displayLengthMeters": float(cfg["displayLengthMeters"]),
                                 "note": "normalized display scale terrain contact view"},
                    })
            if args.mode in ("all", "temporal"):
                for seq in cfg["temporalSequences"]:
                    if seq["species"] != species:
                        continue
                    for frame in seq["frames"]:
                        sid = f"{seq['id']}__phase{frame['index']:02d}"
                        rel = Path("temporal") / seq["id"] / f"{sid}.jpg"
                        if args.skip_existing and (committed / rel).exists():
                            continue
                        shots.append({
                            "kind": "temporal", "shot_id": sid,
                            "terrain": seq["terrain"],
                            "camera": seq["camera"],
                            "pose": {
                                "behavior": frame["behavior"],
                                "phaseRad": frame["phaseRad"],
                                "speedMps": frame["speedBase"],
                                "altitudeMeters": frame["altitudeMeters"],
                            },
                            "posX": frame["positionX"],
                            "posZ": frame["positionZ"],
                            "jpgRel": rel,
                            "meta": {
                                "species": species, "kind": "temporal",
                                "sequenceId": seq["id"], "gait": seq["gait"],
                                "frameIndex": frame["index"], "frameCount": 8,
                                "cycleFraction": frame["cycleFraction"],
                                "displayScale": seq["displayScale"],
                                "displayHeightMeters": seq["displayHeightMeters"],
                                "travelPerCycleMeters": seq["travelPerCycleMeters"],
                                "note": "deterministic terrain temporal sequence",
                            },
                        })
            if shots:
                print(f"session {session_id}: {len(shots)} frames", flush=True)
                session = None
                try:
                    session = start_session(root, out_dir, species, session_id,
                                            normalized=True)
                    entry = {
                        "sessionId": session_id, "species": species,
                        "normalizedDisplay": True, "port": session["port"],
                        "command": session["command"], "env": session["env"],
                        "serverLog": str(session["log_path"]),
                        "status": "captured", "shots": [],
                    }
                    for s in shots:
                        record = capture_shot(
                            session, s["shot_id"], s["camera"], s["pose"],
                            s["terrain"], s["posX"], s["posZ"], out_dir,
                            committed, s["jpgRel"], s["meta"])
                        entry["shots"].append(record["id"])
                        manifest["shots"] = [
                            x for x in manifest["shots"] if x["id"] != record["id"]
                        ] + [record]
                    text = session["log_path"].read_text(
                        encoding="utf-8", errors="replace")
                    entry["groundDiagnosticLines"] = [
                        ln for ln in text.splitlines()
                        if "[WildlifeGround]" in ln or "[WildlifeBaseline]" in ln
                    ][-24:]
                    manifest["sessions"] = [
                        x for x in manifest["sessions"]
                        if x.get("sessionId") != session_id
                    ] + [entry]
                    write_manifest()
                except Exception as exc:  # noqa: BLE001
                    print(f"FAILED {session_id}: {exc}", file=sys.stderr,
                          flush=True)
                    write_manifest()
                    return 1
                finally:
                    if session is not None:
                        stop_session(session)

        if want_comparison:
            session_id = f"comparison__{species}"
            cam = cfg["beforeAfterViews"].get(species)
            if cam is None:
                continue
            rel = Path("comparison") / f"after_flat__{species}.jpg"
            if args.skip_existing and (committed / rel).exists():
                continue
            print(f"session {session_id}: 1 comparison frame", flush=True)
            session = None
            try:
                session = start_session(root, out_dir, species, session_id,
                                        normalized=False)
                center = cfg["patchLayout"]["centers"][0]
                record = capture_shot(
                    session, f"after_flat__{species}", cam,
                    {"behavior": "walking", "phaseRad": 0.65,
                     "speedMps": cfg["species"][species]["walkSpeed"],
                     "altitudeMeters": 0.0},
                    "flat", center[0], center[1], out_dir, committed, rel,
                    {"species": species, "kind": "before_after_flat",
                     "displayLengthMeters": 0.0,
                     "task04BeforeJpeg": f"docs/reports/wildlife_anatomy_biomechanics_task04_assets/animation/{species}__walk.jpg",
                     "note": "true-scale Task 04 camera shifted to flat patch #0"})
                entry = {
                    "sessionId": session_id, "species": species,
                    "normalizedDisplay": False, "port": session["port"],
                    "command": session["command"], "env": session["env"],
                    "serverLog": str(session["log_path"]),
                    "status": "captured", "shots": [record["id"]],
                }
                text = session["log_path"].read_text(
                    encoding="utf-8", errors="replace")
                entry["groundDiagnosticLines"] = [
                    ln for ln in text.splitlines()
                    if "[WildlifeGround]" in ln or "[WildlifeBaseline]" in ln
                ][-24:]
                manifest["shots"] = [
                    x for x in manifest["shots"] if x["id"] != record["id"]
                ] + [record]
                manifest["sessions"] = [
                    x for x in manifest["sessions"]
                    if x.get("sessionId") != session_id
                ] + [entry]
                write_manifest()
            except Exception as exc:  # noqa: BLE001
                print(f"FAILED {session_id}: {exc}", file=sys.stderr, flush=True)
                write_manifest()
                return 1
            finally:
                if session is not None:
                    stop_session(session)

    write_manifest()
    print(f"total committed shots: {manifest['shotCount']} -> {manifest_path}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
