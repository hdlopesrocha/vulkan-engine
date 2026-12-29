#!/usr/bin/env bash
# Phase 9 GPU performance matrix: Low/Medium/High/Ultra quality tiers at
# 1280x720 plus Open World clear/fog integration timings at Maximum graphics
# quality. Fresh logs/CSV live under
# logs/physical-atmosphere-sky-volumetrics/measurement/gpu/.
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="logs/physical-atmosphere-sky-volumetrics/measurement/gpu"
SCENES="logs/physical-atmosphere-sky-volumetrics/scenes"
mkdir -p "$OUT" "$SCENES"
BIN="./bin/app"
FRAMES="${PHASE9_BENCH_FRAMES:-4}"

[ -x "$BIN" ] || { echo "FAIL: $BIN missing — run 'make -j8 debug' first" >&2; exit 1; }

# Generate the climate-enabled Open World clear/fog variants if the visual
# test has not already produced them.
python3 - "$SCENES" <<'PY'
import json, pathlib, sys
out = pathlib.Path(sys.argv[1])
clear = out / "open-world-clear.vkscene"
fog = out / "open-world-fog.vkscene"
main_atmosphere = out / "main-atmosphere.vkscene"
if not main_atmosphere.exists():
    main_doc = json.load(open("assets/scenes/main.vkscene"))
    main_doc["weatherProfile"] = {"enabled": False}
    json.dump(main_doc, open(main_atmosphere, "w"), indent=2)
if clear.exists() and fog.exists():
    raise SystemExit(0)
src = json.load(open("assets/scenes/open-world.vkscene"))
base = {
    "enabled": True, "seed": 0x434C494D, "preset": "Temperate",
    "resolutionMeters": 64.0, "latitudeDegrees": 38.0,
    "baseTemperatureC": 12.0, "seasonalTemperatureAmplitudeC": 12.0,
    "temperatureOffsetC": 0.0, "lapseRateCPerKm": 6.5,
    "precipitationMmPerYear": 1100.0, "precipitationIntensity": 1.0,
    "orographicStrength": 1.2, "rainShadowStrength": 0.8,
    "elevationPrecipitationGain": 0.25, "regionalMoisture": 0.68,
    "humidityBaseline": 0.78, "seasonalPrecipitationAmplitude": 0.2,
    "prevailingWindDirectionDeg": 250.0, "windIntensity": 5.0,
    "gustStrength": 0.35, "windShelterStrength": 0.65,
    "cloudCoverage": 0.45, "solarExposureStrength": 0.6,
    "waterMoistureInfluence": 0.35, "snowAccumulation": 1.0,
    "snowMelt": 1.0, "snowlineOffsetMeters": 0.0,
    "hydrologyInfluence": 0.65, "season": "Summer",
    "seasonTransition": 0.0, "weatherState": "Clear",
    "weatherTransitionSeconds": 0.2
}
for name, state, override in [
    ("clear", "Clear", {}),
    ("fog", "Fog", {"humidityBaseline": 0.94, "cloudCoverage": 0.35, "windIntensity": 2.0}),
]:
    d = json.loads(json.dumps(src))
    c = dict(base); c.update(override); c["weatherState"] = state
    d["terrainConfiguration"]["climate"] = c
    d["sceneConfiguration"]["forest"]["enabled"] = False
    d["weatherProfile"] = {"enabled": False}
    d["metadata"]["name"] = f"Physical Atmosphere Open World ({state})"
    json.dump(d, open(out / f"open-world-{name}.vkscene", "w"), indent=2)
PY

run_case() {
    local tag="$1"; local w="$2"; local h="$3"; local frames="$4"; shift 4
    local log="$OUT/${tag}.log"
    if [ "${PHASE9_BENCH_REUSE:-0}" = "1" ] && [ -f "$OUT/${tag}.png" ] && \
       grep -q '\[Bench\] frames=' "$log" 2>/dev/null; then
        echo "=== bench ${tag} (reused fresh capture) ==="
        grep '\[Bench\] frames=' "$log" | tail -1 || true
        return 0
    fi
    echo "=== bench ${tag} (${w}x${h}, frames=${frames}) ==="
    (
        cd bin
        rm -f screenshot.png
        env VULKAN_HIDE_UI=1 VULKAN_GRAPHICS_QUALITY=maximum \
            VULKAN_CAMERA_PATH=static VULKAN_BENCH_REPORT=1 \
            VULKAN_WINDOW_WIDTH="$w" VULKAN_WINDOW_HEIGHT="$h" \
            VULKAN_BENCH_EXIT_AFTER="$frames" "$@" \
            timeout 1500 ./app > "../$log" 2>&1
    ) || { echo "FAIL: ${tag} exited non-zero (see ${log})" >&2; exit 1; }
    if grep -qE 'Validation Error|VUID-|ERROR: |DEVICE_LOST|device lost' "$log"; then
        echo "FAIL: validation error in ${tag}" >&2
        grep -nE 'Validation Error|VUID-|ERROR: |DEVICE_LOST|device lost' "$log" | head -10 >&2
        exit 1
    fi
    cp bin/screenshot.png "$OUT/${tag}.png"
    grep '\[Bench\] frames=' "$log" | tail -1 || true
}

MAIN=(VULKAN_SCENE="../$SCENES/main-atmosphere.vkscene" VULKAN_CLOUDS=1 \
      VULKAN_SUN=210,-35 VULKAN_CAMERA=-512,2048,0,0,-12,0)
run_case clear_low_720 1280 720 "$FRAMES" "${MAIN[@]}" \
    VULKAN_ATMOSPHERE_QUALITY=low
run_case clear_medium_720 1280 720 "$FRAMES" "${MAIN[@]}" \
    VULKAN_ATMOSPHERE_QUALITY=medium
run_case clear_high_720 1280 720 "$FRAMES" "${MAIN[@]}" \
    VULKAN_ATMOSPHERE_QUALITY=high
run_case clear_ultra_720 1280 720 "$FRAMES" "${MAIN[@]}" \
    VULKAN_ATMOSPHERE_QUALITY=ultra
OW=(VULKAN_ATMOSPHERE_QUALITY=high VULKAN_NO_VEG=1 VULKAN_CLOUDS=1 VULKAN_SUN=210,-25)
run_case open_world_clear_720 1280 720 "$FRAMES" "${OW[@]}" \
    VULKAN_SCENE="../$SCENES/open-world-clear.vkscene"
run_case open_world_fog_720 1280 720 "$FRAMES" "${OW[@]}" \
    VULKAN_SCENE="../$SCENES/open-world-fog.vkscene" \
    VULKAN_FOG_DENSITY=0.00015 VULKAN_LOCAL_FOG_DENSITY=0.0010

python3 - "$OUT" <<'PY'
import csv, pathlib, re, sys
out = pathlib.Path(sys.argv[1])
tags = [
    "clear_low_720", "clear_medium_720", "clear_high_720", "clear_ultra_720",
    "open_world_clear_720", "open_world_fog_720",
]
rows = []
for tag in tags:
    text = (out / f"{tag}.log").read_text(errors="replace")
    lines = [l for l in text.splitlines() if "[Bench] frames=" in l]
    if not lines: continue
    vals = {k: float(v) for k, v in re.findall(r"(\w+)=([0-9.]+)", lines[-1])}
    rows.append((tag, vals))
cols = ["frames","gpu","post","sky","solid","traversal","cpu_update","cpu_record",
        "gpu_median","gpu_p95","cpu_update_median","cpu_record_median"]
with (out / "summary.csv").open("w", newline="") as f:
    w = csv.writer(f)
    w.writerow(["case"] + cols)
    for tag, vals in rows:
        w.writerow([tag] + [f"{vals.get(c,0.0):.4f}" for c in cols])
with (out / "summary.md").open("w") as f:
    f.write("# Phase 9 GPU performance matrix\n\n")
    f.write("Maximum graphics quality, Radeon 680M host; per-frame engine timestamp means/medians (ms), host-dependent.\n\n")
    f.write("| Case | Resolution | Frames | GPU | GPU median | GPU p95 | Post | Sky | Solid | CPU update | CPU record |\n")
    f.write("|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|\n")
    for tag, v in rows:
        f.write(f"| {tag} | 1280x720 | {int(v.get('frames',0))} | {v.get('gpu',0):.3f} | "
                f"{v.get('gpu_median',0):.3f} | {v.get('gpu_p95',0):.3f} | "
                f"{v.get('post',0):.3f} | {v.get('sky',0):.3f} | "
                f"{v.get('solid',0):.3f} | {v.get('cpu_update',0):.3f} | "
                f"{v.get('cpu_record',0):.3f} |\n")
print((out / "summary.md").read_text())
PY
