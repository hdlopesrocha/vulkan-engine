#!/usr/bin/env python3
"""Maximum-quality runtime validation for TASK A2 building placement.

Builds a small controlled placement scene with two spatial root groups:
RootResidential (two real residential buildings in one root) and RootReligious
(two real religious buildings in one root). The scene is loaded through the
production `bin/app --serve --headless --local` agent server with Maximum
graphics quality (`VULKAN_GRAPHICS_QUALITY=maximum`, 1280x720), rendered from
wide/root-close/rotated views and accompanied by a diagnostic manifest that
records root membership, world bounds, octree root configuration, node counts
and measured memory. No city scene, streaming or renderer redesign is used.
"""
from __future__ import annotations

import argparse
import json
import math
import os
import re
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import capture_civilization_labs as ccl  # noqa: E402

DEFAULT_OUT = ccl.ROOT / "logs" / "historical-city-task03" / "runtime"


def make_scene_document(out: Path) -> dict:
    doc = json.loads((ccl.ROOT / "assets/scenes/empty.vkscene").read_text())
    doc["sceneType"] = "test"
    doc["metadata"]["name"] = "Building Placement A2"
    doc["metadata"]["description"] = (
        "TASK A2 controlled multi-root building placement runtime scene: "
        "two residential buildings in RootResidential, two religious buildings "
        "in RootReligious, distinct positions and yaw orientations.")
    doc["sceneName"] = "Building Placement A2"
    doc["presentation"]["displayName"] = "Building Placement A2"
    doc["presentation"]["editable"] = True
    doc["presentation"]["globalForest"] = False
    doc["presentation"]["sceneForest"] = False
    doc["camera"] = {
        "valid": True,
        "position": [42.0, 32.0, 46.0],
        "yawDeg": 180.0,
        "pitchDeg": -25.0,
        "rollDeg": 0.0,
        "farPlane": 4096,
    }
    doc["sceneConfiguration"] = {
        "sceneKind": "building-placement",
        "painterScale": 1.0,
        "buildingPlacement": {
            "rootGroups": [
                {
                    "rootId": "root-residential",
                    "layer": "RootResidential",
                    "buildings": [
                        {
                            "siteId": "minho-house",
                            "position": [-16.0, 0.0, 0.0],
                            "yawDeg": 15.0,
                            "request": {
                                "typologyId": "house",
                                "styleId": "portuguese-vernacular",
                                "regionId": "portugal-minho",
                                "periodId": "portuguese-19c",
                                "seed": 101,
                            },
                        },
                        {
                            "siteId": "alentejo-house",
                            "position": [9.0, 0.0, 5.0],
                            "yawDeg": 105.0,
                            "request": {
                                "typologyId": "monte",
                                "styleId": "portuguese-vernacular",
                                "regionId": "portugal-alentejo",
                                "periodId": "portuguese-19c",
                                "seed": 103,
                            },
                        },
                    ],
                },
                {
                    "rootId": "root-religious",
                    "layer": "RootReligious",
                    "buildings": [
                        {
                            "siteId": "romanesque-chapel",
                            "position": [-16.0, 0.0, 48.0],
                            "yawDeg": -25.0,
                            "request": {
                                "typologyId": "rural-chapel",
                                "styleId": "portuguese-romanesque",
                                "regionId": "portugal-minho",
                                "periodId": "portuguese-romanesque",
                                "year": 1150,
                                "seed": 201,
                            },
                        },
                        {
                            "siteId": "gothic-chapel",
                            "position": [12.0, 0.0, 54.0],
                            "yawDeg": 70.0,
                            "request": {
                                "typologyId": "rural-chapel",
                                "styleId": "portuguese-gothic",
                                "regionId": "portugal-beira",
                                "periodId": "portuguese-gothic",
                                "year": 1350,
                                "seed": 202,
                            },
                        },
                    ],
                },
            ]
        },
    }
    doc["dynamicLayers"] = [
        {
            "name": "RootResidential",
            "renderer": "solid",
            "role": "building-placement",
            "enabled": True,
        },
        {
            "name": "RootReligious",
            "renderer": "solid",
            "role": "building-placement",
            "enabled": True,
        },
    ]
    doc["objects"] = []
    doc["assets"] = []
    doc["requiredFeatures"] = ["scene-document-v1"]
    return doc


def write_scene(out: Path) -> Path:
    scenes = out / "scenes"
    scenes.mkdir(parents=True, exist_ok=True)
    doc = make_scene_document(out)
    path = scenes / "building-placement.vkscene"
    path.write_text(json.dumps(doc, indent=2) + "\n")
    return path


def extract_manifest(text: str) -> dict:
    marker = "[BuildingPlacementScene] manifest="
    index = text.rfind(marker)
    if index < 0:
        raise RuntimeError("missing [BuildingPlacementScene] manifest line")
    payload = text[index + len(marker):]
    try:
        value, _ = json.JSONDecoder().raw_decode(payload.lstrip())
        return value
    except json.JSONDecodeError as exc:
        raise RuntimeError(f"invalid placement manifest JSON: {exc}") from exc


def wait_ready(server, log_offset: int, title: str,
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
                    "surfaceSeen=" in text and
                    "[BuildingPlacementScene] manifest=" in text):
                time.sleep(1.0)
                return time.monotonic() - started, text
        except (ccl.urllib.error.URLError, TimeoutError, ConnectionError, OSError):
            pass
        time.sleep(0.5)
    raise RuntimeError(f"timed out waiting for scene {title}")


def render_view(base: str, timeout: float, position, target, fov: float = 55.0,
                width: int = 1280, height: int = 720) -> tuple[bytes, dict]:
    def fmt(v):
        return ",".join(f"{float(x):.4f}" for x in v)
    url = (f"{base}/render?format=png&ui=0&width={width}&height={height}"
           f"&pos={fmt(position)}&target={fmt(target)}&fov={fov:.2f}")
    started = time.perf_counter()
    with ccl.urllib.request.urlopen(url, timeout=timeout) as response:
        data = response.read()
        headers = {
            "width": response.headers.get("X-Render-Width", "?"),
            "height": response.headers.get("X-Render-Height", "?"),
            "mime": response.headers.get("Content-Type", "?"),
        }
    if len(data) < 1024:
        raise RuntimeError("render too small")
    return data, {**headers, "seconds": round(time.perf_counter() - started, 3)}


def analyze_text(text: str) -> dict:
    error_pattern = re.compile(
        r"Validation Error|validation\((ERROR|error)|VUID-|"
        r"VK_ERROR_DEVICE_LOST|DEVICE_LOST|device lost|Segmentation fault|"
        r"SIGSEGV|terminate called|monitored command dumped core|"
        r"\[BuildingPlacementScene\] .*failed|\[BuildingPlacementScene\] .*invalid")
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


def bounds_center_size(bounds_min, bounds_max):
    lo = [float(x) for x in bounds_min]
    hi = [float(x) for x in bounds_max]
    return ([0.5 * (lo[i] + hi[i]) for i in range(3)],
            [max(1.0, hi[i] - lo[i]) for i in range(3)])


def camera_for_bounds(bounds_min, bounds_max, azimuth_deg: float = 45.0,
                      elevation: float = 0.55, margin: float = 1.55):
    center, size = bounds_center_size(bounds_min, bounds_max)
    radius = max(size[0], size[1], size[2]) * 0.5
    distance = max(6.0, radius * margin + size[1] * 0.35)
    az = math.radians(azimuth_deg)
    pos = [
        center[0] + math.cos(az) * distance,
        center[1] + size[1] * elevation + distance * 0.35,
        center[2] + math.sin(az) * distance,
    ]
    return pos, center


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--out", default=str(DEFAULT_OUT))
    parser.add_argument("--timeout", type=float, default=900.0)
    args = parser.parse_args()
    if not ccl.APP.exists():
        raise SystemExit(f"FAIL: missing {ccl.APP}; run make -j8 debug first")
    out = Path(args.out)
    if not out.is_absolute():
        out = ccl.ROOT / out
    out.mkdir(parents=True, exist_ok=True)
    env = ccl.collect_environment(out)
    ccl.RUN_CWD = Path("/tmp/opencode/historical-city-task03-cwd")
    ccl.prepare_run_cwd(True)
    scene_path = write_scene(out)
    xwayland = None
    manifest = {
        "format": "historical-building-placement-runtime-manifest",
        "version": 1,
        "quality": "maximum",
        "resolution": "1280x720",
        "compatibility": "VULKAN_DISABLE_PROCEDURAL_SHADING=1 VULKAN_DISPLACEMENT=0",
        "environment": env,
        "scene": str(scene_path.relative_to(ccl.ROOT)),
        "sceneSha256": ccl.sha256_file(scene_path),
        "views": {},
        "passed": False,
    }
    try:
        xwayland, xdisplay, xauth = ccl.start_xwayland()
        os.environ["XAUTHORITY"] = xauth
        env_extra = {
            "VULKAN_DISABLE_PROCEDURAL_SHADING": "1",
            "VULKAN_DISPLACEMENT": "0",
        }
        server = ccl.AgentServer(out, xdisplay, 8138, "capture-server.log", env_extra)
        try:
            print("[building-placement-capture] starting Maximum agent server ...", flush=True)
            server.start(timeout=max(args.timeout, 1800.0))
            log_offset = server.log_path.stat().st_size if server.log_path.exists() else 0
            started = time.monotonic()
            title = "Building Placement A2"
            response = ccl.send_command(server.ws_url,
                                        {"cmd": "scene.load", "path": str(scene_path)})
            if not response.get("ok"):
                raise RuntimeError(f"scene.load rejected: {response}")
            load_elapsed, text = wait_ready(server, log_offset, title, args.timeout)
            log_path = out / "logs" / "building-placement.log"
            log_path.parent.mkdir(parents=True, exist_ok=True)
            log_path.write_text(text)
            checks = analyze_text(text)
            placement_manifest = extract_manifest(text)
            (out / "diagnostic-manifest.json").write_text(
                json.dumps(placement_manifest, indent=2) + "\n")
            manifest["placement"] = placement_manifest
            manifest["loadSeconds"] = round(load_elapsed, 3)
            manifest["log"] = str(log_path.relative_to(ccl.ROOT))
            manifest.update(checks)
            manifest["device"] = {
                **ccl.parse_device(server.log_path.read_text(errors="replace")),
                "host": env,
            }
            manifest["performance"] = ccl.parse_performance(text)

            roots = placement_manifest["roots"]
            # Root membership contract.
            membership_ok = (
                len(roots) == 2 and
                roots[0]["rootId"] == "root-residential" and
                roots[1]["rootId"] == "root-religious" and
                len(roots[0]["placements"]) == 2 and
                len(roots[1]["placements"]) == 2 and
                all(p["stamped"] for r in roots for p in r["placements"]) and
                len({p["siteId"] for r in roots for p in r["placements"]}) == 4 and
                any(abs(float(p["yawDeg"])) > 1.0
                    for r in roots for p in r["placements"]) and
                all("memory" in r and r["memory"]["nodeLive"] > 100 for r in roots)
            )
            manifest["membershipOk"] = membership_ok

            all_min = [min(r["boundsMin"][i] for r in roots) for i in range(3)]
            all_max = [max(r["boundsMax"][i] for r in roots) for i in range(3)]
            views = []
            wide_pos, wide_target = camera_for_bounds(all_min, all_max, azimuth_deg=60.0,
                                                       elevation=0.65, margin=1.15)
            views.append(("wide", wide_pos, wide_target, 55.0,
                          "Wide view of all four placed buildings in two root groups"))
            ln, lx = roots[0]["boundsMin"], roots[0]["boundsMax"]
            pos, target = camera_for_bounds(ln, lx, azimuth_deg=68.0,
                                            elevation=0.7, margin=1.0)
            views.append(("close-root1-residential", pos, target, 52.0,
                          "Close view of first shared root (root-residential)"))
            rn, rx = roots[1]["boundsMin"], roots[1]["boundsMax"]
            pos, target = camera_for_bounds(rn, rx, azimuth_deg=112.0,
                                            elevation=0.7, margin=1.0)
            views.append(("close-root2-religious", pos, target, 52.0,
                          "Close view of second root (root-religious)"))
            # Rotated placement view: frame the highest-yaw building in root 0.
            rotated = max(roots[0]["placements"],
                          key=lambda p: abs(float(p["yawDeg"])))
            pos, target = camera_for_bounds(rotated["boundsMin"],
                                            rotated["boundsMax"],
                                            azimuth_deg=130.0, elevation=0.5,
                                            margin=1.35)
            views.append(("rotated-placement", pos, target, 46.0,
                          "Rotated placement view confirming building yaw"))

            all_ok = checks["validationClean"] and checks["loadOk"] and membership_ok
            for slug, pos, target, fov, description in views:
                data, info = render_view(server.base, args.timeout, pos, target, fov)
                width, height = ccl.png_size(data)
                png_path = out / "captures" / f"{slug}.png"
                png_path.parent.mkdir(parents=True, exist_ok=True)
                png_path.write_bytes(data)
                view = {
                    "description": description,
                    "position": pos,
                    "target": target,
                    "fov": fov,
                    "width": width,
                    "height": height,
                    "renderSeconds": info["seconds"],
                    "png": str(png_path.relative_to(ccl.ROOT)),
                    "sha256": ccl.sha256_bytes(data),
                    "bytes": len(data),
                    "passed": width == 1280 and height == 720 and len(data) > 1024,
                }
                manifest["views"][slug] = view
                all_ok = all_ok and view["passed"]
                print(f"[building-placement-capture] view {slug} "
                      f"{'PASS' if view['passed'] else 'FAIL'} "
                      f"{width}x{height} {info['seconds']}s", flush=True)
            manifest["passed"] = all_ok
            manifest["durationSeconds"] = round(time.monotonic() - started, 3)
            print(f"[building-placement-capture] passed={all_ok} "
                  f"loadSeconds={manifest['loadSeconds']}", flush=True)
        finally:
            server.stop()
    except Exception as e:  # noqa: BLE001
        manifest["error"] = str(e)
        manifest["passed"] = False
        print(f"[building-placement-capture] FAIL: {e}", flush=True)
    finally:
        if xwayland is not None:
            xwayland.terminate()
            try:
                xwayland.wait(timeout=5)
            except Exception:  # noqa: BLE001
                xwayland.kill()
    (out / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    return 0 if manifest["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
