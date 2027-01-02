#!/usr/bin/env python3
"""Maximum-quality runtime validation for TASK A4 settlement site, plot and
street-front orchestration.

Loads a small opt-in Open World `.vkscene` whose real Open World terrain builds
the shared `EnvironmentalField` and whose `terrainConfiguration.linearFeatures`
builds the shared `LinearFeatureNetwork`. The SceneDocumentScene settlement
hook then runs SettlementLayoutPlanner on that actual terrain/road data,
preflights A2 root groups, and stamps the accepted A1-generated buildings
through BuildingMultiRootStamper into independent scene layers. The production
`bin/app --serve --headless --local` server renders Maximum-quality 1280x720
frames through `/render` (no separate renderer/terrain/road duplicate).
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

DEFAULT_OUT = ccl.ROOT / "logs" / "historical-city-task05" / "runtime"

ROOT_LAYERS = [
    "SettlementRootA",
    "SettlementRootB",
    "SettlementRootC",
    "SettlementRootD",
    "SettlementRootE",
    "SettlementRootF",
]


def make_scene_document() -> dict:
    doc = json.loads((ccl.ROOT / "assets/scenes/empty.vkscene").read_text())
    doc["sceneType"] = "open-world"
    doc["metadata"]["name"] = "Settlement Layout A4"
    doc["metadata"]["description"] = (
        "TASK A4 opt-in settlement layout validation: real Open World terrain "
        "EnvironmentalField + LinearFeatureNetwork rural road, curved street "
        "front, deterministic plots/buildings and independent A2 root layers.")
    doc["sceneName"] = "Settlement Layout A4"
    doc["worldSize"] = 8192
    doc["chunkSize"] = 16
    doc["presentation"] = {
        "displayName": "Settlement Layout A4",
        "category": "Procedural Worlds",
        "testShapePicker": False,
        "musicReactive": False,
        "editable": True,
        "globalForest": False,
        "sceneForest": False,
    }
    doc["camera"] = {
        "valid": True,
        "position": [0.0, 78.0, 155.0],
        "yawDeg": 0.0,
        "pitchDeg": -18.0,
        "rollDeg": 0.0,
        "farPlane": 12000,
    }
    doc["sceneConfiguration"] = {
        "sceneKind": "open-world",
        "painterScale": 1.0,
        "terrainBrush": {"kind": "land"},
        "water": {"enabled": False},
        "forest": {"enabled": False},
        "settlementLayout": {
            "enabled": True,
            "area": {
                "id": "rural-village-a4",
                "name": "Curved-road rural village",
                "boundary": [
                    [-82.0, -4.0],
                    [82.0, -4.0],
                    [82.0, 50.0],
                    [-82.0, 50.0],
                ],
                "seed": 404242,
                "historicalContext": "Portuguese rural 19th century village",
                "character": "linear-village along existing rural road",
                "targetDensityBuildingsPerHectare": 12.0,
            },
            "config": {
                "strategy": "linear-village",
                "frontageSampleStepMeters": 2.0,
                "plotBoundarySampleStepMeters": 1.0,
                "boundaryToleranceMeters": 0.05,
                "roadShoulderClearanceMeters": 0.5,
                "rejectFootprintInRoadInfluence": True,
                "frontageSetbackMeters": 1.5,
                "sideSetbackMeters": 0.75,
                "rearSetbackMeters": 1.0,
                "minBuildingSeparationMeters": 2.0,
                "minPlotFrontageMeters": 13.0,
                "targetPlotFrontageMeters": 17.0,
                "maxPlotFrontageMeters": 23.0,
                "plotFrontageIrregularity": 0.08,
                "minPlotDepthMeters": 14.0,
                "targetPlotDepthMeters": 20.0,
                "maxPlotDepthMeters": 26.0,
                "plotDepthIrregularity": 0.06,
                "minPlotAreaSquareMeters": 150.0,
                "minBuildableAreaSquareMeters": 25.0,
                "blockDepthMeters": 30.0,
                "maxPlotSlopeRatio": 0.50,
                "maxBuildingSlopeRatio": 0.35,
                "maxPlotElevationRangeMeters": 20.0,
                "maxFootprintElevationRangeMeters": 3.5,
                "maxNormalVariationDegrees": 35.0,
                "maxRockExposure": 0.65,
                "minSoilDepthMeters": 0.01,
                "forbidBedrockSoil": False,
                "rejectWaterBodies": False,
                "minWaterDistanceMeters": 0.0,
                "maxFloodSusceptibility": 1.0,
                "maxWetlandSuitability": 1.0,
                "minElevationAboveWaterMeters": 1.0,
                "requireHydrologyForWaterChecks": False,
                "defaultDetailLevel": 1,
                "rootGroupCellSizeMeters": 55.0,
                "rootLayerPrefix": "SettlementRoot",
                "rootLayerIds": ROOT_LAYERS,
                "typologyDistribution": [
                    {
                        "typologyId": "house",
                        "styleId": "portuguese-vernacular",
                        "regionId": "portugal-minho",
                        "periodId": "portuguese-19c",
                        "year": 1850,
                        "detailLevel": 1,
                        "weight": 4,
                    },
                    {
                        "typologyId": "casa-de-sobrado",
                        "styleId": "portuguese-vernacular",
                        "regionId": "portugal-beira",
                        "periodId": "portuguese-19c",
                        "year": 1850,
                        "detailLevel": 1,
                        "weight": 2,
                    },
                    {
                        "typologyId": "monte",
                        "styleId": "portuguese-vernacular",
                        "regionId": "portugal-alentejo",
                        "periodId": "portuguese-19c",
                        "year": 1850,
                        "detailLevel": 1,
                        "weight": 2,
                    },
                    {
                        "typologyId": "rural-chapel",
                        "styleId": "portuguese-romanesque",
                        "regionId": "portugal-minho",
                        "periodId": "portuguese-romanesque",
                        "year": 1150,
                        "detailLevel": 1,
                        "weight": 1,
                    },
                ],
            },
            "rootBudget": {
                "maxRootLengthMeters": 512.0,
            },
        },
    }
    doc["terrainConfiguration"] = {
        "algorithm": "classic-fbm",
        "classicFbm": {
            "amplitude": 4.0,
            "frequency": 0.0005,
            "offset": 40.0,
            "octaves": 4,
            "gain": 0.5,
            "inflation": 0.1,
            "smoothness": 0.3,
            "baseShape": "capped-cylinder",
            "flattenOpenFields": False,
            "waterLevel": 0.0,
            "ridgedMountains": False,
            "ridgeAmplitude": 0.0,
            "ridgeOctaves": 1,
            "ridgeWarpAmplitude": 0.0,
            "ridgeErosionStrength": 0.0,
        },
        "environmentField": {
            "enabled": True,
            "seed": 987654321,
            "sampleStepMeters": 2.0,
            "maxSoilDepthMeters": 2.5,
            "cacheCapacity": 4096,
        },
        "linearFeatures": {
            "enabled": True,
            "terrainModificationEnabled": True,
            "vegetationClearanceEnabled": True,
            "terrainGridStepMeters": 8.0,
            "paintTileMeters": 4.0,
            "seed": 424242,
            "features": [
                {
                    "id": 101,
                    "name": "existing-rural-road",
                    "type": "rural-road",
                    "generated": False,
                    "style": {
                        "width": 4.5,
                        "shoulderWidth": 1.2,
                        "maxCutDepth": 1.5,
                        "maxFillHeight": 1.2,
                        "camber": 0.018,
                        "banking": 0.05,
                        "surface": "gravel",
                    },
                    "controlPoints": [
                        {"position": [-85.0, 0.0, 2.0]},
                        {"position": [-60.0, 0.0, -4.0]},
                        {"position": [-30.0, 0.0, -7.0]},
                        {"position": [0.0, 0.0, -2.0]},
                        {"position": [30.0, 0.0, 7.0]},
                        {"position": [60.0, 0.0, 8.0]},
                        {"position": [85.0, 0.0, 0.0]},
                    ],
                }
            ],
        },
        "hydrology": {
            "enabled": True,
            "seed": 1357911,
            "resolutionMeters": 64.0,
            "paintRivers": False,
            "stampLakes": False,
            "minChannelContributingAreaMeters2": 300000.0,
        },
    }
    doc["dynamicLayers"] = [
        {
            "name": name,
            "renderer": "solid",
            "role": "settlement-root",
            "enabled": True,
        }
        for name in ROOT_LAYERS
    ]
    doc["objects"] = []
    doc["assets"] = []
    doc["requiredFeatures"] = ["scene-document-v1"]
    return doc


def write_scene(out: Path) -> Path:
    scenes = out / "scenes"
    scenes.mkdir(parents=True, exist_ok=True)
    doc = make_scene_document()
    path = scenes / "settlement-layout.vkscene"
    path.write_text(json.dumps(doc, indent=2) + "\n")
    return path


def extract_json_line(text: str, marker: str) -> dict:
    index = text.rfind(marker)
    if index < 0:
        raise RuntimeError(f"missing log marker {marker}")
    payload = text[index + len(marker):]
    # The renderer frame/SVSO logger may flush a few lines between the marker
    # and the pretty-printed JSON object on stdout. Skip those log lines and
    # decode from the first JSON object/array line; the JSON body itself is
    # emitted as one string by documentJsonString().
    pos = 0
    while pos < len(payload):
        end = payload.find("\n", pos)
        if end < 0:
            end = len(payload)
        stripped = payload[pos:end].lstrip()
        if stripped.startswith("{"):
            try:
                value, _ = json.JSONDecoder().raw_decode(
                    payload[pos:].lstrip())
                return value
            except json.JSONDecodeError as exc:
                raise RuntimeError(
                    f"invalid JSON after {marker}: {exc}") from exc
        pos = end + 1
    raise RuntimeError(f"no JSON object found after {marker}")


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
            if "[SettlementLayout] FAIL" in text:
                fail_line = next((line for line in text.splitlines()
                                  if "[SettlementLayout] FAIL" in line), "")
                raise RuntimeError(fail_line)
            if (scene.get("contentReady") and not scene.get("contentLoading") and
                    scene.get("name") == title and
                    "LocalScene::loadScene Ok!" in text and
                    "[raymarch] published revision" in text and
                    "[SettlementLayout] stamp=" in text):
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
        r"\[SettlementLayout\] FAIL")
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
    distance = max(8.0, radius * margin + size[1] * 0.35)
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
    parser.add_argument("--timeout", type=float, default=1200.0)
    args = parser.parse_args()
    if not ccl.APP.exists():
        raise SystemExit(f"FAIL: missing {ccl.APP}; run make -j8 debug first")
    out = Path(args.out)
    if not out.is_absolute():
        out = ccl.ROOT / out
    out.mkdir(parents=True, exist_ok=True)
    env = ccl.collect_environment(out)
    ccl.RUN_CWD = Path("/tmp/opencode/historical-city-task05-cwd")
    ccl.prepare_run_cwd(True)
    scene_path = write_scene(out)
    xwayland = None
    manifest = {
        "format": "historical-settlement-layout-runtime-manifest",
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
        server = ccl.AgentServer(out, xdisplay, 8139, "capture-server.log", env_extra)
        try:
            print("[settlement-capture] starting Maximum agent server ...", flush=True)
            server.start(timeout=max(args.timeout, 1800.0))
            log_offset = server.log_path.stat().st_size if server.log_path.exists() else 0
            started = time.monotonic()
            title = "Settlement Layout A4"
            response = ccl.send_command(server.ws_url,
                                        {"cmd": "scene.load", "path": str(scene_path)})
            if not response.get("ok"):
                raise RuntimeError(f"scene.load rejected: {response}")
            load_elapsed, text = wait_ready(server, log_offset, title, args.timeout)
            log_path = out / "logs" / "settlement-layout.log"
            log_path.parent.mkdir(parents=True, exist_ok=True)
            log_path.write_text(text)
            checks = analyze_text(text)
            layout = extract_json_line(text, "[SettlementLayout] manifest=")
            stamp = extract_json_line(text, "[SettlementLayout] stamp=")
            (out / "layout-manifest.json").write_text(
                json.dumps(layout, indent=2) + "\n")
            (out / "stamp-manifest.json").write_text(
                json.dumps(stamp, indent=2) + "\n")
            # Separate evidence extracts.
            (out / "plots-sites.json").write_text(json.dumps({
                "streetFronts": layout.get("streetFronts", []),
                "blocks": layout.get("blocks", []),
                "plots": layout.get("plots", []),
                "sites": layout.get("sites", []),
                "diagnostics": layout.get("diagnostics", []),
                "counts": {
                    "plots": layout.get("plotCount", 0),
                    "sites": layout.get("siteCount", 0),
                    "acceptedSites": layout.get("acceptedSiteCount", 0),
                    "rejectedSites": layout.get("rejectedSiteCount", 0),
                    "buildings": layout.get("buildingCount", 0),
                    "unallocatedFrontageMeters": layout.get("unallocatedFrontageMeters", 0),
                    "unallocatedBlockAreaSquareMeters": layout.get("unallocatedBlockAreaSquareMeters", 0),
                },
            }, indent=2) + "\n")
            root_groups = layout.get("rootGroups", [])
            (out / "root-assignments.json").write_text(json.dumps({
                "rootGroups": root_groups,
                "rootPreflight": layout.get("rootPreflight", {}),
            }, indent=2) + "\n")
            octree_measurements = []
            for root in stamp.get("roots", []):
                octree_measurements.append({
                    "rootId": root.get("rootId"),
                    "layerId": root.get("layerId"),
                    "stampedItemCount": root.get("stampedItemCount", 0),
                    "rootMin": root.get("rootMin"),
                    "rootLength": root.get("rootLength"),
                    "boundsMin": root.get("boundsMin"),
                    "boundsMax": root.get("boundsMax"),
                    "costEstimate": root.get("costEstimate"),
                    "octreeMin": root.get("octreeMin"),
                    "octreeLength": root.get("octreeLength"),
                    "nodeLive": root.get("nodeLive"),
                    "reservedBytes": root.get("reservedBytes"),
                    "usedBytes": root.get("usedBytes"),
                })
            layout_doc = json.loads(scene_path.read_text())
            (out / "terrain-road-manifest.json").write_text(json.dumps({
                "scene": layout_doc.get("sceneName"),
                "terrainConfiguration": layout_doc.get("terrainConfiguration", {}),
                "settlementLayout": layout_doc.get("sceneConfiguration", {}).get("settlementLayout", {}),
                "dynamicLayers": layout_doc.get("dynamicLayers", []),
            }, indent=2) + "\n")
            (out / "octree-measurements.json").write_text(
                json.dumps({"roots": octree_measurements,
                            "stampMs": stamp.get("stampMs", 0),
                            "anyTargetMutated": stamp.get("anyTargetMutated", False)},
                           indent=2) + "\n")
            manifest["layout"] = layout
            manifest["stamp"] = stamp
            manifest["loadSeconds"] = round(load_elapsed, 3)
            manifest["log"] = str(log_path.relative_to(ccl.ROOT))
            manifest.update(checks)
            manifest["device"] = {
                **ccl.parse_device(server.log_path.read_text(errors="replace")),
                "host": env,
            }
            manifest["performance"] = ccl.parse_performance(text)

            sites = [s for s in layout.get("sites", []) if s.get("hasPlacement")]
            roots = stamp.get("roots", [])
            residential_typologies = sorted({
                s.get("request", {}).get("typologyId")
                for s in sites
                if s.get("request", {}).get("typologyId") not in
                ("rural-chapel", "parish-church", "church", "cathedral",
                 "monastery", "convent", "abbey", "basilica", "mosque",
                 "synagogue", "sanctuary")})
            yaws = {
                round(float(s.get("transform", {}).get("yawRadians", 0.0)), 3)
                for s in sites
            }
            membership_ok = (
                layout.get("success") is True and
                layout.get("rootPreflightSucceeded") is True and
                len(layout.get("plots", [])) >= 8 and
                len(layout.get("plots", [])) <= 24 and
                len(sites) >= 6 and
                len(residential_typologies) >= 2 and
                len(roots) >= 2 and
                all(r.get("success") for r in roots) and
                all(p.get("stamped") for r in roots for p in r.get("items", [])) and
                len({p.get("siteId") for r in roots for p in r.get("items", [])}) == len(sites) and
                all(r.get("nodeLive", 0) > 100 for r in roots) and
                len(yaws) >= 2 and
                all(float(r.get("rootLength", 0.0)) <= 512.0 + 1e-3 for r in roots)
            )
            manifest["membershipOk"] = membership_ok
            manifest["residentialTypologies"] = residential_typologies
            manifest["distinctYaws"] = sorted(yaws)

            all_min = [min(float(r["boundsMin"][i]) for r in roots) for i in range(3)]
            all_max = [max(float(r["boundsMax"][i]) for r in roots) for i in range(3)]
            avg_y = sum(float(s["transform"]["translation"][1]) for s in sites) / max(1, len(sites))
            avg_z = sum(float(s["transform"]["translation"][2]) for s in sites) / max(1, len(sites))
            xs = [float(s["transform"]["translation"][0]) for s in sites]
            views = []
            pos, target = camera_for_bounds(all_min, all_max, azimuth_deg=90.0,
                                            elevation=0.55, margin=1.15)
            views.append(("wide", pos, target, 55.0,
                          "Wide Maximum view of the complete generated settlement"))
            street_pos = [min(xs) - 14.0, avg_y + 2.2, avg_z - 14.0]
            street_target = [0.5 * (min(xs) + max(xs)), avg_y + 2.0, avg_z - 4.0]
            views.append(("street-level", street_pos, street_target, 58.0,
                          "Street-level view along the curved frontage showing setbacks and yaw changes"))
            mid_x = 0.5 * (min(xs) + max(xs))
            close_pos = [mid_x + 6.0, avg_y + 6.0, avg_z - 16.0]
            close_target = [mid_x, avg_y + 2.5, avg_z]
            views.append(("close-houses", close_pos, close_target, 50.0,
                          "Close view of street-facing houses, plots and setbacks"))
            if len(roots) >= 2:
                rn, rx = roots[1].get("boundsMin"), roots[1].get("boundsMax")
                pos, target = camera_for_bounds(rn, rx, azimuth_deg=110.0,
                                               elevation=0.7, margin=1.05)
                views.append(("close-root-2", pos, target, 52.0,
                              "Close view of independent root group 2 octree geometry"))

            all_ok = (checks["validationClean"] and checks["loadOk"] and
                      checks["raymarchPublished"] and membership_ok)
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
                print(f"[settlement-capture] view {slug} "
                      f"{'PASS' if view['passed'] else 'FAIL'} "
                      f"{width}x{height} {info['seconds']}s", flush=True)
            manifest["passed"] = all_ok
            manifest["durationSeconds"] = round(time.monotonic() - started, 3)
            print(f"[settlement-capture] passed={all_ok} "
                  f"loadSeconds={manifest['loadSeconds']}", flush=True)
        finally:
            server.stop()
    except Exception as e:  # noqa: BLE001
        manifest["error"] = str(e)
        manifest["passed"] = False
        print(f"[settlement-capture] FAIL: {e}", flush=True)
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
