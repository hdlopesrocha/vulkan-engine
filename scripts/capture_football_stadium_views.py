#!/usr/bin/env python3
"""Capture the fixed-camera day/night review set for the football stadium complex.

Drives an already-running Vulkan agent server (bin/app --serve --headless ...)
through GET /render for each authored fixed camera. The view list is stable and
shared by the day and night passes so pairs are directly comparable.

Usage:
  python3 scripts/capture_football_stadium_views.py --mode day --url http://127.0.0.1:8099 --out logs/football-stadium-complex/renders/day
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import sys
import time
import urllib.error
import urllib.request

VIEWS = [
    # 1-5: entire site / exterior overview and approach
    ("aerial_southeast", (150, 82, 142), (0, 8, 0), 55),
    ("aerial_northwest", (-178, 78, -132), (0, 7, 0), 55),
    ("aerial_southwest", (-176, 76, 138), (0, 7, 0), 55),
    ("aerial_northeast", (178, 80, -128), (0, 7, 0), 55),
    ("aerial_site_overview", (330, 240, 360), (0, 0, 0), 60),
    # 6-12: main facade, pedestrian approach, entrance and ramps
    ("main_entrance_south", (0, 11, 104), (0, 4, 74), 58),
    ("main_approach_pedestrian", (0, 2.0, 132), (0, 3.0, 88), 65),
    ("main_ramp_entrance", (0, 2.0, 93.0), (0, 1.2, 83.0), 66),
    ("main_access_hall", (0, 1.75, 82.6), (0, 1.55, 62), 66),
    ("arrival_plaza_north", (0, 12, 172), (0, 2, 130), 64),
    ("ticket_facade", (-75, 6.2, 99), (-75, 2.6, 84.5), 58),
    ("ticket_hall", (-72.0, 1.8, 82.6), (-77.2, 1.5, 73.0), 74),
    # 13-18: public concourse and facilities
    ("concourse_south_ring", (24, 1.8, 55.55), (-18, 1.65, 55.55), 70),
    ("concourse_north_facilities", (-18, 1.8, -55.25), (8, 1.7, -57.9), 72),
    ("concourse_east_doors", (74.1, 1.8, -14), (76.1, 1.65, 8), 72),
    ("concourse_west_doors", (-74.1, 1.8, -14), (-76.1, 1.65, 8), 72),
    ("public_toilet_e", (6.5, 1.75, -59.2), (6.5, 1.1, -63.8), 84),
    ("accessible_toilet_e", (78.0, 1.75, -6.0), (82.0, 1.1, -5.2), 86),
    # 19-24: cafeteria, medical, BOH service and technical spaces
    ("cafeteria_exterior", (-65, 12, 108), (-30, 2.5, 89), 58),
    ("cafeteria_interior", (-18.5, 1.8, 78.5), (-36, 1.4, 86.5), 72),
    ("medical_east", (28.2, 1.75, -59.4), (33.5, 1.1, -63.4), 88),
    ("boh_corridor", (-119, 1.75, 30), (-119, 1.55, -30), 70),
    ("boh_operations", (-116.3, 1.75, -18.65), (-105.0, 1.3, -20.2), 85),
    ("boh_technical_plant", (-122.2, 1.75, -18.65), (-132.5, 1.3, -21.0), 85),
    # 25-31: VIP exterior, reception, restaurant/lounge, panoramic view, stair and lift
    ("vip_facade", (28, 7.2, 94), (28, 2.6, 72), 55),
    ("vip_exterior_approach", (28, 3.2, 104), (28, 2.4, 74), 60),
    ("vip_reception", (28.0, 1.75, 72.6), (32.5, 1.2, 69.9), 80),
    ("vip_l1_restaurant", (40.0, 8.7, 71.6), (20.0, 8.0, 69.2), 78),
    ("vip_l2_lounge", (40.0, 16.5, 68.2), (22, 16.2, 70.6), 70),
    ("vip_l2_panoramic_pitch", (28.0, 16.8, 74.5), (20.0, 15.4, 63.0), 75),
    ("vip_l2_partition", (27.5, 16.6, 68.2), (30.5, 16.2, 79.5), 72),
    ("vip_stair_core", (48.2, 7.6, 70.3), (48.2, 11.5, 76.0), 76),
    ("upper_lift_north_facade", (18, 10.5, -88), (2.5, 4.0, -72), 55),
    ("upper_lift_top_lobby", (1.8, 7.2, -74.0), (2.0, 6.8, -70.0), 80),
    # 32-35: back-of-house exterior and parking / road / forest edge
    ("boh_service_exterior", (-157, 8.5, 60), (-128, 2.4, 25), 58),
    ("parking_east_empty", (160, 11, 40), (196, 1.0, -15), 64),
    ("parking_road_junction", (150, 16, 162), (185, 0.8, 112), 60),
    ("parking_accessible_promenade", (164, 8, -45), (148, 1.0, 0), 58),
    ("forest_edge_parking_roads", (95, 13, -145), (175, 1.0, -92), 60),
    ("forest_trail", (-163, 4.5, -105), (-230, 1.8, -78), 65),
    # 37-47: seating bowl rainbow, all four rounded corners, tier parity and SDF/impostor LOD
    ("bowl_rainbow_south", (0, 14, 0), (0, 12, 52), 75),
    ("bowl_rainbow_overview", (0, 48, 38), (0, 8, 0), 80),
    ("bowl_rainbow_corner", (22, 10, 8), (55, 11, 33), 68),
    ("bowl_rainbow_corner_se", (20, 10, 10), (50, 11, 32), 72),
    ("bowl_rainbow_corner_sw", (-20, 10, 10), (-50, 11, 32), 72),
    ("bowl_rainbow_corner_ne", (20, 10, -10), (50, 11, -32), 72),
    ("bowl_rainbow_corner_nw", (-20, 10, -10), (-50, 11, -32), 72),
    ("bowl_rainbow_tiers_same_contour", (0, 9, 22), (0, 13, 52), 80),
    ("seat_lod_near_transition", (0, 4, 38), (0, 9, 52), 75),
    ("seat_lod_far_transition", (0, 4, 26), (0, 9, 52), 75),
]


def http_json(url: str, timeout: float = 30.0):
    with urllib.request.urlopen(url, timeout=timeout) as response:
        return json.loads(response.read().decode("utf-8"))


def wait_ready(base: str, timeout: float, server_pid: int | None = None) -> dict:
    deadline = time.time() + timeout
    last = None
    while time.time() < deadline:
        if server_pid is not None:
            try:
                with open(f"/proc/{server_pid}/stat", "r", encoding="utf-8") as handle:
                    fields = handle.read().split()
                if len(fields) > 2 and fields[2] == "Z":
                    raise SystemExit(f"server process {server_pid} exited before contentReady")
            except FileNotFoundError:
                raise SystemExit(f"server process {server_pid} exited before contentReady")
        try:
            state = http_json(base + "/state", timeout=10.0)
            last = state
            scene = state.get("scene", {})
            error = scene.get("contentError", "")
            if error:
                raise SystemExit(f"scene load failed: {error}")
            if scene.get("contentReady") and not scene.get("contentLoading"):
                return state
        except (urllib.error.URLError, TimeoutError, ConnectionError):
            pass
        time.sleep(2.0)
    raise SystemExit(f"timed out waiting for scene contentReady; last state: {last}")


def render(base: str, out_path: str, pos, target, fov: float, timeout: float):
    started = time.perf_counter()
    query = (
        "format=png&ui=0"
        f"&pos={pos[0]},{pos[1]},{pos[2]}"
        f"&target={target[0]},{target[1]},{target[2]}"
        f"&fov={fov}"
    )
    url = base + "/render?" + query
    with urllib.request.urlopen(url, timeout=timeout) as response:
        data = response.read()
        width = response.headers.get("X-Render-Width", "?")
        height = response.headers.get("X-Render-Height", "?")
        mime = response.headers.get("Content-Type", "?")
    elapsed = time.perf_counter() - started
    if len(data) < 1024:
        raise SystemExit(f"render too small for {out_path}: {len(data)} bytes")
    with open(out_path, "wb") as handle:
        handle.write(data)
    return {
        "seconds": round(elapsed, 3),
        "bytes": len(data),
        "sha256": hashlib.sha256(data).hexdigest(),
        "width": width,
        "height": height,
        "mime": mime,
    }


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--mode", choices=["day", "night"], required=True)
    parser.add_argument("--url", default="http://127.0.0.1:8099")
    parser.add_argument("--out", required=True)
    parser.add_argument("--wait", type=float, default=1800.0)
    parser.add_argument("--timeout", type=float, default=180.0)
    parser.add_argument("--server-pid", type=int, default=None)
    args = parser.parse_args()
    base = args.url.rstrip("/")
    os.makedirs(args.out, exist_ok=True)
    state = wait_ready(base, args.wait, args.server_pid)
    print(f"[{args.mode}] scene ready: {state.get('scene', {}).get('name')}", flush=True)
    # Let the raymarch table and first steady frames settle.
    time.sleep(3.0)
    manifest = {
        "mode": args.mode,
        "scene": state.get("scene", {}),
        "render": state.get("render", {}),
        "views": [],
    }
    for index, (name, pos, target, fov) in enumerate(VIEWS, start=1):
        path = os.path.join(args.out, f"{index:02d}_{name}.png")
        info = render(base, path, pos, target, fov, args.timeout)
        record = {
            "index": index,
            "name": name,
            "position": list(pos),
            "target": list(target),
            "fov": fov,
            "file": os.path.basename(path),
            **info,
        }
        manifest["views"].append(record)
        print(f"[{args.mode}] {index:02d}/{len(VIEWS)} {name}: {info['bytes']} bytes {info['width']}x{info['height']} {info['seconds']}s", flush=True)
    with open(os.path.join(args.out, "manifest.json"), "w", encoding="utf-8") as handle:
        json.dump(manifest, handle, indent=2)
        handle.write("\n")
    print(f"[{args.mode}] captured {len(manifest['views'])} fixed-camera views", flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
