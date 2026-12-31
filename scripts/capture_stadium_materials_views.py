#!/usr/bin/env python3
"""Targeted maximum-quality before/after review capture for stadium materials,
coordinates, weathering, microgeometry, lighting and reflections.

Reuses the fixed-camera renderer/waiter from capture_football_stadium_views.py
and records a manifest with timing/hash/configuration/adoption evidence per
view. The first block uses the same names/coordinates as the pre-task
fixed-camera set so paired before/after evidence is directly comparable; extra
close-ups target specific architectural surfaces.

For live-procedural validation pass --require-live-procedural and
--renderer-log <server.log>; the capture refuses to render until the renderer
log proves the live pipeline was compiled, adopted and selected, and never
treats flat fallback as live procedural shading.
"""
from __future__ import annotations

import argparse
import datetime as dt
import hashlib
import json
import os
import sys
import time

sys.path.insert(0, os.path.dirname(__file__))
import capture_football_stadium_views as base
import probe_stadium_live_procedural as live_probe

BASE_NAMES = [
    "aerial_southeast", "aerial_site_overview",
    "main_entrance_south", "main_access_hall",
    "ticket_facade", "concourse_south_ring", "cafeteria_interior",
    "vip_l2_panoramic_pitch", "parking_east_empty", "parking_road_junction",
    "forest_edge_parking_roads", "forest_trail",
    "bowl_rainbow_overview", "bowl_rainbow_south", "bowl_rainbow_corner_se",
    "seat_lod_near_transition", "seat_lod_far_transition",
]
EXTRA_VIEWS = [
    ("close_pitch_goal_net", (45.0, 1.8, 7.5), (52.0, 1.35, 0.0), 58),
    ("close_pitch_goal_side", (46.0, 1.35, -6.0), (52.5, 1.2, 0.9), 58),
    ("close_scoreboard_led", (68.0, 17.5, 6.0), (85.0, 20.0, 0.0), 46),
    ("close_advertising_led", (18.0, 1.25, 31.0), (18.0, 0.8, 36.2), 48),
    ("close_vip_glass_facade", (26.0, 8.2, 91.0), (28.0, 7.2, 71.0), 52),
    ("close_roof_acrylic_inside", (0.0, 9.0, -8.0), (24.0, 22.5, 36.0), 72),
    ("close_roof_acrylic_rim", (70.0, 21.0, 52.0), (82.0, 23.0, 74.0), 52),
    ("close_concrete_steel_bowl", (27.0, 4.5, 18.0), (34.0, 7.0, 39.0), 64),
    ("close_rail_upper_walkway", (10.0, 7.5, 40.0), (0.0, 8.8, 51.5), 66),
    ("close_interior_floor_wall", (73.0, 1.7, 3.0), (77.0, 1.6, 14.0), 70),
    ("pitch_floodlit_corner", (38.0, 2.2, 0.0), (-32.0, 14.0, -18.0), 68),
]


DEFAULT_EXPOSURE_TONE_MAPPING = {
    "tone_mapper": "ACES",
    "cinematic_tone_mapping": {"enabled": True, "exposure": 0.75},
    "clouds_exposure": 1.05,
    "source": "assets/scenes/football-stadium.vkscene authored values (no env override)",
    "note": "Post-process ACES tone mapping with scene cinematicToneMapping exposure 0.75",
}

# Relevant canonical stadium bases/profile slots per fixed camera for the
# live material-fidelity manifests (bases 199..252 -> profiles 113..166).
VIEW_RELEVANT_PROFILES = {
    "aerial_southeast": [("acrylic_roof", 213, 127), ("grass", 229, 143), ("grass_dry", 230, 144), ("concrete", 199, 113), ("paving", 203, 117), ("asphalt", 204, 118)],
    "aerial_site_overview": [("acrylic_roof", 213, 127), ("grass", 229, 143), ("asphalt", 204, 118), ("concrete", 199, 113)],
    "main_entrance_south": [("concrete", 199, 113), ("roof_concrete", 201, 115), ("acrylic_roof", 213, 127), ("glass", 211, 125), ("metal", 207, 121), ("paint", 218, 132)],
    "main_access_hall": [("concrete", 199, 113), ("paving", 203, 117), ("glass", 211, 125), ("metal_dark", 206, 120), ("sign_led", 219, 133), ("paint", 218, 132)],
    "ticket_facade": [("concrete", 199, 113), ("roof_concrete", 201, 115), ("glass", 211, 125), ("metal_dark", 206, 120)],
    "concourse_south_ring": [("concrete", 199, 113), ("wall", 238, 152), ("ceiling", 239, 153), ("paving", 203, 117), ("metal", 207, 121)],
    "cafeteria_interior": [("linoleum_floor", 237, 151), ("wall", 238, 152), ("ceiling", 239, 153), ("wood", 221, 135), ("polymer_seat", 214, 128), ("glass", 212, 126)],
    "vip_l2_panoramic_pitch": [("glass", 211, 125), ("acrylic_roof", 213, 127), ("polymer_seat", 214, 128), ("grass", 229, 143), ("concrete", 199, 113)],
    "parking_east_empty": [("asphalt", 204, 118), ("paving", 203, 117), ("paint", 218, 132), ("grass", 229, 143), ("foliage", 226, 140)],
    "parking_road_junction": [("asphalt", 204, 118), ("paint_red", 218, 132), ("grass", 229, 143), ("soil", 232, 146)],
    "forest_edge_parking_roads": [("asphalt", 204, 118), ("paving", 203, 117), ("grass", 229, 143), ("bark", 224, 138), ("foliage", 226, 140)],
    "forest_trail": [("grass", 229, 143), ("grass_dry", 230, 144), ("soil", 232, 146), ("rock", 233, 147), ("bark", 224, 138), ("foliage", 226, 140)],
    "bowl_rainbow_overview": [("polymer_seat", 214, 128), ("grass", 229, 143), ("concrete", 199, 113), ("acrylic_roof", 213, 127)],
    "bowl_rainbow_south": [("polymer_seat", 214, 128), ("concrete", 199, 113), ("metal", 207, 121), ("grass", 229, 143)],
    "bowl_rainbow_corner_se": [("polymer_seat", 214, 128), ("concrete", 199, 113), ("acrylic_roof", 213, 127), ("grass", 229, 143)],
    "seat_lod_near_transition": [("polymer_seat", 214, 128), ("concrete", 199, 113), ("metal", 207, 121), ("goal_frame", 240, 154), ("goal_net", 241, 155)],
    "seat_lod_far_transition": [("polymer_seat", 214, 128), ("concrete", 199, 113), ("goal_frame", 240, 154), ("goal_net", 241, 155)],
    "close_pitch_goal_net": [("grass", 229, 143), ("goal_frame", 240, 154), ("goal_net", 241, 155), ("polymer_seat", 214, 128), ("concrete", 199, 113)],
    "close_pitch_goal_side": [("grass", 229, 143), ("goal_frame", 240, 154), ("goal_net", 241, 155), ("polymer_seat", 214, 128), ("concrete", 199, 113)],
    "close_scoreboard_led": [("acrylic_roof", 213, 127), ("polymer_seat", 214, 128), ("concrete", 199, 113), ("sign_led", 219, 133), ("lamp", 220, 134)],
    "close_advertising_led": [("sign_led", 219, 133), ("led_green", 248, 162), ("led_blue", 249, 163), ("led_cyan", 250, 164), ("led_amber", 251, 165), ("led_red", 252, 166), ("grass", 229, 143), ("polymer_seat", 214, 128)],
    "close_vip_glass_facade": [("glass_arch", 211, 125), ("glass_clear", 212, 126), ("metal", 207, 121), ("acrylic_roof", 213, 127)],
    "close_roof_acrylic_inside": [("acrylic_roof", 213, 127), ("roof_concrete", 201, 115), ("polymer_seat", 214, 128), ("grass", 229, 143)],
    "close_roof_acrylic_rim": [("acrylic_roof", 213, 127), ("metal", 207, 121), ("concrete", 199, 113)],
    "close_concrete_steel_bowl": [("concrete", 199, 113), ("roof_concrete", 201, 115), ("metal_galvanised", 207, 121), ("metal_polished", 209, 123), ("polymer_seat", 214, 128)],
    "close_rail_upper_walkway": [("metal_polished", 209, 123), ("metal_chrome", 210, 124), ("polymer_seat", 214, 128), ("concrete", 199, 113)],
    "close_interior_floor_wall": [("linoleum_floor", 237, 151), ("wall", 238, 152), ("ceiling", 239, 153), ("wood", 221, 135), ("polymer_seat", 214, 128), ("ceramic_floor", 236, 150)],
    "pitch_floodlit_corner": [("grass", 229, 143), ("polymer_seat", 214, 128), ("acrylic_roof", 213, 127), ("lamp", 220, 134)],
}

def utc_now() -> str:
    return dt.datetime.now(dt.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def wait_live_adoption(log_path: str, server_pid: int | None,
                       live_wait: float) -> dict:
    """Wait until the log proves compile + adoption + live variant selection."""
    deadline = time.time() + live_wait
    last_log = ""
    while time.time() < deadline:
        if server_pid is not None:
            try:
                with open(f"/proc/{server_pid}/stat", "r", encoding="utf-8") as fh:
                    fields = fh.read().split()
                if len(fields) > 2 and fields[2] == "Z":
                    raise SystemExit(
                        f"server process {server_pid} exited before live "
                        "procedural adoption")
            except FileNotFoundError:
                raise SystemExit(
                    f"server process {server_pid} exited before live "
                    "procedural adoption")
        try:
            with open(log_path, "r", encoding="utf-8", errors="replace") as fh:
                last_log = fh.read()
        except FileNotFoundError:
            last_log = ""
        info = live_probe.parse_renderer_log(last_log)
        if info["pipeline_failed"]:
            raise SystemExit(
                "live procedural pipeline failed/fallback=flat: "
                + info["failure_line"])
        if info["pipeline_ready"]:
            if info["validation_errors"]:
                raise SystemExit(
                    "validation/device error before live capture: "
                    + info["validation_errors"][0])
            return info
        time.sleep(2.0)
    raise SystemExit(
        f"timed out after {live_wait:.0f}s waiting for live procedural "
        "compile/adoption/selection evidence")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--mode", choices=["day", "night"], required=True)
    parser.add_argument("--url", default="http://127.0.0.1:8099")
    parser.add_argument("--out", required=True)
    parser.add_argument("--wait", type=float, default=1800.0)
    parser.add_argument("--settle", type=float, default=20.0)
    parser.add_argument("--timeout", type=float, default=180.0)
    parser.add_argument("--server-pid", type=int, default=None)
    parser.add_argument("--renderer-log", default=None,
                        help="server log path included in the manifest")
    parser.add_argument("--require-live-procedural", action="store_true",
                        help="refuse to capture unless compile+adoption+live "
                             "variant selection are proven in --renderer-log")
    parser.add_argument("--live-wait", type=float, default=900.0)
    parser.add_argument("--quality", default="Maximum")
    parser.add_argument("--metadata-json", default=None,
                        help="optional JSON file with session configuration")
    parser.add_argument("--lighting-config-json", default=None)
    args = parser.parse_args()
    base_url = args.url.rstrip("/")
    os.makedirs(args.out, exist_ok=True)
    renderer_log = args.renderer_log or os.path.join(args.out, "server.log")
    metadata: dict = {}
    if args.metadata_json and os.path.exists(args.metadata_json):
        with open(args.metadata_json, "r", encoding="utf-8") as fh:
            metadata = json.load(fh)
    lighting_config = metadata.get("lighting_weather_config", {})
    if args.lighting_config_json:
        lighting_config = json.loads(args.lighting_config_json)
    exposure_config = metadata.get("exposure_tone_mapping",
                                   DEFAULT_EXPOSURE_TONE_MAPPING)
    relevant_profiles = metadata.get("relevant_profiles", VIEW_RELEVANT_PROFILES)
    state = base.wait_ready(base_url, args.wait, args.server_pid)
    print(f"[{args.mode}] scene ready: {state.get('scene', {}).get('name')}",
          flush=True)
    live_info = None
    if args.require_live_procedural:
        live_info = wait_live_adoption(renderer_log, args.server_pid,
                                       args.live_wait)
        pipeline_mode = f"live-procedural/{live_info['live_mode']}"
        print(f"[{args.mode}] live procedural confirmed: mode="
              f"{live_info['live_mode']} adoption="
              f"{live_info['adoption_line']}", flush=True)
    else:
        pipeline_mode = metadata.get("pipeline_mode", "unspecified")
    # The octree raymarch table publishes asynchronously after contentReady;
    # wait for a probe view to contain the loaded opaque scene before starting.
    time.sleep(args.settle)
    by_name = {v[0]: v for v in base.VIEWS}
    views = [by_name[name] for name in BASE_NAMES] + EXTRA_VIEWS
    probe = by_name["main_entrance_south"]
    probe_path = os.path.join(args.out, "_table_probe.png")
    deadline = time.time() + 240.0
    while time.time() < deadline:
        info = base.render(base_url, probe_path, probe[1], probe[2], probe[3],
                           args.timeout)
        if info["bytes"] > 300000:
            break
        time.sleep(2.0)
    if os.path.exists(probe_path):
        os.remove(probe_path)
    if args.require_live_procedural:
        # Re-verify adoption and validation cleanliness after the table probe
        # frame; the server must still be alive and on the live pipeline.
        fresh = wait_live_adoption(renderer_log, args.server_pid, 30.0)
        live_info = fresh
        pipeline_mode = f"live-procedural/{fresh['live_mode']}"
    started_utc = utc_now()
    manifest = {
        "mode": args.mode,
        "scene": state.get("scene", {}),
        "render": state.get("render", {}),
        "session": {
            "mode": args.mode,
            "quality": args.quality,
            "requested_resolution": "1280x720",
            "scene_path": metadata.get("scene_path",
                                       "assets/scenes/football-stadium.vkscene"),
            "lighting_weather_config": lighting_config,
            "exposure_tone_mapping": exposure_config,
            "pipeline_requested": metadata.get(
                "pipeline_requested",
                "live procedural shading (VULKAN_DISABLE_PROCEDURAL_SHADING unset)"),
            "probe_evidence_ref": metadata.get("probe_json_ref", ""),
            "active_pipeline_mode": pipeline_mode,
            "live_procedural": bool(args.require_live_procedural and live_info
                                    and live_info.get("pipeline_ready")),
            "flat_fallback": bool(live_info and live_info.get("fallback_flat")),
            "live_mode": live_info.get("live_mode", "") if live_info else "",
            "live_adoption_line": (live_info.get("adoption_line", "")
                                   if live_info else ""),
            "live_variant_line": (live_info.get("variant_line", "")
                                  if live_info else ""),
            "renderer_log": renderer_log,
            "server_pid": args.server_pid,
            "started_utc": started_utc,
            "views_count": len(views),
        },
        "views": [],
    }
    for index, (name, pos, target, fov) in enumerate(views, start=1):
        path = os.path.join(args.out, f"{index:02d}_{name}.png")
        info = base.render(base_url, path, pos, target, fov, args.timeout)
        timestamp_utc = utc_now()
        resolution = f"{info['width']}x{info['height']}"
        manifest["views"].append({
            "index": index,
            "name": name,
            "camera_id": name,
            "capture_name": os.path.basename(path),
            "position": list(pos),
            "target": list(target),
            "fov": fov,
            "file": os.path.basename(path),
            "resolution": resolution,
            "lighting_weather_config": lighting_config,
            "exposure_tone_mapping": exposure_config,
            "active_pipeline_mode": pipeline_mode,
            "live_adoption_line": (live_info.get("adoption_line", "")
                                   if live_info else ""),
            "probe_evidence_ref": metadata.get("probe_json_ref", ""),
            "relevant_material_profiles": [
                {"material": m, "material_base": b, "profile_slot": p}
                for (m, b, p) in relevant_profiles.get(name, [])
            ],
            "timestamp_utc": timestamp_utc,
            "renderer_log": renderer_log,
            **info,
        })
        print(f"[{args.mode}] {index:02d}/{len(views)} {name}: "
              f"{info['bytes']} bytes {info['width']}x{info['height']} "
              f"{info['seconds']}s [{pipeline_mode}]", flush=True)
    manifest["session"]["finished_utc"] = utc_now()
    if args.require_live_procedural:
        final = wait_live_adoption(renderer_log, args.server_pid, 30.0)
        if final["validation_errors"]:
            raise SystemExit("validation/device error during capture: "
                             + final["validation_errors"][0])
        manifest["session"]["live_adoption_line"] = final["adoption_line"]
        manifest["session"]["live_variant_line"] = final["variant_line"]
    with open(os.path.join(args.out, "manifest.json"), "w", encoding="utf-8") as fh:
        json.dump(manifest, fh, indent=2)
        fh.write("\n")
    print(f"[{args.mode}] captured {len(manifest['views'])} stadium material views",
          flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
