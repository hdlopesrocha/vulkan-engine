#!/usr/bin/env python3
"""Generate the Task 03 supplementary anatomical inspection camera manifest
from measured Task 03 anatomy bounds (measurements.json). The frozen Task 01
camera manifest is never modified; these supplementary views use the same
scene, projection (32 deg FOV, 1280x720), origin, heading and lighting but
dedicated front/rear/dorsal/side framing to inspect beaks, antlers, tusks,
wing pairs, spines, feathers, hind limbs and tails."""
from __future__ import annotations
import argparse
import json
import math
from pathlib import Path

ASPECT = 16.0 / 9.0
VFOV_DEG = 32.0
RESOLUTION = [1280, 720]
# (name, azimuthDeg from +Z toward +X, elevationDeg, note)
VIEWS = [
    ("supp_front", 82.0, 12.0, "front: beak/antlers/tusks/antennae/wing pairs/eyes"),
    ("supp_rear", 255.0, 14.0, "rear: tail feathers/bushy tail/hindquarters/wings"),
    ("supp_dorsal", 22.0, 62.0, "dorsal: dorsal spines/wing structure/body plan/tail fan"),
    ("supp_side", 0.0, 4.0, "low side: hind limbs/muzzle/tail/hind-limb emphasis"),
]


def corners(mn, mx):
    for x in (mn[0], mx[0]):
        for y in (mn[1], mx[1]):
            for z in (mn[2], mx[2]):
                yield (x, y, z)


def dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def norm(v):
    l = math.sqrt(dot(v, v))
    return tuple(c / l for c in v)


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1],
            a[2] * b[0] - a[0] * b[2],
            a[0] * b[1] - a[1] * b[0])


def fit_camera(mn, mx, az_deg, el_deg, fill=0.78):
    center = [(mn[i] + mx[i]) * 0.5 for i in range(3)]
    az = math.radians(az_deg)
    el = math.radians(el_deg)
    cam_dir = (math.sin(az) * math.cos(el), math.sin(el),
               math.cos(az) * math.cos(el))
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
        dv = toward + abs(y) / (fill * tan_v)
        dh = toward + abs(x) / (fill * tan_h)
        dist = max(dist, dv, dh)
    # Stay comfortably outside the scene near plane for tiny species.
    dist = max(dist, 0.16)
    pos = [center[i] + cam_dir[i] * dist for i in range(3)]
    return {
        "position": [round(p, 5) for p in pos],
        "target": [round(c, 5) for c in center],
        "fovDeg": VFOV_DEG,
    }


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--measurements",
                    default="logs/wildlife-anatomy-biomechanics-task03/metadata/measurements.json")
    ap.add_argument("--out",
                    default="docs/reports/wildlife_anatomy_biomechanics_task03_assets/supplementary_camera_config.json")
    args = ap.parse_args()
    data = json.loads(Path(args.measurements).read_text())
    species = {}
    order = []
    for s in data["species"]:
        sid = s["id"]
        order.append(sid)
        near = s["lods"][0]
        mn, mx = near["boundsMin"], near["boundsMax"]
        # Small margin around the measured primitive AABBs.
        pad = [(mx[i] - mn[i]) * 0.04 + 0.002 for i in range(3)]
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
        "schema": "wildlife-anatomy-biomechanics-task03-supplementary-camera-config-v1",
        "createdUtc": "2027-01-02T00:00:00Z",
        "purpose": "Supplementary Task 03 anatomical inspection views; separate from the unchanged Task 01 frozen manifest. Same scene/lighting/projection/origin/heading/scale/quality as frozen captures, with Task 03 AABB-fitted framing for structural inspection.",
        "projection": {
            "fovDeg": VFOV_DEG,
            "aspect": ASPECT,
            "resolution": RESOLUTION,
            "nearPlane": 0.1,
            "farPlane": 200.0,
        },
        "frozenReference": "docs/reports/wildlife_anatomy_biomechanics_baseline_assets/camera_config.json",
        "speciesOrder": order,
        "viewsPerSpecies": [v[0] for v in VIEWS],
        "species": species,
    }
    Path(args.out).parent.mkdir(parents=True, exist_ok=True)
    Path(args.out).write_text(json.dumps(out, indent=2) + "\n")
    print(f"wrote {args.out} ({len(order)} species x {len(VIEWS)} views)")


if __name__ == "__main__":
    main()
