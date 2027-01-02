#!/usr/bin/env python3
"""Generate the deterministic Task 05 terrain-validation camera manifest.
Cameras are fitted to the normalized display scale (body length 1.6 m) and
analytic patch layout used by assets/scenes/wildlife-terrain-validation.vkscene.
No capture is fabricated; image capture is done by
capture_wildlife_anatomy_task05.py through the real Maximum renderer.
"""
from __future__ import annotations
import json
import math
from pathlib import Path

DISPLAY_LENGTH = 1.6
PATCH_PITCH = 5.0
PATCH_HALF_X = 2.2
PATCH_HALF_Z = 1.6
SLOPE = 0.18
UNEVEN_AMP = 0.09
STEP_HEIGHT = 0.12
STEP_START = 0.15
STEP_WIDTH = 0.15

SPECIES = {
    "red_deer":     {"bodyLength": 1.9,  "bodyHeight": 1.35, "walkSpeed": 1.4, "runSpeed": 5.5},
    "roe_deer":     {"bodyLength": 1.1,  "bodyHeight": 0.75, "walkSpeed": 1.1, "runSpeed": 6.8},
    "wild_boar":    {"bodyLength": 1.4,  "bodyHeight": 0.90, "walkSpeed": 1.0, "runSpeed": 4.2},
    "european_hare":{"bodyLength": 0.58, "bodyHeight": 0.34, "walkSpeed": 1.2, "runSpeed": 12.0},
    "gray_wolf":    {"bodyLength": 1.5,  "bodyHeight": 0.85, "walkSpeed": 1.6, "runSpeed": 7.5},
    "red_fox":      {"bodyLength": 0.92, "bodyHeight": 0.45, "walkSpeed": 1.1, "runSpeed": 8.0},
    "pheasant":     {"bodyLength": 0.62, "bodyHeight": 0.36, "walkSpeed": 0.9, "runSpeed": 4.2},
    "mallard_duck": {"bodyLength": 0.56, "bodyHeight": 0.30, "walkSpeed": 0.7, "runSpeed": 2.0},
    "common_hawk":  {"bodyLength": 0.56, "bodyHeight": 0.34, "walkSpeed": 0.4, "runSpeed": 1.0},
    "hedgehog":     {"bodyLength": 0.28, "bodyHeight": 0.18, "walkSpeed": 0.35,"runSpeed": 1.6},
    "common_lizard":{"bodyLength": 0.22, "bodyHeight": 0.08, "walkSpeed": 0.45,"runSpeed": 2.4},
    "common_frog":  {"bodyLength": 0.12, "bodyHeight": 0.07, "walkSpeed": 0.18,"runSpeed": 0.8},
    "bumblebee":    {"bodyLength": 0.025,"bodyHeight": 0.020,"walkSpeed": 0.12,"runSpeed": 0.25},
}
TERRAINS = ["flat", "uphill", "downhill", "cross_slope", "uneven", "step"]


def patch_center(index: int) -> tuple[float, float]:
    return ((index - 2.5) * PATCH_PITCH, 0.0)


def smoothstep(e0: float, e1: float, x: float) -> float:
    if not (e1 > e0):
        return 1.0 if x >= e1 else 0.0
    t = max(0.0, min(1.0, (x - e0) / (e1 - e0)))
    return t * t * (3.0 - 2.0 * t)


def terrain_height(index: int, x: float, z: float) -> float:
    cx, cz = patch_center(index)
    lx, lz = x - cx, z - cz
    shape = TERRAINS[index]
    if shape == "flat":
        return 0.0
    if shape == "uphill":
        return SLOPE * lx
    if shape == "downhill":
        return -SLOPE * lx
    if shape == "cross_slope":
        return SLOPE * lz
    if shape == "uneven":
        return UNEVEN_AMP * (
            0.55 * math.sin(2.6 * lx + 0.4) * math.cos(2.2 * lz - 0.3)
            + 0.30 * math.sin(3.8 * lz + 0.7) * math.cos(2.9 * lx)
            + 0.15 * math.sin(5.5 * (lx + lz)))
    if shape == "step":
        return STEP_HEIGHT * smoothstep(STEP_START, STEP_START + STEP_WIDTH, lx)
    return 0.0


def display_scale(species: str) -> float:
    return DISPLAY_LENGTH / SPECIES[species]["bodyLength"]


def display_height(species: str) -> float:
    s = SPECIES[species]
    return s["bodyHeight"] * display_scale(species)


def terrain_contact_camera(species: str, terrain_index: int) -> dict:
    cx, cz = patch_center(terrain_index)
    gy = terrain_height(terrain_index, cx, cz)
    h = display_height(species)
    target = [cx + 0.05, gy + 0.43 * h, cz]
    if TERRAINS[terrain_index] == "cross_slope":
        pos = [cx + 2.9, gy + 0.48 + 0.30 * h, cz + 2.6]
    else:
        pos = [cx + 2.5, gy + 0.50 + 0.28 * h, cz + 3.15]
    return {"position": [round(v, 5) for v in pos],
            "target": [round(v, 5) for v in target],
            "fovDeg": 32.0,
            "note": f"{TERRAINS[terrain_index]} close terrain contact view"}


def temporal_sequences() -> list[dict]:
    return [
        {"id": "red_deer_walk_uneven", "species": "red_deer", "terrain": 4,
         "gait": "quadruped_walk_uneven", "behavior": "walking",
         "speedBase": SPECIES["red_deer"]["walkSpeed"], "cycle": 1.05,
         "phaseRange": 2.0 * math.pi, "view": "side", "travel": True,
         "altitudes": [0.0] * 8},
        {"id": "red_deer_trot_uphill", "species": "red_deer", "terrain": 1,
         "gait": "quadruped_trot_slope", "behavior": "running",
         "speedBase": 0.65 * SPECIES["red_deer"]["runSpeed"], "cycle": 0.55,
         "phaseRange": 2.0 * math.pi, "view": "side", "travel": True,
         "altitudes": [0.0] * 8},
        {"id": "european_hare_bound_uneven", "species": "european_hare",
         "terrain": 4, "gait": "hare_bound_landing_uneven",
         "behavior": "running",
         "speedBase": 0.85 * SPECIES["european_hare"]["runSpeed"],
         "cycle": 0.38, "phaseRange": 2.0 * math.pi, "view": "side",
         "travel": True, "altitudes": [0.0] * 8},
        {"id": "common_frog_hop_uneven", "species": "common_frog", "terrain": 4,
         "gait": "frog_hop_landing_uneven", "behavior": "running",
         "speedBase": 0.85 * SPECIES["common_frog"]["runSpeed"], "cycle": 0.48,
         "phaseRange": 2.0 * math.pi, "view": "side", "travel": True,
         "altitudes": [0.0] * 8},
        {"id": "pheasant_walk_landing", "species": "pheasant", "terrain": 0,
         "gait": "bird_walk_landing", "behavior": "walking",
         "speedBase": SPECIES["pheasant"]["walkSpeed"], "cycle": 0.70,
         "phaseRange": 2.0 * math.pi, "view": "side", "travel": False,
         "altitudes": [0.55, 0.35, 0.20, 0.08, 0.0, 0.0, 0.0, 0.0]},
        {"id": "mallard_duck_waddle_cross_slope", "species": "mallard_duck",
         "terrain": 3, "gait": "duck_waddle_cross_slope",
         "behavior": "walking",
         "speedBase": SPECIES["mallard_duck"]["walkSpeed"], "cycle": 0.80,
         "phaseRange": 2.0 * math.pi, "view": "front", "travel": True,
         "altitudes": [0.0] * 8},
        {"id": "common_hawk_walk_flight_landing", "species": "common_hawk",
         "terrain": 4, "gait": "raptor_walk_flight_landing",
         "behavior": "walking",
         "speedBase": SPECIES["common_hawk"]["walkSpeed"], "cycle": 0.95,
         "phaseRange": 2.0 * math.pi, "view": "three_quarter",
         "travel": False,
         "altitudes": [0.0, 0.0, 0.0, 0.45, 0.45, 0.45, 0.15, 0.0],
         "flightFrames": [3, 4, 5]},
        {"id": "common_lizard_undulation_uneven", "species": "common_lizard",
         "terrain": 4, "gait": "reptile_undulation_uneven",
         "behavior": "walking",
         "speedBase": SPECIES["common_lizard"]["walkSpeed"], "cycle": 0.65,
         "phaseRange": 2.0 * math.pi, "view": "dorsal", "travel": True,
         "altitudes": [0.0] * 8},
        {"id": "hedgehog_restrained_uneven", "species": "hedgehog",
         "terrain": 4, "gait": "hedgehog_restrained_uneven",
         "behavior": "walking",
         "speedBase": SPECIES["hedgehog"]["walkSpeed"], "cycle": 0.65,
         "phaseRange": 2.0 * math.pi, "view": "side", "travel": True,
         "altitudes": [0.0] * 8},
        {"id": "bumblebee_tripod_flight", "species": "bumblebee", "terrain": 4,
         "gait": "insect_tripod_plus_four_wing_flight",
         "behavior": "walking",
         "speedBase": SPECIES["bumblebee"]["walkSpeed"], "cycle": 0.28,
         "phaseRange": 2.0 * math.pi, "view": "dorsal", "travel": False,
         "altitudes": [0.0, 0.0, 0.0, 0.0, 0.45, 0.45, 0.45, 0.45],
         "flightFrames": [4, 5, 6, 7]},
    ]


def temporal_shot_config(species: str, seq: dict) -> dict:
    terrain_index = seq["terrain"]
    cx, cz = patch_center(terrain_index)
    f = display_scale(species)
    h = display_height(species)
    speed_display = seq["speedBase"] * f
    beta = 0.62
    leg = 0.55 * h
    travel = min(speed_display * seq["cycle"], 0.25 * leg / beta) if seq["travel"] else 0.0
    max_alt = max(seq["altitudes"])
    ground_mid = terrain_height(terrain_index, cx, cz)
    mid = [cx, ground_mid, cz]
    target_y = ground_mid + 0.48 * h + 0.35 * max_alt
    target = [cx + 0.05, target_y, cz]
    dist = 4.3
    view = seq["view"]
    if view == "front":
        pos = [cx + 3.9, target_y + 0.15 + 0.20 * h, cz + 0.25]
    elif view == "dorsal":
        pos = [cx + 0.15, target_y + 3.5, cz + 0.95]
    elif view == "three_quarter":
        pos = [cx + 2.7, target_y + 0.55 + 0.18 * h, cz + 3.4]
    else:
        pos = [cx + 0.45, target_y + 0.28 + 0.12 * h, cz + dist]
    frames = []
    for k in range(8):
        altitude = seq["altitudes"][k]
        behavior = seq["behavior"]
        if "flightFrames" in seq and k in seq["flightFrames"]:
            behavior = "running"
        x = cx - 0.5 * travel * (7.0 / 8.0) + travel * (k / 8.0)
        frames.append({
            "index": k,
            "phaseRad": seq["phaseRange"] * k / 8.0,
            "cycleFraction": k / 8.0,
            "positionX": round(x, 6),
            "positionZ": round(cz, 6),
            "elevationProvider": True,
            "altitudeMeters": altitude,
            "behavior": behavior,
            "speedBase": seq["speedBase"],
        })
    return {
        "id": seq["id"],
        "species": species,
        "terrain": TERRAINS[terrain_index],
        "terrainIndex": terrain_index,
        "gait": seq["gait"],
        "cycleSeconds": seq["cycle"],
        "phaseRangeRad": seq["phaseRange"],
        "displayScale": f,
        "displayHeightMeters": h,
        "travelPerCycleMeters": travel,
        "camera": {"position": [round(v, 5) for v in pos],
                   "target": [round(v, 5) for v in target], "fovDeg": 32.0,
                   "view": view},
        "frames": frames,
    }


def main() -> None:
    root = Path(__file__).resolve().parent.parent
    out_path = root / "docs/reports/wildlife_anatomy_biomechanics_task05_assets/terrain_camera_config.json"
    out_path.parent.mkdir(parents=True, exist_ok=True)
    t04_camera_path = root / "docs/reports/wildlife_anatomy_biomechanics_task04_assets/animation_camera_config.json"
    t04_cfg = json.loads(t04_camera_path.read_text()) if t04_camera_path.exists() else {}
    terrain_views = {}
    before_after = {}
    for species in SPECIES:
        terrain_views[species] = {}
        for i, name in enumerate(TERRAINS):
            terrain_views[species][name] = terrain_contact_camera(species, i)
        cx, cz = patch_center(0)
        cam = t04_cfg.get("species", {}).get(species, {}).get("views", {}).get("diag_three_quarter")
        if cam:
            shifted = {
                "position": [round(cam["position"][0] + cx, 5),
                             round(cam["position"][1], 5),
                             round(cam["position"][2] + cz, 5)],
                "target": [round(cam["target"][0] + cx, 5),
                           round(cam["target"][1], 5),
                           round(cam["target"][2] + cz, 5)],
                "fovDeg": float(cam.get("fovDeg", 32.0)),
                "note": "Task04 animation diag_three_quarter camera shifted to flat patch #0",
            }
            before_after[species] = shifted
    sequences = [temporal_shot_config(s["species"], s) for s in temporal_sequences()]
    manifest = {
        "schema": "wildlife-anatomy-biomechanics-task05-terrain-camera-config-v1",
        "createdUtc": "2027-01-02T00:00:00Z",
        "purpose": "Task 05 deterministic diagnostic terrain and temporal cameras fitted to normalized display scale (body length 1.6 m) and the analytic patch layout; before/after cameras reuse Task04 cameras shifted to flat patch #0 at true scale.",
        "displayLengthMeters": DISPLAY_LENGTH,
        "patchLayout": {
            "pitchMeters": PATCH_PITCH, "halfX": PATCH_HALF_X, "halfZ": PATCH_HALF_Z,
            "centers": [list(patch_center(i)) for i in range(6)],
            "terrains": TERRAINS,
        },
        "species": SPECIES,
        "terrainOrder": TERRAINS,
        "terrainViews": terrain_views,
        "beforeAfterViews": before_after,
        "temporalSequences": sequences,
        "resolution": [1280, 720],
        "fovDeg": 32.0,
    }
    out_path.write_text(json.dumps(manifest, indent=2) + "\n")
    print(f"wrote {out_path}")


if __name__ == "__main__":
    main()
