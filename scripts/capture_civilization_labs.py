#!/usr/bin/env python3
"""Repeatable Maximum-quality runtime capture harness for the four
Civilization labs (Architecture, Religious Architecture, Historical Gardens,
Historical Agriculture).

One production agent-server process (`bin/app --serve --headless --local`)
loads each generated single-entry `.vkscene` document through the real WS
`scene.load` command, waits for content/raymarch readiness and the lab widget's
deterministic camera framing, and captures the live frame through `GET /render`
at 1280x720. Logs, PNGs, scene recipes, SHA-256 checksums and a structured
manifest are written under `logs/civilization-labs-validation/`.

Usage:
  flock -w 7200 /tmp/opencode/vulkan-build-gpu.lock \
      python3 scripts/capture_civilization_labs.py --frames 2 --live
Options:
  --out DIR            output root (default logs/civilization-labs-validation)
  --lab KIND           architecture|religious|gardens|agriculture
  --only a,b,c         comma-separated scenario slugs
  --frames N           kept for compatibility (server renders live frames)
  --timeout SECONDS    per-scenario timeout (default 600)
  --live               run the live-regeneration widget/controller checks for
                       all four built-in lab scenes (seed edit + comparison
                       entry, requiring two scene builds in one process)
  --skip-captures      with --live, skip the 35 scenario captures
  --fresh-cwd          recreate the isolated run CWD (cold pipeline cache)
  --flat-shading-compat  set VULKAN_DISABLE_PROCEDURAL_SHADING=1 (documented
                         RADV live-procedural-shade compatibility fallback;
                         Maximum quality and baked procedural layers stay on)
  --no-repeat-check    skip the final repeated same-seed capture comparison
  --view N             lab camera framing mode (0 selected, 1 all,
                         2 exterior, 3 interior); default 0
  --display NAME       existing X11 display to use (with XAUTHORITY from
                       the environment). By default a private nested
                       Xwayland display is started on the current Wayland
                       session so DRI3/real RADV hardware is selected.
  --xvfb               start a private Xvfb display (software WSI fallback;
                       not valid for RADV hardware validation)
"""
from __future__ import annotations

import argparse
import datetime as dt
import hashlib
import json
import os
import re
import shutil
import socket
import subprocess
import sys
import time
import urllib.error
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DEFAULT_OUT = ROOT / "logs" / "civilization-labs-validation"
RUN_CWD = Path("/tmp/opencode/civ-labs-cwd")
APP = ROOT / "bin" / "app"
sys.path.insert(0, str(Path(__file__).resolve().parent))
import agent_client  # noqa: E402

LABS = {
    "architecture": {
        "scene": "assets/scenes/architecture-lab.vkscene",
        "key": "architectureLab",
        "generated": "[ArchitectureLab] generated ",
    },
    "religious": {
        "scene": "assets/scenes/religious-architecture-lab.vkscene",
        "key": "religiousLab",
        "generated": "[ReligiousLab] generated ",
    },
    "gardens": {
        "scene": "assets/scenes/garden-lab.vkscene",
        "key": "gardenLab",
        "generated": "[GardenLab] generated ",
    },
    "agriculture": {
        "scene": "assets/scenes/agriculture-lab.vkscene",
        "key": "agricultureLab",
        "generated": "[AgricultureLab] generated ",
    },
}

SCENARIOS = [
    ("architecture", "minho-rural-house", "Traditional Minho rural house",
     {"regionId": "portugal-minho", "styleId": "portuguese-vernacular",
      "typologyId": "casa-de-sobrado", "periodId": "portuguese-19c", "seed": 101}),
    ("architecture", "tras-os-montes-stone-house", "Trás-os-Montes stone house",
     {"regionId": "portugal-tras-os-montes", "styleId": "portuguese-vernacular",
      "typologyId": "casa-de-sobrado", "periodId": "portuguese-19c", "seed": 102}),
    ("architecture", "alentejo-whitewashed-farmhouse", "Alentejo whitewashed farmhouse",
     {"regionId": "portugal-alentejo", "styleId": "portuguese-vernacular",
      "typologyId": "monte", "periodId": "portuguese-19c", "seed": 103}),
    ("architecture", "algarve-traditional-house", "Algarve traditional house",
     {"regionId": "portugal-algarve", "styleId": "portuguese-vernacular",
      "typologyId": "casa-algarvia", "periodId": "portuguese-19c", "seed": 104}),
    ("architecture", "madeira-traditional-house", "Madeira traditional house",
     {"regionId": "portugal-madeira", "styleId": "portuguese-vernacular",
      "typologyId": "palheiro", "periodId": "portuguese-19c", "seed": 105}),
    ("architecture", "roman-iberian-courtyard-house", "Roman Iberian courtyard house",
     {"regionId": "portugal", "styleId": "roman-classical", "typologyId": "domus",
      "periodId": "roman-empire", "seed": 111}),
    ("architecture", "medieval-half-timbered-house", "Medieval northern European half-timbered house",
     {"regionId": "england", "styleId": "medieval", "typologyId": "house",
      "seed": 112}),
    ("architecture", "renaissance-residence", "Renaissance European residence",
     {"regionId": "france", "styleId": "french-renaissance",
      "typologyId": "manor-house", "periodId": "european-renaissance", "seed": 113}),
    ("religious", "portuguese-romanesque-church", "Portuguese Romanesque rural church",
     {"regionId": "portugal-minho", "styleId": "portuguese-romanesque",
      "typologyId": "parish-church", "periodId": "portuguese-romanesque",
      "year": 1150, "seed": 201}),
    ("religious", "portuguese-gothic-church", "Portuguese Gothic church",
     {"regionId": "portugal-beira", "styleId": "portuguese-gothic",
      "typologyId": "parish-church", "periodId": "portuguese-gothic",
      "year": 1350, "seed": 202}),
    ("religious", "manueline-monastery", "Manueline religious building",
     {"regionId": "portugal-estremadura", "styleId": "portuguese-manueline",
      "typologyId": "monastery", "periodId": "portuguese-manueline",
      "year": 1510, "seed": 203}),
    ("religious", "portuguese-baroque-church", "Portuguese Baroque church",
     {"regionId": "portugal-estremadura", "styleId": "portuguese-baroque",
      "typologyId": "parish-church", "periodId": "portuguese-baroque",
      "tradition": "catholic", "year": 1720, "seed": 204}),
    ("religious", "french-gothic-cathedral", "French Gothic cathedral",
     {"regionId": "france", "styleId": "gothic", "typologyId": "cathedral",
      "periodId": "late-middle-ages", "year": 1250, "seed": 205}),
    ("religious", "byzantine-church", "Byzantine church",
     {"regionId": "byzantium", "styleId": "byzantine",
      "typologyId": "orthodox-church", "tradition": "orthodox",
      "periodId": "byzantine-era", "year": 1050, "seed": 206}),
    ("religious", "spanish-mudejar-church", "Spanish Mudéjar church",
     {"regionId": "castile", "styleId": "mudejar",
      "typologyId": "parish-church", "periodId": "late-middle-ages",
      "year": 1350, "seed": 207}),
    ("religious", "italian-renaissance-church", "Italian Renaissance church",
     {"regionId": "italy", "styleId": "italian-renaissance",
      "typologyId": "basilica", "periodId": "european-renaissance",
      "year": 1500, "seed": 208}),
    ("religious", "european-medieval-monastery", "European medieval monastery",
     {"regionId": "france", "styleId": "cistercian-gothic",
      "typologyId": "monastery", "periodId": "high-middle-ages",
      "year": 1180, "seed": 209}),
    ("gardens", "roman-peristyle", "Roman villa peristyle garden",
     {"typologyId": "roman-peristyle", "regionId": "italy",
      "periodId": "roman-empire", "year": 100, "seed": 501}),
    ("gardens", "medieval-cloister", "Medieval monastic cloister garden",
     {"typologyId": "medieval-cloister", "regionId": "portugal-minho",
      "periodId": "high-middle-ages", "year": 1200, "seed": 502}),
    ("gardens", "islamic-courtyard", "Islamic Iberian courtyard garden",
     {"typologyId": "islamic-courtyard", "regionId": "al-andalus",
      "periodId": "al-andalus", "year": 1100, "seed": 503}),
    ("gardens", "portuguese-renaissance", "Portuguese Renaissance garden",
     {"typologyId": "portuguese-renaissance", "regionId": "portugal-estremadura",
      "periodId": "portuguese-renaissance", "year": 1550, "seed": 504}),
    ("gardens", "portuguese-baroque", "Portuguese Baroque garden",
     {"typologyId": "portuguese-baroque", "regionId": "portugal-estremadura",
      "periodId": "portuguese-baroque", "year": 1740, "seed": 505}),
    ("gardens", "french-formal", "French formal garden",
     {"typologyId": "french-formal", "regionId": "france",
      "periodId": "european-baroque", "year": 1680, "seed": 506}),
    ("gardens", "english-landscape", "English landscape garden",
     {"typologyId": "english-landscape", "regionId": "england",
      "periodId": "european-enlightenment", "year": 1770, "seed": 507}),
    ("gardens", "mediterranean-terraced", "Mediterranean terraced garden",
     {"typologyId": "mediterranean-terraced", "regionId": "castile",
      "periodId": "european-baroque", "year": 1650, "slopeDeg": 12.0,
      "seed": 508}),
    ("gardens", "portuguese-estate", "Historic Portuguese estate garden",
     {"typologyId": "portuguese-estate", "regionId": "portugal-madeira",
      "periodId": "portuguese-baroque", "year": 1780, "seed": 509}),
    ("agriculture", "douro-vineyard", "Historic Douro vineyard landscape",
     {"tradition": "douro", "regionId": "portugal-douro",
      "periodId": "portuguese-baroque", "year": 1800, "slopeDeg": 14.0,
      "season": "autumn", "seed": 601}),
    ("agriculture", "minho-mixed-farming", "Traditional Minho mixed-farming landscape",
     {"tradition": "minho", "regionId": "portugal-minho",
      "periodId": "portuguese-19c", "year": 1850, "season": "summer", "seed": 602}),
    ("agriculture", "tras-os-montes-olive-cereal", "Trás-os-Montes olive/cereal landscape",
     {"tradition": "tras-os-montes", "regionId": "portugal-tras-os-montes",
      "periodId": "portuguese-19c", "year": 1880, "slopeDeg": 10.0,
      "season": "summer", "seed": 603}),
    ("agriculture", "alentejo-montado", "Alentejo cereal/cork oak landscape",
     {"tradition": "alentejo", "regionId": "portugal-alentejo",
      "periodId": "portuguese-19c", "year": 1850, "season": "summer", "seed": 604}),
    ("agriculture", "algarve-orchard", "Algarve Mediterranean orchard",
     {"tradition": "algarve", "regionId": "portugal-algarve",
      "periodId": "portuguese-19c", "year": 1880, "slopeDeg": 6.0,
      "season": "spring", "seed": 605}),
    ("agriculture", "ribatejo-estate", "Historic Ribatejo agricultural estate",
     {"tradition": "ribatejo", "regionId": "portugal-ribatejo",
      "periodId": "portuguese-19c", "year": 1850, "season": "summer", "seed": 606}),
    ("agriculture", "open-field-system", "Medieval northern European open-field system",
     {"tradition": "open-field", "regionId": "england",
      "periodId": "high-middle-ages", "year": 1250, "season": "summer", "seed": 607}),
    ("agriculture", "roman-iberian-estate", "Roman Iberian agricultural estate",
     {"tradition": "roman-estate", "regionId": "portugal",
      "periodId": "roman-empire", "year": 150, "season": "summer", "seed": 608}),
    ("agriculture", "portuguese-farm-complex", "Traditional Portuguese farm complex",
     {"tradition": "portuguese-farm", "regionId": "portugal-minho",
      "periodId": "portuguese-19c", "year": 1850, "season": "summer", "seed": 609}),
]


def utc_now() -> str:
    return dt.datetime.now(dt.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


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
    # Build the isolated assets directory without losing the source-only
    # history database that normal bin/ runs find via ../assets/history.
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
    history_src = ROOT / "assets" / "history"
    history_link = assets / "history"
    if history_src.exists() and not history_link.exists():
        history_link.symlink_to(history_src.resolve())
    if not (assets / "history" / "european_civilizations.vkhistory").exists():
        raise RuntimeError("missing historical database in capture working directory")
    cache_src = ROOT / "bin" / "cache"
    if cache_src.exists() and not (RUN_CWD / "cache").exists():
        shutil.copytree(cache_src, RUN_CWD / "cache")
    pipe_src = ROOT / "bin" / "pipeline_cache.bin"
    if pipe_src.exists() and not (RUN_CWD / "pipeline_cache.bin").exists():
        shutil.copy2(pipe_src, RUN_CWD / "pipeline_cache.bin")


def start_xvfb() -> tuple[subprocess.Popen, str]:
    for num in range(88, 100):
        display = f":{num}"
        if Path(f"/tmp/.X{num}-lock").exists():
            continue
        proc = subprocess.Popen(
            ["Xvfb", display, "-screen", "0", "1280x720x24", "-ac"],
            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        time.sleep(0.6)
        if proc.poll() is None:
            return proc, display
    raise RuntimeError("could not start a private Xvfb display")


def start_xwayland() -> tuple[subprocess.Popen, str, str]:
    """Start a nested Xwayland display on the current Wayland session.

    Xwayland keeps DRI3/Present so the engine selects the real RADV hardware
    device; a plain Xvfb display lacks DRI3 and falls back to llvmpipe.
    """
    xauth = shutil.which("xauth")
    if not xauth:
        raise RuntimeError("xauth is required to start a private Xwayland display")
    for num in range(91, 110):
        display = f":{num}"
        if Path(f"/tmp/.X{num}-lock").exists():
            continue
        auth_file = Path(f"/tmp/opencode/civ-labs-xauth-{num}")
        try:
            auth_file.unlink()
        except FileNotFoundError:
            pass
        subprocess.run([xauth, "-f", str(auth_file), "add", display, ".",
                        "0123456789abcdef0123456789abcdef"],
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                       check=False)
        log_file = open(f"/tmp/opencode/civ-labs-xwayland-{num}.log", "w")
        proc = subprocess.Popen(
            ["Xwayland", display, "-rootless", "-noreset", "-accessx", "-core",
             "-auth", str(auth_file)],
            stdout=log_file, stderr=subprocess.STDOUT)
        time.sleep(1.2)
        if proc.poll() is None and Path(f"/tmp/.X11-unix/X{num}").exists():
            return proc, display, str(auth_file)
        if proc.poll() is None:
            proc.terminate()
    raise RuntimeError("could not start a private Xwayland display")


def write_scenario_scene(out: Path, kind: str, slug: str, title: str,
                         config: dict) -> Path:
    base_path = ROOT / LABS[kind]["scene"]
    doc = json.loads(base_path.read_text())
    doc["metadata"]["name"] = title
    doc["metadata"]["description"] = (
        f"Civilization Labs validation scenario: {title} "
        f"({kind}, deterministic seed {config.get('seed', 1)}).")
    doc["sceneName"] = title
    doc["presentation"]["displayName"] = title
    doc["sceneConfiguration"][LABS[kind]["key"]]["entries"] = [config]
    doc["sceneConfiguration"][LABS[kind]["key"]]["includeGround"] = True
    scenes_dir = out / "scenes"
    scenes_dir.mkdir(parents=True, exist_ok=True)
    scene_path = scenes_dir / f"{kind}__{slug}.vkscene"
    scene_path.write_text(json.dumps(doc, indent=2) + "\n")
    return scene_path


def http_json(url: str, timeout: float = 20.0):
    with urllib.request.urlopen(url, timeout=timeout) as response:
        return json.loads(response.read().decode("utf-8"))


def wait_http_ready(url: str, timeout: float, proc: subprocess.Popen) -> dict:
    deadline = time.time() + timeout
    last = None
    while time.time() < deadline:
        if proc.poll() is not None:
            raise RuntimeError(
                f"agent server exited early with code {proc.returncode}")
        try:
            state = http_json(url + "/state", timeout=5.0)
            return state
        except (urllib.error.URLError, TimeoutError, ConnectionError, OSError) as e:
            last = e
            time.sleep(1.0)
    raise RuntimeError(f"agent server did not become ready: {last}")


def wait_scene_ready(base: str, proc: subprocess.Popen, log_path: Path,
                     log_offset: int, title: str, kind: str,
                     timeout: float, require_camera_view: bool = True,
                     require_builds: int = 1) -> tuple[float, str]:
    deadline = time.time() + timeout
    started = time.monotonic()
    last_error = ""
    while time.time() < deadline:
        if proc.poll() is not None:
            raise RuntimeError(
                f"agent server exited with code {proc.returncode} while loading {title}")
        try:
            state = http_json(base + "/state", timeout=10.0)
            scene = state.get("scene", {})
            if scene.get("contentError"):
                raise RuntimeError(str(scene["contentError"]))
            text = log_path.read_text(errors="replace")[log_offset:]
            gen_count = len(re.findall(r"(?m)^" + re.escape(LABS[kind]["generated"]), text))
            camera_ok = (not require_camera_view) or ("[CivilizationLab] camera view mode=" in text)
            raymarch_ok = "[raymarch] published revision" in text and "surfaceSeen=" in text
            if (scene.get("contentReady") and not scene.get("contentLoading") and
                    scene.get("name") == title and gen_count >= require_builds and
                    camera_ok and raymarch_ok):
                # Give the final render pass / raymarch sample a brief settle.
                time.sleep(1.0)
                return time.monotonic() - started, text
        except (urllib.error.URLError, TimeoutError, ConnectionError, OSError) as e:
            last_error = str(e)
        time.sleep(0.5)
    raise RuntimeError(f"timed out waiting for scene {title} ({last_error})")


def send_command(ws_url: str, command: dict, retries: int = 30) -> dict:
    for attempt in range(retries):
        try:
            ws = agent_client.WebSocket(ws_url)
            response = ws.call(command)
            return response
        except Exception as e:  # noqa: BLE001
            if attempt == retries - 1:
                raise RuntimeError(f"WS command failed: {e}") from e
            time.sleep(0.5)
    raise RuntimeError("WS command unreachable")


def render_frame(base: str, timeout: float) -> tuple[bytes, dict]:
    url = base + "/render?format=png&ui=0"
    started = time.perf_counter()
    with urllib.request.urlopen(url, timeout=timeout) as response:
        data = response.read()
        headers = {
            "width": response.headers.get("X-Render-Width", "?"),
            "height": response.headers.get("X-Render-Height", "?"),
            "mime": response.headers.get("Content-Type", "?"),
        }
    elapsed = time.perf_counter() - started
    if len(data) < 1024:
        raise RuntimeError(f"render too small: {len(data)} bytes")
    return data, {**headers, "seconds": round(elapsed, 3)}


def analyze_log(text: str, kind: str) -> dict:
    error_pattern = re.compile(
        r"Validation Error|validation\((ERROR|error)|VUID-|"
        r"VK_ERROR_DEVICE_LOST|DEVICE_LOST|device lost|Segmentation fault|"
        r"SIGSEGV|terminate called|monitored command dumped core")
    lab_error_pattern = re.compile(
        r"\[(?:ArchitectureLab|ReligiousLab|GardenLab|AgricultureLab)\] "
        r"(?:entry \d+ invalid|generated model rejected|ModelDocument stamp "
        r"failed|missing|has no |requires |failed to load|SDF validation)")
    errors = [line.strip() for line in text.splitlines()
              if error_pattern.search(line)]
    lab_errors = [line.strip() for line in text.splitlines()
                  if lab_error_pattern.search(line)]
    warnings = [line.strip() for line in text.splitlines()
                if re.search(r"validation\(warning\)|Validation Warning", line)]
    generated = [line.strip() for line in text.splitlines()
                 if line.startswith(LABS[kind]["generated"])]
    load_ok = "LocalScene::loadScene Ok!" in text
    return {
        "validationErrors": errors[:20],
        "labErrors": lab_errors[:20],
        "validationWarnings": warnings[:20],
        "validationClean": not errors and not lab_errors,
        "loadOk": load_ok,
        "labGenerationLines": generated,
    }


def collect_environment(out: Path) -> dict:
    """Record host/GPU/driver/Vulkan/build metadata alongside the captures."""
    env_dir = out / "environment"
    env_dir.mkdir(parents=True, exist_ok=True)
    info: dict = {}
    commands = {
        "uname": ["uname", "-a"],
        "gitHead": ["git", "rev-parse", "HEAD"],
        "gitStatus": ["git", "status", "--short"],
        "compiler": ["g++", "--version"],
    }
    texts = {}
    for key, cmd in commands.items():
        try:
            done = subprocess.run(cmd, cwd=str(ROOT), capture_output=True,
                                  text=True, timeout=30, check=False)
            texts[key] = (done.stdout or "") + (done.stderr or "")
        except Exception as e:  # noqa: BLE001
            texts[key] = f"unavailable: {e}"
        (env_dir / f"{key}.txt").write_text(texts[key])
    info["uname"] = texts.get("uname", "").strip()
    info["gitHead"] = texts.get("gitHead", "").strip()
    info["compiler"] = texts.get("compiler", "").strip().splitlines()[0] if texts.get("compiler") else ""
    build_ts = ROOT / "bin" / "build_timestamp.txt"
    info["buildTimestamp"] = (build_ts.read_text().strip()
                              if build_ts.exists() else "unavailable")
    info["appSha256"] = sha256_file(APP) if APP.exists() else "missing"
    try:
        # Headless enumeration avoids the presentation-surface probe that can
        # block on an X display owned by another GPU client.
        clean_env = {k: v for k, v in os.environ.items() if k != "DISPLAY"}
        done = subprocess.run(["vulkaninfo", "--summary"], env=clean_env,
                              capture_output=True, text=True, timeout=45,
                              check=False)
        vulkan_text = (done.stdout or "") + (done.stderr or "")
    except Exception as e:  # noqa: BLE001
        vulkan_text = f"vulkaninfo unavailable: {e}"
    (env_dir / "vulkaninfo-summary.txt").write_text(vulkan_text)
    parsed: dict = {}
    for line in vulkan_text.splitlines():
        if "=" not in line:
            continue
        key, _, value = line.partition("=")
        key = key.strip()
        value = value.strip()
        if key == "deviceName" and "deviceName" not in parsed:
            parsed["deviceName"] = value
        elif key == "driverName" and "driverName" not in parsed:
            parsed["driverName"] = value
        elif key == "driverInfo" and "driverInfo" not in parsed:
            parsed["driverInfo"] = value
        elif key == "apiVersion" and "apiVersion" not in parsed:
            parsed["apiVersion"] = value
        elif key == "driverVersion" and "driverVersion" not in parsed:
            parsed["driverVersion"] = value
    info["vulkan"] = parsed
    (env_dir / "environment.json").write_text(json.dumps(info, indent=2) + "\n")
    return info


def parse_performance(text: str) -> dict:
    perf: dict = {}
    m = re.search(r"LocalScene::loadScene Ok! ([0-9.]+)s", text)
    if m:
        perf["sceneLoadSeconds"] = float(m.group(1))
    bench = [line.strip() for line in text.splitlines()
             if line.startswith("[Bench]") or "shading pipeline=" in line or
                "traversal pipeline=" in line or "shader variant " in line or
                "[frame]" in line]
    perf["benchLines"] = bench[-40:]
    return perf


def parse_device(text: str) -> dict:
    device: dict = {}
    for line in text.splitlines():
        if "Vulkan 1." in line and "VulkanApp" in line:
            device.setdefault("vulkan", line.strip())
        if "createLogicalDevice:" in line:
            device.setdefault("logicalDevice", line.strip())
        if "Loaded device pipeline cache" in line or "Loaded legacy pipeline cache" in line:
            device.setdefault("pipelineCache", line.strip())
        if "Vulkan 1.4 device" in line:
            device.setdefault("deviceLine", line.strip())
    return device


class AgentServer:
    def __init__(self, out: Path, xdisplay: str, port: int,
                 log_name: str, extra_env: dict):
        self.out = out
        self.port = port
        self.base = f"http://127.0.0.1:{port}"
        self.ws_url = f"ws://127.0.0.1:{port}/ws"
        self.log_path = out / "logs" / log_name
        self.log_path.parent.mkdir(parents=True, exist_ok=True)
        self.env = {
            "PATH": os.environ.get("PATH", ""),
            "HOME": os.environ.get("HOME", "/tmp"),
            "DISPLAY": xdisplay,
            **({"XAUTHORITY": os.environ["XAUTHORITY"]}
               if os.environ.get("XAUTHORITY") else {}),
            "VULKAN_GRAPHICS_QUALITY": "maximum",
            "VULKAN_HIDE_UI": "1",
            "VULKAN_HIDE_WINDOW": "1",
            "VULKAN_REMOTE": "off",
            "VULKAN_NO_AUDIO": "1",
            "VULKAN_NO_VIDEO": "1",
            "VULKAN_NO_VEG": "1",
            "VULKAN_NO_TREES": "1",
            "VULKAN_SIM_PAUSED": "1",
            "VULKAN_WINDOW_WIDTH": "1280",
            "VULKAN_WINDOW_HEIGHT": "720",
            "VULKAN_SERVE": "1",
            "VULKAN_SERVE_PORT": str(port),
            **extra_env,
        }
        self.log_handle = None
        self.proc = None

    def start(self, timeout: float) -> dict:
        self.log_handle = open(self.log_path, "w")
        cmd = [str(APP), f"--serve={self.port}", "--headless", "--local"]
        self.proc = subprocess.Popen(
            cmd, cwd=str(RUN_CWD), env=self.env,
            stdout=self.log_handle, stderr=subprocess.STDOUT,
            start_new_session=True)
        state = wait_http_ready(self.base, timeout, self.proc)
        log_text = self.log_path.read_text(errors="replace")
        if "maxNodes=1398101" in log_text or "maxStorageBufferRange=134217728" in log_text:
            raise RuntimeError(
                "software Vulkan device (llvmpipe/lavapipe 128 MiB SSBO range) "
                "was selected; use a DRI3-capable hardware display instead of "
                "a private Xvfb display")
        # Initial empty tab is ready; wait until any startup content load ends.
        deadline = time.time() + timeout
        while time.time() < deadline:
            if self.proc.poll() is not None:
                raise RuntimeError(f"agent server exited during startup code {self.proc.returncode}")
            try:
                state = http_json(self.base + "/state", timeout=5.0)
                scene = state.get("scene", {})
                if scene.get("contentReady") and not scene.get("contentLoading"):
                    return state
            except Exception:  # noqa: BLE001
                pass
            time.sleep(0.5)
        raise RuntimeError("agent server startup scene did not become ready")

    def stop(self) -> int:
        rc = 0
        if self.proc is not None:
            try:
                os.killpg(os.getpgid(self.proc.pid), 15)
            except ProcessLookupError:
                pass
            try:
                rc = self.proc.wait(timeout=20)
            except subprocess.TimeoutExpired:
                try:
                    os.killpg(os.getpgid(self.proc.pid), 9)
                except ProcessLookupError:
                    pass
                rc = self.proc.wait(timeout=5)
        if self.log_handle is not None:
            self.log_handle.close()
        return rc


def load_and_capture(server: AgentServer, title: str, scene_path: Path,
                     kind: str, out: Path, png_path: Path, log_path: Path,
                     timeout: float, require_builds: int = 1,
                     require_camera_view: bool = True,
                     extra_wait_log: str | None = None) -> dict:
    # Make sure no previous content build is active.
    busy_deadline = time.time() + timeout
    while time.time() < busy_deadline:
        try:
            state = http_json(server.base + "/state", timeout=5.0)
            scene = state.get("scene", {})
            if not scene.get("contentLoading") and not scene.get("contentBusy"):
                break
        except Exception:  # noqa: BLE001
            pass
        time.sleep(0.5)
    log_offset = server.log_path.stat().st_size if server.log_path.exists() else 0
    started = time.monotonic()
    response = send_command(server.ws_url, {"cmd": "scene.load", "path": str(scene_path)})
    if not response.get("ok"):
        raise RuntimeError(f"scene.load rejected: {response}")
    load_elapsed, text = wait_scene_ready(
        server.base, server.proc, server.log_path, log_offset, title, kind,
        timeout, require_camera_view=require_camera_view,
        require_builds=require_builds)
    if extra_wait_log:
        deadline = time.time() + timeout
        while extra_wait_log not in text and time.time() < deadline:
            time.sleep(0.5)
            text = server.log_path.read_text(errors="replace")[log_offset:]
        if extra_wait_log not in text:
            raise RuntimeError(f"missing expected log marker: {extra_wait_log}")
    data, render_info = render_frame(server.base, timeout)
    log_path.write_text(text)
    width, height = png_size(data)
    if width != 1280 or height != 720:
        raise RuntimeError(f"unexpected render size {width}x{height}")
    png_path.parent.mkdir(parents=True, exist_ok=True)
    png_path.write_bytes(data)
    checks = analyze_log(text, kind)
    return {
        "returnCode": 0,
        "durationSeconds": round(time.monotonic() - started, 3),
        "loadSeconds": round(load_elapsed, 3),
        "renderSeconds": render_info["seconds"],
        "log": str(log_path.relative_to(ROOT)),
        "serverLog": str(server.log_path.relative_to(ROOT)),
        "logOffset": log_offset,
        "png": str(png_path.relative_to(ROOT)),
        "width": width,
        "height": height,
        "bytes": len(data),
        "sha256": sha256_bytes(data),
        **checks,
        "performance": parse_performance(text),
        "device": {
            **parse_device(server.log_path.read_text(errors="replace")),
            "host": (json.loads((out / "environment" /
                                 "environment.json").read_text())
                     if (out / "environment" / "environment.json").exists()
                     else {}),
        },
    }


def run_captures(out: Path, xdisplay: str, port: int, frames: int,
                 timeout: float, flat_compat: bool, only: set[str],
                 lab_filter: str | None, repeat_check: bool,
                 view_mode: int = 0) -> list[dict]:
    results = []
    env_extra = {"VULKAN_CIVILIZATION_LAB_VIEW": str(view_mode)}
    if flat_compat:
        env_extra["VULKAN_DISABLE_PROCEDURAL_SHADING"] = "1"
        env_extra["VULKAN_DISPLACEMENT"] = "0"
    server = AgentServer(out, xdisplay, port, "capture-server.log", env_extra)
    try:
        print("[capture] starting Maximum agent server ...", flush=True)
        server.start(timeout=max(timeout, 1800.0))
        print(f"[capture] server ready log={server.log_path}", flush=True)
        for kind, slug, title, config in SCENARIOS:
            if lab_filter and kind != lab_filter:
                continue
            if only and slug not in only:
                continue
            print(f"[capture] {kind}::{slug} ...", flush=True)
            scene_path = write_scenario_scene(out, kind, slug, title, config)
            png_path = out / "captures" / kind / f"{slug}.png"
            log_path = out / "logs" / f"{kind}__{slug}.log"
            entry = {
                "id": f"{kind}::{slug}",
                "kind": kind,
                "slug": slug,
                "title": title,
                "recipe": config,
                "seed": config.get("seed"),
                "scene": str(scene_path.relative_to(ROOT)),
                "sceneSha256": sha256_file(scene_path),
                "command": [str(APP), f"--serve={port}", "--headless", "--local"],
                "env": {k: server.env[k] for k in sorted(server.env)},
                "capturedUtc": utc_now(),
                "compatibility": ("VULKAN_DISABLE_PROCEDURAL_SHADING=1"
                                  if flat_compat else None),
            }
            try:
                result = load_and_capture(server, title, scene_path, kind, out,
                                          png_path, log_path, timeout)
                entry.update(result)
                entry["passed"] = bool(
                    entry["validationClean"] and entry["loadOk"] and
                    entry["labGenerationLines"] and
                    entry["width"] == 1280 and entry["height"] == 720)
            except Exception as e:  # noqa: BLE001
                entry["passed"] = False
                entry["error"] = str(e)
                try:
                    seg = server.log_path.read_text(errors="replace")
                    log_path.write_text(seg)
                    entry["log"] = str(log_path.relative_to(ROOT))
                    checks = analyze_log(seg, kind)
                    entry.update(checks)
                except Exception:  # noqa: BLE001
                    pass
            results.append(entry)
            status = "PASS" if entry["passed"] else "FAIL"
            print(f"[capture] {kind}::{slug} {status} "
                  f"{entry.get('width', '?')}x{entry.get('height', '?')} "
                  f"{entry.get('durationSeconds', 0):.1f}s"
                  + (f" error={entry.get('error')}" if entry.get("error") else ""),
                  flush=True)
            manifest = {
                "format": "civilization-labs-validation-manifest",
                "version": 1,
                "updatedUtc": utc_now(),
                "quality": "maximum",
                "resolution": "1280x720",
                "compatibility": ("VULKAN_DISABLE_PROCEDURAL_SHADING=1"
                                  if flat_compat else None),
                "scenarios": results,
            }
            (out / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
        # Optional same-seed repeat capture for reproducibility evidence.
        if repeat_check and results and results[0].get("passed"):
            first = results[0]
            kind, slug, title = first["kind"], first["slug"], first["title"]
            scene_path = out / "scenes" / f"{kind}__{slug}.vkscene"
            repeat_png = out / "captures" / kind / f"{slug}-repeat.png"
            repeat_log = out / "logs" / f"{kind}__{slug}-repeat.log"
            try:
                repeat = load_and_capture(
                    server, title, scene_path, kind, out, repeat_png,
                    repeat_log, timeout)
                identical = repeat["sha256"] == first["sha256"]
                repeat_entry = {
                    "kind": kind, "slug": slug, "firstSha256": first["sha256"],
                    "repeatSha256": repeat["sha256"], "identical": identical,
                    "png": repeat["png"], "log": repeat["log"],
                    "width": repeat["width"], "height": repeat["height"],
                    "bytes": repeat["bytes"],
                    "validationClean": repeat["validationClean"],
                }
                man_path = out / "manifest.json"
                manifest = json.loads(man_path.read_text())
                manifest["reproducibility"] = repeat_entry
                man_path.write_text(json.dumps(manifest, indent=2) + "\n")
                print(f"[capture] repeat {kind}::{slug} identical={identical}",
                      flush=True)
            except Exception as e:  # noqa: BLE001
                print(f"[capture] repeat check failed: {e}", flush=True)
    finally:
        server.stop()
    return results


def run_live_tests(out: Path, xdisplay: str, port: int, timeout: float,
                   flat_compat: bool) -> list[dict]:
    results = []
    env_extra = {
        "VULKAN_CIVILIZATION_LAB_VIEW": "1",
        "VULKAN_CIVILIZATION_LAB_AUTOTEST_SEED": "777",
        "VULKAN_CIVILIZATION_LAB_AUTOTEST_COMPARE": "1",
    }
    if flat_compat:
        env_extra["VULKAN_DISABLE_PROCEDURAL_SHADING"] = "1"
        env_extra["VULKAN_DISPLACEMENT"] = "0"
    server = AgentServer(out, xdisplay, port + 1, "live-server.log", env_extra)
    titles = {}
    live_scenes = {}
    for k in ("architecture", "religious", "gardens", "agriculture"):
        doc = json.loads((ROOT / LABS[k]["scene"]).read_text())
        key = LABS[k]["key"]
        entries = doc.get("sceneConfiguration", {}).get(key, {}).get("entries", [])
        if entries:
            doc["sceneConfiguration"][key]["entries"] = entries[:1]
        title = f"Live {k.capitalize()} Lab"
        doc.setdefault("metadata", {})["name"] = title
        doc["sceneName"] = title
        doc.setdefault("presentation", {})["displayName"] = title
        scenes_dir = out / "scenes"
        scenes_dir.mkdir(parents=True, exist_ok=True)
        live_path = scenes_dir / f"live__{k}.vkscene"
        live_path.write_text(json.dumps(doc, indent=2) + "\n")
        titles[k] = title
        live_scenes[k] = live_path
    try:
        print("[live] starting Maximum agent server ...", flush=True)
        server.start(timeout=max(timeout, 1800.0))
        for kind in ("architecture", "religious", "gardens", "agriculture"):
            slug = f"live-regeneration-{kind}"
            print(f"[live] {kind} ...", flush=True)
            scene_path = live_scenes[kind]
            title = titles[kind]
            png_path = out / "captures" / kind / f"{slug}.png"
            log_path = out / "logs" / f"{slug}.log"
            entry = {
                "id": f"{kind}::{slug}",
                "kind": kind,
                "slug": slug,
                "title": f"Live widget/controller regeneration ({kind})",
                "scene": str(live_scenes[kind].relative_to(ROOT)),
                "command": [str(APP), f"--serve={port+1}", "--headless", "--local"],
                "env": {k: server.env[k] for k in sorted(server.env)},
                "capturedUtc": utc_now(),
                "compatibility": ("VULKAN_DISABLE_PROCEDURAL_SHADING=1"
                                  if flat_compat else None),
            }
            try:
                result = load_and_capture(
                    server, title, scene_path, kind, out, png_path, log_path,
                    timeout, require_builds=2,
                    require_camera_view=True,
                    extra_wait_log="[CivilizationLab] recipe synchronized kind=")
                entry.update(result)
                text = log_path.read_text(errors="replace")
                generations = len(entry.get("labGenerationLines", []))
                entry.update({
                    "configApplied": "[CivilizationLab] configured kind=" in text,
                    "autotestEditApplied": "[CivilizationLab] autotest edit kind=" in text,
                    "recipeSynchronized": "[CivilizationLab] recipe synchronized kind=" in text,
                    "generationBuilds": generations,
                    "loadOk": "LocalScene::loadScene Ok!" in text,
                })
                entry["passed"] = bool(
                    entry["validationClean"] and entry["configApplied"] and
                    entry["autotestEditApplied"] and entry["recipeSynchronized"] and
                    generations >= 2 and entry["width"] == 1280 and
                    entry["height"] == 720)
            except Exception as e:  # noqa: BLE001
                entry["passed"] = False
                entry["error"] = str(e)
                try:
                    seg = server.log_path.read_text(errors="replace")
                    log_path.write_text(seg)
                    entry["log"] = str(log_path.relative_to(ROOT))
                    checks = analyze_log(seg, kind)
                    entry.update(checks)
                    entry["generationBuilds"] = len(checks["labGenerationLines"])
                except Exception:  # noqa: BLE001
                    pass
            results.append(entry)
            print(f"[live] {kind} {'PASS' if entry['passed'] else 'FAIL'} "
                  f"builds={entry.get('generationBuilds', 0)} "
                  f"{entry.get('durationSeconds', 0):.1f}s"
                  + (f" error={entry.get('error')}" if entry.get("error") else ""),
                  flush=True)
    finally:
        server.stop()
    env_path = out / "environment" / "environment.json"
    live_manifest = {
        "format": "civilization-labs-validation-manifest",
        "version": 1,
        "updatedUtc": utc_now(),
        "quality": "maximum",
        "resolution": "1280x720",
        "compatibility": ("VULKAN_DISABLE_PROCEDURAL_SHADING=1"
                          if flat_compat else None),
        "scenarios": results,
    }
    if env_path.exists():
        live_manifest["environment"] = json.loads(env_path.read_text())
    (out / "manifest-live.json").write_text(json.dumps(live_manifest,
                                                        indent=2) + "\n")
    return results


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--out", default=str(DEFAULT_OUT))
    parser.add_argument("--lab", choices=sorted(LABS))
    parser.add_argument("--only", default="")
    parser.add_argument("--frames", type=int, default=2)
    parser.add_argument("--timeout", type=float, default=600.0)
    parser.add_argument("--live", action="store_true")
    parser.add_argument("--skip-captures", action="store_true")
    parser.add_argument("--fresh-cwd", action="store_true")
    parser.add_argument("--flat-shading-compat", action="store_true")
    parser.add_argument("--no-repeat-check", action="store_true")
    parser.add_argument("--view", type=int, default=0, choices=[0, 1, 2, 3])
    parser.add_argument("--display", default=None)
    parser.add_argument("--xvfb", action="store_true")
    args = parser.parse_args()
    if not APP.exists():
        raise SystemExit(f"FAIL: missing {APP}; run make -j8 debug first")
    out = Path(args.out)
    if not out.is_absolute():
        out = ROOT / out
    out.mkdir(parents=True, exist_ok=True)
    environment = collect_environment(out)
    print(f"[capture] host={environment.get('uname', '?')}", flush=True)
    print(f"[capture] vulkan={environment.get('vulkan', {})}", flush=True)
    prepare_run_cwd(args.fresh_cwd)
    only = {s for s in args.only.split(",") if s}
    xvfb = None
    xwayland = None
    try:
        if args.display:
            xdisplay = args.display
        elif args.xvfb:
            xvfb, xdisplay = start_xvfb()
        else:
            xwayland, xdisplay, xauth_file = start_xwayland()
            os.environ["XAUTHORITY"] = xauth_file
        results = []
        if not args.skip_captures:
            results = run_captures(
                out, xdisplay, 8131, args.frames, args.timeout,
                args.flat_shading_compat, only, args.lab,
                not args.no_repeat_check and not only and not args.lab,
                args.view)
        live_results = []
        if args.live:
            print("[live] running live regeneration tests ...", flush=True)
            live_results = run_live_tests(out, xdisplay, 8131, args.timeout,
                                          args.flat_shading_compat)
        manifest_path = out / "manifest.json"
        if manifest_path.exists():
            manifest = json.loads(manifest_path.read_text())
            manifest.update({
                "app": str(APP),
                "appSha256": sha256_file(APP),
                "gitHead": subprocess.check_output(
                    ["git", "rev-parse", "HEAD"], cwd=str(ROOT),
                    text=True).strip(),
                "createdUtc": manifest.get("createdUtc", utc_now()),
                "environment": environment,
                "compatibility": ("VULKAN_DISABLE_PROCEDURAL_SHADING=1 "
                                  "VULKAN_DISPLACEMENT=0"
                                  if args.flat_shading_compat else None),
            })
            if live_results:
                manifest["liveRegeneration"] = live_results
            manifest_path.write_text(json.dumps(manifest, indent=2) + "\n")
            if not args.only and not args.lab:
                for kind in LABS:
                    subset = [e for e in manifest["scenarios"] if e["kind"] == kind]
                    if subset:
                        (out / f"manifest-{kind}.json").write_text(json.dumps({
                            "format": "civilization-labs-validation-manifest",
                            "version": 1, "kind": kind, "quality": "maximum",
                            "resolution": "1280x720",
                            "compatibility": manifest.get("compatibility"),
                            "scenarios": subset,
                        }, indent=2) + "\n")
        all_results = results + live_results
        failed = [e for e in all_results if not e["passed"]]
        print(f"[capture] total={len(all_results)} "
              f"passed={len(all_results)-len(failed)} failed={len(failed)}")
        return 0 if not failed else 1
    finally:
        for proc in (xvfb, xwayland):
            if proc is not None:
                proc.terminate()
                try:
                    proc.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    proc.kill()


if __name__ == "__main__":
    raise SystemExit(main())
