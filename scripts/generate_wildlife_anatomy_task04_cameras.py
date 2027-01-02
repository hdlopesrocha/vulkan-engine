#!/usr/bin/env python3
"""Generate the Task 04 diagnostic animation camera manifest from measured
Task 04 assertioned-motion AABBs (logs/wildlife-anatomy-biomechanics-task04/
metadata/measurements.json). Separate from the frozen Task 01/03 manifests;
uses the same scene, projection, origin, heading and Maximum preset with
dedicated three-quarter/side/dorsal/front framing for articulated inspection."""
from __future__ import annotations
import argparse
import json
import math
from pathlib import Path

ASPECT = 16.0 / 9.0
VFOV_DEG = 32.0
RESOLUTION = [1280, 720]
VIEWS = [
    ("diag_three_quarter", 35.0, 18.0, "three-quarter animation inspection"),
    ("diag_side", 0.0, 8.0, "low side gait/foot/tail inspection"),
    ("diag_dorsal", 20.0, 55.0, "dorsal undulation/spine/wing inspection"),
    ("diag_front", 80.0, 12.0, "front head/limb/wing inspection"),
]

def corners(mn, mx):
    for x in (mn[0], mx[0]):
        for y in (mn[1], mx[1]):
            for z in (mn[2], mx[2]):
                yield (x, y, z)

def dot(a, b):
    return a[0]*b[0] + a[1]*b[1] + a[2]*b[2]

def norm(v):
    l = math.sqrt(dot(v, v))
    return tuple(c / l for c in v)

def cross(a, b):
    return (a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0])

def fit_camera(mn, mx, az_deg, el_deg, fill=0.72):
    center = [(mn[i] + mx[i]) * 0.5 for i in range(3)]
    az = math.radians(az_deg)
    el = math.radians(el_deg)
    cam_dir = (math.sin(az)*math.cos(el), math.sin(el), math.cos(az)*math.cos(el))
    forward = tuple(-c for c in cam_dir)
    up_world = (0.0, 1.0, 0.0)
    right = norm(cross(forward, up_world))
    up_cam = norm(cross(right, forward))
    tan_v = math.tan(math.radians(VFOV_DEG) * 0.5)
    tan_h = tan_v * ASPECT
    dist = 0.0
    for c in corners(mn, mx):
        rel = tuple(c[i] - center[i] for i in range(3))
        x = dot(rel, right)
        y = dot(rel, up_cam)
        toward = dot(rel, cam_dir)
        distance_v = toward + abs(y) / (fill * tan_v)
        distance_h = toward + abs(x) / (fill * tan_h)
        dist = max(dist, distance_v, distance_h)
    dist = max(dist, 0.16)
    pos = [center[i] + cam_dir[i]*dist for i in range(3)]
    return {
        "position": [round(p, 5) for p in pos],
        "target": [round(c, 5) for c in center],
        "fovDeg": VFOV_DEG,
    }

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--measurements", default="logs/wildlife-anatomy-biomechanics-task04/metadata/measurements.json")
    ap.add_argument("--out", default="docs/reports/wildlife_anatomy_biomechanics_task04_assets/animation_camera_config.json")
    args = ap.parse_args()
    data = json.loads(Path(args.measurements).read_text())
    species = {}
    order = []
    for s in data["species"]:
        sid = s["id"]
        order.append(sid)
        mn = list(s["animationBoundsMin"])
        mx = list(s["animationBoundsMax"])
        pad = [(mx[i] - mn[i]) * 0.08 + 0.003 for i in range(3)]
        mn = [mn[i] - pad[i] for i in range(3)]
        mx = [mx[i] + pad[i] for i in range(3)]
        views = {}
        for name, az, el, note in VIEWS:
            cam = fit_camera(mn, mx, az, el)
            cam["azimuthDeg"] = az
            cam["elevationDeg"] = el
            cam["note"] = note
            views[name] = cam
        species[sid] = {"views": views, "boundsMin": mn, "boundsMax": mx}
    out = {
        "schema": "wildlife-anatomy-biomechanics-task04-animation-camera-config-v1",
        "createdUtc": "2027-01-02T00:00:00Z",
        "purpose": "Task 04 deterministic animation diagnostic cameras fitted to measured articulated motion AABBs (idle/walk/fast/flight); separate from frozen Task 01/03 manifests.",
        "projection": {"fovDeg": VFOV_DEG, "aspect": ASPECT, "resolution": RESOLUTION, "nearPlane": 0.1, "farPlane": 200.0},
        "frozenReference": "docs/reports/wildlife_anatomy_biomechanics_baseline_assets/camera_config.json",
        "speciesOrder": order,
        "viewsPerSpecies": [v[0] for v in VIEWS],
        "species": species,
    }
    Path(args.out).write_text(json.dumps(out, indent=2) + "\n")
    print(f"wrote {args.out} for {len(order)} species")

if __name__ == "__main__":
    main()
