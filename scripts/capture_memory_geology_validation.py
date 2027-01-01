#!/usr/bin/env python3
"""Reproducible Maximum-quality Vulkan runtime validation for Tasks 27-29.

Generates deterministic Open World `.vkscene` recipes for the Task 28
geological scenarios, tasks 27 memory-budget diagnostics and the Task 29
deterministic timeline diagnostics, launches the real production `bin/app`
agent server under a private nested Xwayland display (RADV hardware), waits for
scene/raymarch readiness and captures genuine 1280x720 PNG frames via
`GET /render` (both scene-only and UI-overlay). Logs, scenes, captures,
checksums, device/driver/Vulkan/build metadata and a structured manifest are
written under `logs/memory-geology-validation/`.

Run under the shared build/GPU lock:
  flock -w 7200 /tmp/opencode/vulkan-build-gpu.lock \
      python3 scripts/capture_memory_geology_validation.py

Options:
  --out DIR          output root (default logs/memory-geology-validation)
  --only a,b,c       comma-separated capture slugs
  --skip-captures    regenerate scenes/manifest preflight only
  --timeout SECONDS  per-scene readiness timeout (default 600)
  --port N           agent server port (default 8133)
  --keep-cwd         reuse the isolated run CWD/cache
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import time
import urllib.error
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DEFAULT_OUT = ROOT / "logs" / "memory-geology-validation"
RUN_CWD = Path("/tmp/opencode/memory-geology-cwd")
APP = ROOT / "bin" / "app"


# ── Generated geological event recipes (exact mirrors of GeologicalPreset) ──
def influence(shape: str, **kw) -> dict:
    out = {"shape": shape, "centerX": 0.0, "centerZ": 0.0,
           "radiusX": 2048.0, "radiusZ": 2048.0, "edgeSoftness": 0.35}
    out.update(kw)
    return out


def event(eid: str, label: str, etype: str, start_myr: float,
          duration_myr: float, seed: int, **kw) -> dict:
    out = {
        "id": eid, "label": label, "type": etype,
        "enabled": True, "intensity": 1.0, "seed": seed,
        "startTimeYears": start_myr * 1.0e6,
        "durationYears": duration_myr * 1.0e6,
        "dependencies": [],
        "influence": {"shape": "whole-map", "edgeSoftness": 0.35},
    }
    out.update(kw)
    return out


def preset_events(preset: str) -> tuple[dict, list[dict]]:
    """Returns (config_overrides, events) mirroring applyGeologicalPreset."""
    if preset == "ancient-mountain-range":
        events = [
            event("ancient-orogeny", "Ancient Mountain Orogeny",
                  "mountain-building", 0, 8, 0x1201,
                  verticalDisplacementMeters=1350.0,
                  deformationWavelengthMeters=5120.0,
                  influence=influence("ellipse", radiusX=3200.0,
                                      radiusZ=2600.0)),
            event("ancient-folding", "Regional Folding", "folding", 8, 4,
                  0x1202, dependencies=["ancient-orogeny"],
                  foldAmplitudeMeters=190.0, foldWavelengthMeters=1900.0,
                  orientationDegrees=24.0,
                  influence=influence("ellipse", radiusX=3400.0,
                                      radiusZ=2800.0)),
            event("ancient-fault", "Range-Bounding Normal Fault", "faulting",
                  11, 2, 0x1203, dependencies=["ancient-orogeny"],
                  faultType="normal", faultThrowMeters=170.0,
                  faultZoneWidthMeters=140.0, faultLengthMeters=5600.0,
                  faultStrikeDegrees=32.0),
            event("ancient-erosion", "Long Hydraulic Weathering",
                  "hydraulic-erosion", 14, 12, 0x1204,
                  dependencies=["ancient-orogeny"], erosionIterations=5,
                  maxErosionDepthMeters=34.0, hydraulicStrength=1.25,
                  weatheringStrength=0.7),
            event("ancient-sediment", "Piedmont Sedimentation",
                  "sedimentation", 25, 4, 0x1205,
                  dependencies=["ancient-erosion"], depositType="sedimentary",
                  depositThicknessMeters=32.0,
                  influence=influence("circle", centerX=900.0,
                                      centerZ=700.0, radiusX=2400.0,
                                      radiusZ=2400.0)),
            event("ancient-weathering", "Late Weathering", "weathering", 29, 9,
                  0x1206, dependencies=["ancient-orogeny"],
                  weatheringStrength=0.8, erosionIterations=2),
        ]
        return {"startAgeMa": 40.0, "endAgeMa": 0.0,
                "checkpointIntervalYears": 4.0e6,
                "maxCheckpoints": 5}, events
    if preset == "young-uplifted-mountains":
        events = [
            event("young-uplift", "Rapid Young Uplift", "mountain-building",
                  0, 2, 0x1301, verticalDisplacementMeters=920.0,
                  deformationWavelengthMeters=3600.0,
                  influence=influence("ellipse", radiusX=2600.0,
                                      radiusZ=2200.0)),
            event("young-folding", "Young Folding", "folding", 1.4, 1.2,
                  0x1302, dependencies=["young-uplift"],
                  foldAmplitudeMeters=95.0, foldWavelengthMeters=1700.0,
                  orientationDegrees=68.0,
                  influence=influence("ellipse", radiusX=3000.0,
                                      radiusZ=2500.0)),
            event("young-thrust", "Young Reverse Fault", "faulting", 2.0, 1.2,
                  0x1303, dependencies=["young-uplift"], faultType="reverse",
                  faultThrowMeters=120.0, faultZoneWidthMeters=110.0,
                  faultLengthMeters=4400.0, faultStrikeDegrees=110.0),
            event("young-incision", "Rapid River Incision", "river-incision",
                  2.6, 2.2, 0x1304, dependencies=["young-uplift"],
                  erosionIterations=4, maxErosionDepthMeters=26.0,
                  hydraulicStrength=1.45),
            event("young-thermal", "Young Talus Relaxation", "thermal-erosion",
                  3.5, 1.3, 0x1305, dependencies=["young-uplift"],
                  erosionIterations=2, thermalStrength=0.85,
                  weatheringStrength=0.0),
        ]
        return {"startAgeMa": 5.0, "endAgeMa": 0.0,
                "checkpointIntervalYears": 1.0e6,
                "maxCheckpoints": 4}, events
    if preset == "eroded-plateau":
        events = [
            event("plateau-lift", "Broad Plateau Uplift", "tectonic-uplift",
                  0, 5, 0x1401, verticalDisplacementMeters=700.0,
                  deformationWavelengthMeters=6000.0),
            event("plateau-weathering", "Plateau Weathering", "weathering",
                  5, 16, 0x1402, dependencies=["plateau-lift"],
                  weatheringStrength=0.75, erosionIterations=3,
                  maxErosionDepthMeters=22.0),
            event("plateau-erosion", "Plateau Dissection", "hydraulic-erosion",
                  7, 19, 0x1403, dependencies=["plateau-lift"],
                  erosionIterations=6, maxErosionDepthMeters=40.0,
                  hydraulicStrength=0.95, thermalStrength=0.7),
            event("plateau-incision", "Plateau River Incision",
                  "river-incision", 12, 16, 0x1404,
                  dependencies=["plateau-lift"], erosionIterations=4,
                  maxErosionDepthMeters=32.0, hydraulicStrength=1.2),
            event("plateau-thermal", "Plateau Slope Relaxation",
                  "thermal-erosion", 18, 10, 0x1405,
                  dependencies=["plateau-lift"], erosionIterations=2,
                  thermalStrength=0.75),
        ]
        return {"startAgeMa": 30.0, "endAgeMa": 0.0,
                "checkpointIntervalYears": 3.0e6, "maxCheckpoints": 4,
                "substrateResistance": 0.82}, events
    if preset == "glacial-alpine-landscape":
        events = [
            event("alpine-uplift", "Alpine Uplift", "mountain-building", 0,
                  3.5, 0x1501, verticalDisplacementMeters=860.0,
                  deformationWavelengthMeters=3600.0,
                  influence=influence("ellipse", centerZ=-700.0,
                                      radiusX=3200.0, radiusZ=2300.0)),
            event("alpine-folding", "Alpine Folding", "folding", 2.8, 2.0,
                  0x1502, dependencies=["alpine-uplift"],
                  foldAmplitudeMeters=130.0, foldWavelengthMeters=2100.0,
                  orientationDegrees=5.0,
                  influence=influence("ellipse", centerZ=-600.0,
                                      radiusX=3200.0, radiusZ=2400.0)),
            event("alpine-glaciation", "Alpine Glaciation", "glacial", 4.0,
                  6.0, 0x1503, dependencies=["alpine-uplift"],
                  influence=influence("ellipse", centerZ=-700.0,
                                      radiusX=3300.0, radiusZ=2600.0),
                  glacierTemperatureThresholdC=0.0,
                  snowAccumulationScale=1.25, glacierFlowDirectionDegrees=90.0,
                  glacierErosionIntensity=1.35, glacierFlowIterations=4.0,
                  glacierMoraineFraction=0.45, glacierTillThicknessMeters=24.0,
                  glacierLakeBasinDepthMeters=28.0),
            event("alpine-postglacial", "Post-Glacial Fluvial Rework",
                  "hydraulic-erosion", 9.8, 1.8, 0x1504,
                  dependencies=["alpine-glaciation"], erosionIterations=2,
                  maxErosionDepthMeters=12.0, hydraulicStrength=0.9),
        ]
        return {"startAgeMa": 12.0, "endAgeMa": 0.0,
                "checkpointIntervalYears": 1.5e6,
                "maxCheckpoints": 4}, events
    if preset == "sedimentary-basin":
        events = [
            event("basin-subsidence", "Basin Subsidence",
                  "tectonic-subsidence", 0, 8, 0x1701,
                  verticalDisplacementMeters=-520.0,
                  deformationWavelengthMeters=4600.0,
                  influence=influence("ellipse", radiusX=3600.0,
                                      radiusZ=2900.0)),
            event("basin-lower-sediment", "Lower Basin Sediment",
                  "sedimentation", 2, 10, 0x1702,
                  dependencies=["basin-subsidence"],
                  depositType="sedimentary", depositThicknessMeters=170.0,
                  compactionFraction=0.30,
                  influence=influence("ellipse", radiusX=3400.0,
                                      radiusZ=2800.0)),
            event("basin-compaction", "Burial Compaction", "compaction", 12,
                  2, 0x1703, dependencies=["basin-lower-sediment"],
                  compactionFraction=0.30,
                  influence=influence("ellipse", radiusX=3400.0,
                                      radiusZ=2800.0)),
            event("basin-upper-sediment", "Upper Basin Sediment",
                  "sedimentation", 14, 6, 0x1704,
                  dependencies=["basin-compaction"], depositType="sand",
                  depositThicknessMeters=105.0, unconformity=True,
                  influence=influence("ellipse", radiusX=3300.0,
                                      radiusZ=2700.0)),
            event("basin-inversion", "Basin Inversion Uplift",
                  "tectonic-uplift", 20, 3, 0x1705,
                  dependencies=["basin-upper-sediment"],
                  verticalDisplacementMeters=260.0,
                  influence=influence("ellipse", radiusX=3600.0,
                                      radiusZ=2800.0)),
            event("basin-inversion-erosion", "Inversion Erosion",
                  "hydraulic-erosion", 23, 10, 0x1706,
                  dependencies=["basin-inversion"], erosionIterations=4,
                  maxErosionDepthMeters=36.0),
        ]
        return {"startAgeMa": 35.0, "endAgeMa": 0.0,
                "checkpointIntervalYears": 3.0e6,
                "maxCheckpoints": 4}, events
    if preset == "river-carved-canyon":
        events = [
            event("canyon-lift", "Canyon Plateau Uplift", "tectonic-uplift",
                  0, 2, 0x1801, verticalDisplacementMeters=520.0,
                  deformationWavelengthMeters=5200.0),
            event("canyon-incision", "Main River Incision", "river-incision",
                  2, 6, 0x1802, dependencies=["canyon-lift"],
                  erosionIterations=5, maxErosionDepthMeters=38.0,
                  hydraulicStrength=1.55, sedimentTransportCapacity=1.25),
            event("canyon-tributaries", "Tributary Incision",
                  "hydraulic-erosion", 3.5, 5, 0x1803,
                  dependencies=["canyon-lift"], erosionIterations=3,
                  maxErosionDepthMeters=24.0, hydraulicStrength=1.1),
            event("canyon-walls", "Canyon Wall Relaxation",
                  "thermal-erosion", 4, 5.5, 0x1804,
                  dependencies=["canyon-lift"], erosionIterations=2,
                  thermalStrength=0.9),
        ]
        return {"startAgeMa": 10.0, "endAgeMa": 0.0,
                "checkpointIntervalYears": 1.5e6,
                "maxCheckpoints": 4}, events
    if preset == "coastal-landscape":
        events = [
            event("coastal-uplift", "Coastal Hinterland Uplift",
                  "tectonic-uplift", 0, 2, 0x1901,
                  verticalDisplacementMeters=260.0,
                  deformationWavelengthMeters=4800.0,
                  influence=influence("ellipse", centerX=-800.0,
                                      centerZ=-500.0, radiusX=3600.0,
                                      radiusZ=2800.0)),
            event("sea-level-rise", "Mid-Holocene Sea-Level Rise",
                  "sea-level-change", 0.6, 2.4, 0x1902,
                  dependencies=["coastal-uplift"], targetSeaLevelMeters=55.0,
                  coastalErosionStrength=0.75,
                  coastalDepositionStrength=0.65,
                  shorelineBandMeters=420.0,
                  coastalDepositThicknessMeters=8.0),
            event("sea-level-fall", "Late Sea-Level Fall", "sea-level-change",
                  3.6, 1.8, 0x1903, dependencies=["sea-level-rise"],
                  targetSeaLevelMeters=-28.0, coastalErosionStrength=0.55,
                  coastalDepositionStrength=0.75, shorelineBandMeters=480.0,
                  coastalDepositThicknessMeters=7.0),
            event("coastal-river", "Coastal River Incision",
                  "river-incision", 2.5, 3.5, 0x1904,
                  dependencies=["coastal-uplift"], erosionIterations=3,
                  maxErosionDepthMeters=20.0),
            event("sea-level-recovery", "Present Sea-Level Recovery",
                  "sea-level-change", 5.5, 2.0, 0x1905,
                  dependencies=["sea-level-fall"],
                  targetSeaLevelMeters=18.0, coastalErosionStrength=0.45,
                  coastalDepositionStrength=0.65, shorelineBandMeters=400.0,
                  coastalDepositThicknessMeters=6.0),
            event("coastal-weathering", "Coastal Weathering", "weathering",
                  4.5, 3.0, 0x1906, dependencies=["coastal-uplift"],
                  weatheringStrength=0.55, erosionIterations=2,
                  maxErosionDepthMeters=14.0),
        ]
        return {"startAgeMa": 8.0, "endAgeMa": 0.0,
                "checkpointIntervalYears": 1.5e6,
                "maxCheckpoints": 4}, events
    raise ValueError(preset)


SCENARIOS = [
    # slug, title, preset, substrate rock, debug channel, extra config
    ("task28_uplifted_range", "Task 28 uplifted mountain range",
     "young-uplifted-mountains", "granite", 1, {}),
    ("task28_folded_faulted",
     "Task 28/29 folded/faulted sedimentary region and deterministic timeline",
     "ancient-mountain-range", "limestone", 3,
     {"seed": 0x29AA2026, "checkpointIntervalYears": 2.0e6,
      "maxCheckpoints": 6}),
    ("task28_river_incision", "Task 28 river valley progressive incision",
     "river-carved-canyon", "sandstone", 22, {}),
    ("task28_alluvial_deposition", "Task 28 alluvial plain sediment deposition",
     "sedimentary-basin", "shale", 6,
     {"startAgeMa": 35.0, "endAgeMa": 18.0, "maxCheckpoints": 2}),
    ("task28_weathered_rocky", "Task 28 weathered rocky landscape",
     "eroded-plateau", "granite", 8, {}),
    ("task28_sedimentary_basin", "Task 28 sedimentary basin",
     "sedimentary-basin", "shale", 9, {"seed": 4321}),
    ("task28_rock_strength_contrast", "Task 28 contrasting rock strengths",
     "glacial-alpine-landscape", "basalt", 18, {"seed": 5678}),
    ("task28_soil_vegetation_transition",
     "Task 28 geological transition soil/vegetation",
     "coastal-landscape", "sandstone", 23, {"seed": 6789}),
]


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def png_size(data: bytes) -> tuple[int, int]:
    if len(data) < 24 or data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("not a PNG")
    return int.from_bytes(data[16:20], "big"), int.from_bytes(data[20:24], "big")


def prepare_run_cwd(fresh: bool) -> None:
    if fresh and RUN_CWD.exists():
        shutil.rmtree(RUN_CWD)
    RUN_CWD.mkdir(parents=True, exist_ok=True)
    for entry in (ROOT / "bin").iterdir():
        name = entry.name
        if name in {"app", "server", "screenshot.png", "pipeline_cache.bin",
                    "cache", "assets"}:
            continue
        link = RUN_CWD / name
        if link.is_symlink():
            link.unlink()
        elif link.exists():
            continue
        link.symlink_to(entry.resolve())
    assets = RUN_CWD / "assets"
    if assets.is_symlink():
        assets.unlink()
    assets.mkdir(exist_ok=True)
    bin_assets = ROOT / "bin" / "assets"
    if bin_assets.exists():
        for entry in bin_assets.iterdir():
            link = assets / entry.name
            if link.is_symlink() or link.exists():
                continue
            link.symlink_to(entry.resolve())
    for name in ("cache", "pipeline_cache.bin"):
        src = ROOT / "bin" / name
        dst = RUN_CWD / name
        if src.exists() and not dst.exists():
            dst.symlink_to(src.resolve())


def start_xwayland(display_num: int) -> tuple[subprocess.Popen, str, str]:
    display = f":{display_num}"
    xauth = shutil.which("xauth")
    if not xauth:
        raise RuntimeError("xauth is required for a private Xwayland display")
    auth_file = Path(f"/tmp/opencode/mg-xauth-{display_num}")
    auth_file.unlink(missing_ok=True)
    subprocess.run([xauth, "-f", str(auth_file), "add", display, ".",
                    "0123456789abcdef0123456789abcdef"],
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                   check=False)
    log_file = open(f"/tmp/opencode/mg-xwayland-{display_num}.log", "w")
    proc = subprocess.Popen(
        ["Xwayland", display, "-rootless", "-noreset", "-accessx", "-core",
         "-auth", str(auth_file)],
        stdout=log_file, stderr=subprocess.STDOUT)
    time.sleep(1.2)
    if proc.poll() is None and Path(f"/tmp/.X11-unix/X{display_num}").exists():
        return proc, display, str(auth_file)
    if proc.poll() is None:
        proc.terminate()
    raise RuntimeError(f"could not start private Xwayland display {display}")


def write_scene(out: Path, base_doc: dict, slug: str, title: str,
                preset: str, rock: str, enabled: bool,
                extra: dict) -> tuple[Path, dict]:
    config, events = preset_events(preset)
    config.update(extra)
    config.update({
        "enabled": enabled,
        "seed": int(config.get("seed", 20261231)),
        "resolutionMeters": 256.0,
        "waterLevelMeters": 0.0,
        "initialSubstrateThicknessMeters": 2048.0,
        "substrateResistance": float(config.get("substrateResistance", 0.65)),
        "substrateRockType": rock,
        "simulationSpeed": 1.0,
        "fallbackTemperatureC": 8.0,
        "preset": preset,
        "events": events,
    })
    doc = json.loads(json.dumps(base_doc))
    doc["metadata"]["name"] = title
    doc["metadata"]["description"] = (
        f"Memory/geology runtime validation scenario '{slug}': deterministic "
        f"Open World terrain with Task 28/29 geological timeline "
        f"(preset={preset}, rock={rock}, enabled={enabled}).")
    doc["metadata"]["createdUtc"] = "2026-12-31T00:00:00Z"
    doc["sceneName"] = title
    doc["presentation"]["displayName"] = title
    doc["sceneConfiguration"]["forest"] = {
        "enabled": False, "treesPerFamily": 0, "fullDensity": False}
    doc["sceneConfiguration"]["water"] = {
        "enabled": True, "marginTiles": 2, "tileMultiplier": 4}
    tc = doc["terrainConfiguration"]
    tc["worldGenesis"] = {"enabled": False}
    tc["geologicalTime"] = config
    scenes_dir = out / "scenes"
    scenes_dir.mkdir(parents=True, exist_ok=True)
    path = scenes_dir / f"{slug}.vkscene"
    path.write_text(json.dumps(doc, indent=2) + "\n")
    return path, config


def http_json(url: str, timeout: float = 20.0):
    with urllib.request.urlopen(url, timeout=timeout) as response:
        return json.loads(response.read().decode("utf-8"))


def wait_scene_ready(base: str, proc: subprocess.Popen, log_path: Path,
                     log_offset: int, timeout: float) -> tuple[float, str]:
    deadline = time.time() + timeout
    started = time.monotonic()
    last = ""
    while time.time() < deadline:
        if proc.poll() is not None:
            raise RuntimeError(
                f"agent server exited with code {proc.returncode} while "
                f"loading scene")
        try:
            state = http_json(base + "/state", timeout=10.0)
            scene = state.get("scene", {})
            if scene.get("contentError"):
                raise RuntimeError(str(scene["contentError"]))
            text = log_path.read_text(errors="replace")[log_offset:]
            raymarch_ok = "[raymarch] published revision" in text
            if (scene.get("contentReady") and
                    not scene.get("contentLoading") and raymarch_ok):
                time.sleep(2.5)
                return time.monotonic() - started, text
        except (urllib.error.URLError, TimeoutError, ConnectionError, OSError) as e:
            last = str(e)
        time.sleep(0.5)
    raise RuntimeError(f"timed out waiting for scene ready ({last})")


def render_frame(base: str, ui: bool, timeout: float = 300.0) -> tuple[bytes, dict]:
    url = base + f"/render?format=png&width=1280&height=720&ui={'1' if ui else '0'}"
    started = time.perf_counter()
    with urllib.request.urlopen(url, timeout=timeout) as response:
        data = response.read()
        meta = {
            "width": response.headers.get("X-Render-Width", "?"),
            "height": response.headers.get("X-Render-Height", "?"),
            "mime": response.headers.get("Content-Type", "?"),
        }
    meta["seconds"] = round(time.perf_counter() - started, 3)
    if len(data) < 1024:
        raise RuntimeError(f"render too small: {len(data)} bytes")
    w, h = png_size(data)
    if (w, h) != (1280, 720):
        raise RuntimeError(f"unexpected PNG extent {w}x{h}")
    return data, meta


ERROR_RE = re.compile(
    r"Validation Error|validation\((ERROR|error)|VUID-|"
    r"VK_ERROR_DEVICE_LOST|DEVICE_LOST|device lost|Segmentation fault|"
    r"SIGSEGV|terminate called|monitored command dumped core")
WARN_RE = re.compile(r"validation\(warning\)|Validation Warning")


def scan_log(text: str) -> dict:
    errors = [line.strip() for line in text.splitlines()
              if ERROR_RE.search(line)]
    warnings = [line.strip() for line in text.splitlines()
                if WARN_RE.search(line)]
    geo_lines = [line.strip() for line in text.splitlines()
                 if ("geologicalTime" in line or "Task29 timeline" in line or
                     "[geology-validation]" in line or
                     "worldGenesis" in line or "LocalScene::loadScene Ok" in line
                     or "[raymarch] published revision" in line)]
    return {
        "validationErrors": errors[:30],
        "validationWarnings": warnings[:20],
        "validationClean": not errors,
        "selectedLogLines": geo_lines[:80],
    }


def collect_environment(out: Path) -> dict:
    env_dir = out / "environment"
    env_dir.mkdir(parents=True, exist_ok=True)
    commands = {
        "uname": ["uname", "-a"],
        "gitHead": ["git", "rev-parse", "HEAD"],
        "gitStatus": ["git", "status", "--short"],
        "compiler": ["g++", "--version"],
        "gpuPci": ["lspci", "-nn"],
        "mesaPackages": ["dpkg-query", "-W", "-f=${Package} ${Version}\n",
                         "mesa-vulkan-drivers", "libvulkan1"],
        "vulkaninfo": ["vulkaninfo", "--summary"],
    }
    texts = {}
    for key, cmd in commands.items():
        try:
            timeout = 6 if key == "vulkaninfo" else 20
            done = subprocess.run(cmd, cwd=str(ROOT), capture_output=True,
                                  text=True, timeout=timeout, check=False)
            texts[key] = (done.stdout or "") + (done.stderr or "")
        except Exception as e:  # noqa: BLE001
            texts[key] = f"unavailable: {e}"
        (env_dir / f"{key}.txt").write_text(texts[key])
    info = {
        "uname": texts.get("uname", "").strip(),
        "gitHead": texts.get("gitHead", "").strip(),
        "gitStatus": texts.get("gitStatus", ""),
        "compiler": texts.get("compiler", "").splitlines()[0]
        if texts.get("compiler") else "",
        "vulkaninfoSummary": texts.get("vulkaninfo", "")[:8000],
        "gpuPci": "\n".join(
            line for line in texts.get("gpuPci", "").splitlines()
            if re.search(r"VGA|3D|Display", line))[:2000],
        "mesaPackages": texts.get("mesaPackages", "")[:1000],
        "buildTimestamp": (ROOT / "bin" / "build_timestamp.txt").read_text().strip()
        if (ROOT / "bin" / "build_timestamp.txt").exists() else "",
        "appSha256": sha256_file(ROOT / "bin" / "app")
        if (ROOT / "bin" / "app").exists() else "",
    }
    (env_dir / "environment.json").write_text(json.dumps(info, indent=2) + "\n")
    return info


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--out", default=str(DEFAULT_OUT))
    parser.add_argument("--only", default="")
    parser.add_argument("--skip-captures", action="store_true")
    parser.add_argument("--timeout", type=float, default=600.0)
    parser.add_argument("--port", type=int, default=8133)
    parser.add_argument("--keep-cwd", action="store_true")
    args = parser.parse_args()
    out = Path(args.out).resolve()
    out.mkdir(parents=True, exist_ok=True)
    (out / "captures").mkdir(exist_ok=True)
    (out / "logs").mkdir(exist_ok=True)
    env = collect_environment(out)

    base_doc = json.loads((ROOT / "assets/scenes/open-world.vkscene").read_text())
    # Keep the document's default camera (ocean foreground / 8 km island).

    items = []
    for slug, title, preset, rock, channel, extra in SCENARIOS:
        scene_path, config = write_scene(out, base_doc, slug, title, preset,
                                         rock, True, extra)
        is_timeline = slug == "task28_folded_faulted"
        items.append({
            "kind": "geology+timeline" if is_timeline else "geology",
            "slug": slug, "title": title, "preset": preset, "seed": config["seed"],
            "debugChannel": channel, "snapshotIndex": 99,
            "scenePath": str(scene_path),
            "weak_env": {
                "VULKAN_GEOLOGY_VALIDATION_VIEW": "1",
                "VULKAN_GEOLOGY_SNAPSHOT_INDEX": "99",
                "VULKAN_GEOLOGY_DEBUG_CHANNEL": str(channel),
                "VULKAN_GEOLOGY_DEBUG_RES": "48",
            },
            "captureUi": True,
        })
    # Shared initial terrain (identical base seed/terrain; geology disabled).
    init_path, init_config = write_scene(
        out, base_doc, "task28_initial_shared",
        "Task 28 deterministic initial Open World terrain",
        "young-uplifted-mountains", "granite", False, {"seed": 20261231})
    # override rock key since disabled; write_scene still emits preset events
    items.append({
        "kind": "initial",
        "slug": "task28_initial_shared",
        "title": "Task 28 deterministic initial Open World terrain",
        "preset": "young-uplifted-mountains", "seed": init_config["seed"],
        "scenePath": str(init_path), "weak_env": {}, "captureUi": False,
    })
    # Task 27 memory diagnostics: default and constrained budgets on the
    # uplifted scenario (same terrain/geology, distinct controller budgets).
    mem_scene = out / "scenes" / "task28_uplifted_range.vkscene"
    items.append({
        "kind": "memory-default",
        "slug": "task27_memory_default",
        "title": "Task 27 memory budget diagnostics (default host budget)",
        "preset": "young-uplifted-mountains", "seed": 20261231,
        "scenePath": str(mem_scene),
        "weak_env": {"VULKAN_MEMORY_WIDGET": "1"},
        "captureUi": True,
    })
    items.append({
        "kind": "memory-constrained",
        "slug": "task27_memory_constrained_128mb",
        "title": "Task 27 memory budget diagnostics (constrained 128 MiB CPU budget)",
        "preset": "young-uplifted-mountains", "seed": 20261231,
        "scenePath": str(mem_scene),
        "weak_env": {
            "VULKAN_MEMORY_WIDGET": "1",
            "VULKAN_MEMORY_BUDGET_MB": "128",
            "VULKAN_MEMORY_SAFETY_MARGIN_PCT": "6",
            "VULKAN_MEMORY_HEADROOM_PCT": "4",
        },
        "captureUi": True,
    })
    if args.only:
        allow = {s.strip() for s in args.only.split(",") if s.strip()}
        items = [it for it in items if it["slug"] in allow]

    manifest_path = out / "manifest.json"
    prior_captures = {}
    if manifest_path.exists():
        try:
            prior = json.loads(manifest_path.read_text())
            for entry in prior.get("captures", []):
                if isinstance(entry, dict) and entry.get("slug"):
                    prior_captures[entry["slug"]] = entry
        except Exception:  # noqa: BLE001
            prior_captures = {}
    manifest = {
        "task": "memory-geology-runtime-validation",
        "baselineGitHead": env.get("gitHead"),
        "buildTimestamp": env.get("buildTimestamp"),
        "appSha256": env.get("appSha256"),
        "quality": "maximum",
        "resolution": "1280x720",
        "environment": env,
        "captures": [],
    }
    if args.skip_captures:
        manifest_path.write_text(json.dumps(manifest, indent=2) + "\n")
        print(f"Generated {len(items)} scene recipes under {out / 'scenes'}")
        return 0

    prepare_run_cwd(not args.keep_cwd)
    display_num = 118
    xwayland, display, auth = start_xwayland(display_num)
    port = args.port
    try:
        for item in items:
            log_path = out / "logs" / f"{item['slug']}.log"
            scene_path = Path(item["scenePath"])
            log_offset = log_path.stat().st_size if log_path.exists() else 0
            env_vars = os.environ.copy()
            env_vars.update({
                "DISPLAY": display,
                "XAUTHORITY": auth,
                "VULKAN_GRAPHICS_QUALITY": "maximum",
                "VULKAN_NO_VIDEO": "1",
                "VULKAN_SIM_PAUSED": "1",
                "VULKAN_MEMORY_UPDATE_MS": "0",
            })
            env_vars.update(item.get("weak_env", {}))
            cmd = [str(APP), f"--serve={port}", "--local", "--scene",
                   str(scene_path)]
            command_str = " ".join(cmd)
            started = time.time()
            with open(log_path, "a") as log_handle:
                proc = subprocess.Popen(cmd, cwd=str(RUN_CWD), env=env_vars,
                                        stdout=log_handle,
                                        stderr=subprocess.STDOUT)
            record = {
                "slug": item["slug"], "kind": item["kind"],
                "title": item["title"], "preset": item.get("preset"),
                "seed": item.get("seed"),
                "scenePath": str(scene_path),
                "sceneSha256": sha256_file(scene_path),
                "command": command_str,
                "environmentOverrides": {
                    "VULKAN_GRAPHICS_QUALITY": "maximum",
                    "VULKAN_NO_VIDEO": "1",
                    "VULKAN_SIM_PAUSED": "1",
                    **item.get("weak_env", {}),
                },
                "log": str(log_path),
                "captures": [],
            }
            try:
                base = f"http://127.0.0.1:{port}"
                ready = False
                deadline = time.time() + args.timeout
                while time.time() < deadline:
                    if proc.poll() is not None:
                        raise RuntimeError(
                            f"app exited with {proc.returncode} before ready")
                    try:
                        state = http_json(base + "/state", timeout=5.0)
                        scene = state.get("scene", {})
                        if scene.get("contentError"):
                            raise RuntimeError(str(scene["contentError"]))
                        if scene.get("contentReady"):
                            ready = True
                            break
                    except RuntimeError:
                        raise
                    except Exception:  # noqa: BLE001
                        pass
                    time.sleep(1.0)
                if not ready:
                    raise RuntimeError("scene did not become content-ready")
                load_sec, text = wait_scene_ready(
                    base, proc, log_path, log_offset, args.timeout)
                record["loadSeconds"] = round(load_sec, 3)
                want_ui = item.get("captureUi", True)
                for ui in ([False, True] if want_ui else [False]):
                    suffix = "ui" if ui else "scene"
                    png_path = out / "captures" / f"{item['slug']}_{suffix}.png"
                    data, meta = render_frame(base, ui)
                    png_path.write_bytes(data)
                    record["captures"].append({
                        "ui": ui, "path": str(png_path),
                        "sha256": hashlib.sha256(data).hexdigest(),
                        "bytes": len(data), "size": f"{meta['width']}x{meta['height']}",
                        "renderSeconds": meta["seconds"],
                    })
                final_text = log_path.read_text(errors="replace")
                record["logScan"] = scan_log(final_text)
                record["loadSecondsTotal"] = round(time.time() - started, 3)
                record["appExitCode"] = proc.poll()
            except Exception as e:  # noqa: BLE001
                record["error"] = str(e)
                record["loadSecondsTotal"] = round(time.time() - started, 3)
                record["appExitCode"] = proc.poll()
                if log_path.exists():
                    record["logScan"] = scan_log(
                        log_path.read_text(errors="replace"))
            finally:
                if proc.poll() is None:
                    proc.terminate()
                    try:
                        proc.wait(timeout=15)
                    except subprocess.TimeoutExpired:
                        proc.kill()
                        proc.wait(timeout=10)
                record["returnCode"] = proc.returncode
            prior_captures[item["slug"]] = record
            ordered = [prior_captures[it["slug"]]
                       for it in items if it["slug"] in prior_captures]
            for slug, rec in prior_captures.items():
                if rec not in ordered:
                    ordered.append(rec)
            manifest["captures"] = ordered
            manifest_path.write_text(json.dumps(manifest, indent=2) + "\n")
            status = "ERROR" if "error" in record else "OK"
            clean = record.get("logScan", {}).get("validationClean", False)
            print(f"[{status}] {item['slug']} load={record.get('loadSecondsTotal')}s "
                  f"captures={len(record['captures'])} validationClean={clean}",
                  flush=True)
    finally:
        if xwayland.poll() is None:
            xwayland.terminate()
            try:
                xwayland.wait(timeout=5)
            except subprocess.TimeoutExpired:
                xwayland.kill()
    return 0


if __name__ == "__main__":
    sys.exit(main())
