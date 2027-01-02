#!/usr/bin/env python3
"""Maximum-quality runtime validation for TASK A1 building-program contract.

Captures selected existing Civilization Lab scenarios (Architecture, Religious,
Gardens, Agriculture regressions) with the existing capture infrastructure,
compares them with the archived TASK 01 baseline captures (when present),
renders a `roundedBox` `.vkmodel` through the real SceneDocumentScene flat
model path, and writes a manifest plus baseline/new side-by-side comparison
images under `logs/historical-city-task02/runtime/`.
"""
from __future__ import annotations

import argparse
import json
import os
import re
import sys
import time
from pathlib import Path

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
import capture_civilization_labs as ccl  # noqa: E402

DEFAULT_OUT = ccl.ROOT / "logs" / "historical-city-task02" / "runtime"
ARCHIVE = Path("/home/hdlrocha/vulkan-engine/logs/civilization-labs-validation")
SELECTED = [
    ("architecture", "minho-rural-house",
     {"regionId": "portugal-minho", "styleId": "portuguese-vernacular",
      "typologyId": "casa-de-sobrado", "periodId": "portuguese-19c", "seed": 101}),
    ("architecture", "madeira-traditional-house",
     {"regionId": "portugal-madeira", "styleId": "portuguese-vernacular",
      "typologyId": "palheiro", "periodId": "portuguese-19c", "seed": 105}),
    ("religious", "portuguese-romanesque-church",
     {"regionId": "portugal-minho", "styleId": "portuguese-romanesque",
      "typologyId": "parish-church", "periodId": "portuguese-romanesque",
      "year": 1150, "seed": 201}),
    ("religious", "portuguese-gothic-church",
     {"regionId": "portugal-beira", "styleId": "portuguese-gothic",
      "typologyId": "parish-church", "periodId": "portuguese-gothic",
      "year": 1350, "seed": 202}),
    ("gardens", "islamic-courtyard",
     {"typologyId": "islamic-courtyard", "regionId": "al-andalus",
      "periodId": "al-andalus", "year": 1100, "seed": 503}),
    ("gardens", "portuguese-baroque",
     {"typologyId": "portuguese-baroque", "regionId": "portugal-estremadura",
      "periodId": "portuguese-baroque", "year": 1740, "seed": 505}),
    ("agriculture", "minho-mixed-farming",
     {"tradition": "minho", "regionId": "portugal-minho",
      "periodId": "portuguese-19c", "year": 1850, "season": "summer", "seed": 602}),
    ("agriculture", "douro-vineyard",
     {"tradition": "douro", "regionId": "portugal-douro",
      "periodId": "portuguese-baroque", "year": 1800, "slopeDeg": 14.0,
      "season": "autumn", "seed": 601}),
]


def analyze_text(text: str) -> dict:
    error_pattern = re.compile(
        r"Validation Error|validation\((ERROR|error)|VUID-|"
        r"VK_ERROR_DEVICE_LOST|DEVICE_LOST|device lost|Segmentation fault|"
        r"SIGSEGV|terminate called|monitored command dumped core")
    errors = [line.strip() for line in text.splitlines()
              if error_pattern.search(line)]
    warnings = [line.strip() for line in text.splitlines()
                if re.search(r"validation\(warning\)|Validation Warning", line)]
    return {
        "validationErrors": errors[:20],
        "validationWarnings": warnings[:20],
        "validationClean": not errors,
        "loadOk": "LocalScene::loadScene Ok!" in text,
        "raymarchPublished": "[raymarch] published revision" in text,
    }


def wait_custom_ready(server, log_offset: int, title: str,
                      timeout: float) -> tuple[float, str]:
    deadline = time.time() + timeout
    started = time.monotonic()
    while time.time() < deadline:
        if server.proc.poll() is not None:
            raise RuntimeError(
                f"agent server exited with code {server.proc.returncode} while loading {title}")
        try:
            state = ccl.http_json(server.base + "/state", timeout=10.0)
            scene = state.get("scene", {})
            if scene.get("contentError"):
                raise RuntimeError(str(scene["contentError"]))
            text = server.log_path.read_text(errors="replace")[log_offset:]
            if (scene.get("contentReady") and not scene.get("contentLoading") and
                    scene.get("name") == title and
                    "LocalScene::loadScene Ok!" in text and
                    "[raymarch] published revision" in text and
                    "surfaceSeen=" in text):
                time.sleep(1.0)
                return time.monotonic() - started, text
        except (ccl.urllib.error.URLError, TimeoutError, ConnectionError, OSError):
            pass
        time.sleep(0.5)
    raise RuntimeError(f"timed out waiting for scene {title}")


def write_roundedbox_scene(out: Path) -> tuple[Path, Path]:
    scenes = out / "scenes"
    scenes.mkdir(parents=True, exist_ok=True)
    model = {
        "format": "vulkan-model",
        "version": 1,
        "metadata": {
            "name": "RoundedBox Contract Test",
            "description": "TASK A1 roundedBox .vkmodel runtime validation scene.",
            "engineVersion": "0.1.0",
            "createdUtc": "2026-01-02T00:00:00Z",
        },
        "comments": ["Rounded box on a stone plinth."],
        "modelType": "roundedbox-contract",
        "dimensions": {"width": 4, "height": 3, "depth": 4},
        "bounds": {
            "rootOffset": [-4, -4, -4],
            "rootLength": 8,
            "simplifier": 0.05,
            "defaultPainterScale": 1.0,
            "defaultTile": 0.2,
        },
        "materials": {
            "stone": {"base": 0, "hsv": [0.09, 0.18, 0.55], "procedural": True},
            "paving": {"base": 58, "hsv": [0.09, 0.25, 0.48], "procedural": True},
        },
        "operations": [
            {"op": "add", "material": "paving", "tile": 0.35, "simplifier": 0.05,
             "group": "plinth", "comment": "ground plinth",
             "shape": {"type": "box", "center": [0.0, -0.15, 0.0],
                       "half": [3.0, 0.15, 3.0]}},
            {"op": "add", "material": "stone", "tile": 0.2, "simplifier": 0.05,
             "group": "rounded", "comment": "rounded block",
             "shape": {"type": "roundedBox", "center": [0.0, 1.0, 0.0],
                       "half": [1.0, 1.0, 1.0], "radius": 0.25}},
        ],
        "impostor": {
            "seed": 7, "height": 2.3, "handoffDistance": 60.0,
            "solids": [{"type": "box", "center": [0.0, 1.0, 0.0],
                        "half": [1.0, 1.0, 1.0], "color": [0.6, 0.55, 0.5]}],
        },
    }
    model_path = scenes / "roundedbox-contract.vkmodel"
    model_path.write_text(json.dumps(model, indent=2) + "\n")
    doc = json.loads((ccl.ROOT / "assets/scenes/empty.vkscene").read_text())
    # SceneType "empty" bypasses SceneDocumentScene (no content builder), so
    # use the generic non-empty "test" type with modelPrograms enabled; the
    # document's camera/sceneKind/model list still drive SceneDocumentScene.
    doc["sceneType"] = "test"
    doc["metadata"]["name"] = "RoundedBox Contract"
    doc["metadata"]["description"] = "TASK A1 roundedBox .vkmodel runtime validation."
    doc["sceneName"] = "RoundedBox Contract"
    doc["presentation"]["displayName"] = "RoundedBox Contract"
    doc["camera"] = {
        "valid": True, "position": [0.0, 3.2, 7.5], "yawDeg": 0.0,
        "pitchDeg": -14.0, "rollDeg": 0.0, "farPlane": 1024,
    }
    doc["sceneConfiguration"] = {
        "sceneKind": "roundedbox-contract",
        "painterScale": 1.0,
        "modelPrograms": True,
        "rootHalfExtent": 8.0,
        "rootMinY": -4.0,
        "models": [{"file": str(model_path.resolve()), "layer": "Opaque"}],
    }
    scene_path = scenes / "roundedbox-contract.vkscene"
    scene_path.write_text(json.dumps(doc, indent=2) + "\n")
    return scene_path, model_path


def compare_with_archive(out: Path, kind: str, slug: str,
                         new_png: Path) -> dict | None:
    base = ARCHIVE / "captures" / kind / f"{slug}.png"
    if not base.exists():
        return None
    base_img = Image.open(base).convert("RGB")
    new_img = Image.open(new_png).convert("RGB")
    if base_img.size != new_img.size:
        return {"baseline": str(base), "sizeMismatch": True}
    import numpy as np
    a = np.asarray(base_img, dtype=np.int16)
    b = np.asarray(new_img, dtype=np.int16)
    diff = np.abs(a - b)
    changed = float((diff.max(axis=2) > 2).mean())
    comp_dir = out / "comparisons"
    comp_dir.mkdir(parents=True, exist_ok=True)
    comp_path = comp_dir / f"{kind}__{slug}-baseline-vs-new.png"
    side = Image.new("RGB", (base_img.width * 2, base_img.height))
    side.paste(base_img, (0, 0))
    side.paste(new_img, (base_img.width, 0))
    side.save(comp_path)
    return {
        "baseline": str(base),
        "baselineSha256": ccl.sha256_file(base),
        "comparisonPng": str(comp_path.relative_to(ccl.ROOT)),
        "meanAbsRgbDiff": float(diff.mean()),
        "maxChannelDiff": int(diff.max()),
        "changedPixelFractionGt2": changed,
        "size": list(base_img.size),
    }


def capture_custom(server, out: Path, title: str, scene_path: Path,
                   kind: str, slug: str, timeout: float) -> dict:
    busy_deadline = time.time() + timeout
    while time.time() < busy_deadline:
        try:
            state = ccl.http_json(server.base + "/state", timeout=5.0)
            scene = state.get("scene", {})
            if not scene.get("contentLoading") and not scene.get("contentBusy"):
                break
        except Exception:  # noqa: BLE001
            pass
        time.sleep(0.5)
    log_offset = server.log_path.stat().st_size if server.log_path.exists() else 0
    started = time.monotonic()
    response = ccl.send_command(server.ws_url,
                                {"cmd": "scene.load", "path": str(scene_path)})
    if not response.get("ok"):
        raise RuntimeError(f"scene.load rejected: {response}")
    load_elapsed, text = wait_custom_ready(server, log_offset, title, timeout)
    data, render_info = ccl.render_frame(server.base, timeout)
    log_path = out / "logs" / f"{kind}__{slug}.log"
    log_path.parent.mkdir(parents=True, exist_ok=True)
    log_path.write_text(text)
    width, height = ccl.png_size(data)
    png_path = out / "captures" / kind / f"{slug}.png"
    png_path.parent.mkdir(parents=True, exist_ok=True)
    png_path.write_bytes(data)
    checks = analyze_text(text)
    return {
        "returnCode": 0,
        "durationSeconds": round(time.monotonic() - started, 3),
        "loadSeconds": round(load_elapsed, 3),
        "renderSeconds": render_info["seconds"],
        "log": str(log_path.relative_to(ccl.ROOT)),
        "png": str(png_path.relative_to(ccl.ROOT)),
        "width": width, "height": height, "bytes": len(data),
        "sha256": ccl.sha256_bytes(data),
        **checks,
        "performance": ccl.parse_performance(text),
    }


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--out", default=str(DEFAULT_OUT))
    parser.add_argument("--timeout", type=float, default=900.0)
    parser.add_argument("--only", default="",
                        help="comma-separated kind::slug subset for lab scenarios")
    parser.add_argument("--skip-roundedbox", action="store_true")
    args = parser.parse_args()
    if not ccl.APP.exists():
        raise SystemExit(f"FAIL: missing {ccl.APP}; run make -j8 debug first")
    out = Path(args.out)
    if not out.is_absolute():
        out = ccl.ROOT / out
    out.mkdir(parents=True, exist_ok=True)
    env = ccl.collect_environment(out)
    # Isolate the runtime working directory from other tasks sharing the
    # default civ-labs-cwd path (stale history symlinks can otherwise race).
    ccl.RUN_CWD = Path("/tmp/opencode/historical-city-task02-cwd")
    ccl.prepare_run_cwd(True)
    only = {x for x in args.only.split(",") if x}
    xwayland = None
    results = []
    rounded = None
    try:
        xwayland, xdisplay, xauth = ccl.start_xwayland()
        os.environ["XAUTHORITY"] = xauth
        env_extra = {
            "VULKAN_CIVILIZATION_LAB_VIEW": "0",
            "VULKAN_DISABLE_PROCEDURAL_SHADING": "1",
            "VULKAN_DISPLACEMENT": "0",
        }
        server = ccl.AgentServer(out, xdisplay, 8137, "capture-server.log", env_extra)
        try:
            print("[building-capture] starting Maximum agent server ...", flush=True)
            server.start(timeout=max(args.timeout, 1800.0))
            for kind, slug, config in SELECTED:
                if only and f"{kind}::{slug}" not in only:
                    continue
                title = f"{kind} {slug}"
                scene_path = ccl.write_scenario_scene(out, kind, slug, title, config)
                png_path = out / "captures" / kind / f"{slug}.png"
                log_path = out / "logs" / f"{kind}__{slug}.log"
                print(f"[building-capture] {kind}::{slug} ...", flush=True)
                entry = {
                    "id": f"{kind}::{slug}", "kind": kind, "slug": slug,
                    "title": title, "recipe": config, "seed": config.get("seed"),
                    "scene": str(scene_path.relative_to(ccl.ROOT)),
                    "command": [str(ccl.APP), "--serve=8137", "--headless", "--local"],
                    "env": {k: server.env[k] for k in sorted(server.env)},
                    "capturedUtc": ccl.utc_now(),
                    "compatibility": "VULKAN_DISABLE_PROCEDURAL_SHADING=1 VULKAN_DISPLACEMENT=0",
                }
                try:
                    result = ccl.load_and_capture(
                        server, title, scene_path, kind, out, png_path, log_path,
                        args.timeout)
                    entry.update(result)
                    entry["passed"] = bool(
                        entry["validationClean"] and entry["loadOk"] and
                        entry["labGenerationLines"] and
                        entry["width"] == 1280 and entry["height"] == 720)
                    comparison = compare_with_archive(out, kind, slug, png_path)
                    if comparison:
                        entry["baselineComparison"] = comparison
                except Exception as e:  # noqa: BLE001
                    entry["passed"] = False
                    entry["error"] = str(e)
                    try:
                        seg = server.log_path.read_text(errors="replace")
                        log_path.write_text(seg)
                        entry.update(ccl.analyze_log(seg, kind))
                    except Exception:  # noqa: BLE001
                        pass
                results.append(entry)
                print(f"[building-capture] {kind}::{slug} "
                      f"{'PASS' if entry['passed'] else 'FAIL'} "
                      f"{entry.get('durationSeconds', 0):.1f}s"
                      + (f" error={entry.get('error')}" if entry.get("error") else ""),
                      flush=True)

            if not args.skip_roundedbox:
                scene_path, model_path = write_roundedbox_scene(out)
                print("[building-capture] roundedBox .vkmodel runtime ...", flush=True)
                try:
                    rounded = capture_custom(
                        server, out, "RoundedBox Contract", scene_path,
                        "contract-model", "roundedbox-contract", args.timeout)
                    rounded.update({
                        "scene": str(scene_path.relative_to(ccl.ROOT)),
                        "model": str(model_path.relative_to(ccl.ROOT)),
                        "modelSha256": ccl.sha256_file(model_path),
                        "sceneSha256": ccl.sha256_file(scene_path),
                        "passed": bool(rounded["validationClean"] and
                                       rounded["loadOk"] and
                                       rounded["raymarchPublished"] and
                                       rounded["width"] == 1280 and
                                       rounded["height"] == 720),
                    })
                except Exception as e:  # noqa: BLE001
                    rounded = {"passed": False, "error": str(e)}
                    try:
                        seg = server.log_path.read_text(errors="replace")
                        # Keep only the tail after the last successful lab load.
                        marker = seg.rfind("LocalScene::loadScene()")
                        if marker >= 0:
                            seg = seg[marker:]
                        (out / "logs" / "contract-model__roundedbox-contract.log").write_text(seg)
                        rounded.update(analyze_text(seg))
                    except Exception:  # noqa: BLE001
                        pass
                print(f"[building-capture] roundedBox "
                      f"{'PASS' if rounded.get('passed') else 'FAIL'} "
                      f"{rounded.get('durationSeconds', 0):.1f}s"
                      + (f" error={rounded.get('error')}" if rounded.get("error") else ""),
                      flush=True)
        finally:
            server.stop()
    finally:
        if xwayland is not None:
            xwayland.terminate()
            try:
                xwayland.wait(timeout=5)
            except Exception:  # noqa: BLE001
                xwayland.kill()
    manifest = {
        "format": "historical-building-contract-runtime-manifest",
        "version": 1,
        "quality": "maximum",
        "resolution": "1280x720",
        "compatibility": "VULKAN_DISABLE_PROCEDURAL_SHADING=1 VULKAN_DISPLACEMENT=0",
        "environment": env,
        "scenarios": results,
        "roundedBoxModel": rounded,
    }
    (out / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    all_ok = all(e.get("passed") for e in results) and (
        args.skip_roundedbox or (rounded and rounded.get("passed")))
    print(f"[building-capture] scenarios={len(results)} "
          f"allPassed={all_ok}", flush=True)
    return 0 if all_ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
