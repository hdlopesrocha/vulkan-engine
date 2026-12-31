#!/usr/bin/env python3
"""Targeted maximum-quality before/after review capture for stadium materials,
coordinates, weathering, microgeometry, lighting and reflections.

Reuses the fixed-camera renderer/waiter from capture_football_stadium_views.py
and records a manifest with timing/hash evidence per view. The first block uses
the same names/coordinates as the pre-task fixed-camera set so paired
before/after evidence is directly comparable; extra close-ups target specific
architectural surfaces.
"""
from __future__ import annotations

import argparse
import json
import os
import sys
import time

sys.path.insert(0, os.path.dirname(__file__))
import capture_football_stadium_views as base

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


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--mode", choices=["day", "night"], required=True)
    parser.add_argument("--url", default="http://127.0.0.1:8099")
    parser.add_argument("--out", required=True)
    parser.add_argument("--wait", type=float, default=1800.0)
    parser.add_argument("--settle", type=float, default=20.0)
    parser.add_argument("--timeout", type=float, default=180.0)
    parser.add_argument("--server-pid", type=int, default=None)
    args = parser.parse_args()
    base_url = args.url.rstrip("/")
    os.makedirs(args.out, exist_ok=True)
    state = base.wait_ready(base_url, args.wait, args.server_pid)
    print(f"[{args.mode}] scene ready: {state.get('scene', {}).get('name')}", flush=True)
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
    manifest = {
        "mode": args.mode,
        "scene": state.get("scene", {}),
        "render": state.get("render", {}),
        "views": [],
    }
    for index, (name, pos, target, fov) in enumerate(views, start=1):
        path = os.path.join(args.out, f"{index:02d}_{name}.png")
        info = base.render(base_url, path, pos, target, fov, args.timeout)
        manifest["views"].append({
            "index": index, "name": name,
            "position": list(pos), "target": list(target), "fov": fov,
            "file": os.path.basename(path), **info,
        })
        print(f"[{args.mode}] {index:02d}/{len(views)} {name}: "
              f"{info['bytes']} bytes {info['width']}x{info['height']} "
              f"{info['seconds']}s", flush=True)
    with open(os.path.join(args.out, "manifest.json"), "w", encoding="utf-8") as fh:
        json.dump(manifest, fh, indent=2)
        fh.write("\n")
    print(f"[{args.mode}] captured {len(manifest['views'])} stadium material views", flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
