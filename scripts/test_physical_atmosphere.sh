#!/usr/bin/env bash
# Phase 9 visual acceptance sweep: physically based sky/atmosphere, volumetric
# clouds, cloud shadows, terrain-aware fog, rain/snow visibility, weather
# presets, Open World scene integration and atmospheric debug views.
#
# Every case runs the real application through the sanctioned headless path
# (VULKAN_BENCH_EXIT_AFTER) at Maximum graphics quality, writes a screenshot and
# a log, and asserts validation-clean execution plus pixel-level A/B changes.
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="logs/physical-atmosphere-sky-volumetrics"
RUNTIME="$OUT/runtime"
SCENES="$OUT/scenes"
mkdir -p "$RUNTIME" "$SCENES"

BIN="./bin/app"
FRAMES="${PHASE9_FRAMES:-3}"
DIFF="python3 scripts/png_diff.py"

make shaders > "$OUT/shaders.log" 2>&1 || {
    echo "FAIL: shader compilation failed" >&2; tail -40 "$OUT/shaders.log" >&2; exit 1; }
if grep -qi "error:" "$OUT/shaders.log"; then
    echo "FAIL: shader compilation errors" >&2; grep -i "error:" "$OUT/shaders.log" | head -20 >&2; exit 1
fi
if [ ! -x "$BIN" ]; then
    echo "FAIL: $BIN missing — run 'make -j8 debug' first" >&2; exit 1
fi

# Generate deterministic Open World scene variants from the checked-in
# open-world.vkscene document: climate enabled, weather profile disabled so
# the spatial climate weather state drives the existing preset/precipitation
# path directly, forest disabled for fast repeatable background captures.
python3 - "$SCENES" <<'PY'
import json, pathlib, sys
out = pathlib.Path(sys.argv[1])
# Main scene copy with the weather profile disabled so headless VULKAN_SUN
# overrides remain authoritative for sunrise/sunset/night captures.
main_doc = json.load(open("assets/scenes/main.vkscene"))
main_doc["weatherProfile"] = {"enabled": False}
json.dump(main_doc, open(out / "main-atmosphere.vkscene", "w"), indent=2)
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
variants = {
    "clear": ("Clear", {}),
    "fog": ("Fog", {"humidityBaseline": 0.94, "cloudCoverage": 0.35, "windIntensity": 2.0}),
    "overcast": ("Overcast", {"cloudCoverage": 0.95, "humidityBaseline": 0.75}),
    "rain": ("HeavyRain", {"humidityBaseline": 0.92, "precipitationIntensity": 1.8,
                           "cloudCoverage": 0.95, "windIntensity": 12.0}),
    "snow": ("Snow", {"baseTemperatureC": -4.0, "precipitationIntensity": 1.2,
                      "cloudCoverage": 0.80}),
}
for name, (state, override) in variants.items():
    d = json.loads(json.dumps(src))
    c = dict(base); c.update(override); c["weatherState"] = state
    d["terrainConfiguration"]["climate"] = c
    d["sceneConfiguration"]["forest"]["enabled"] = False
    d["weatherProfile"] = {"enabled": False}
    d["metadata"]["name"] = f"Physical Atmosphere Open World ({state})"
    json.dump(d, open(out / f"open-world-{name}.vkscene", "w"), indent=2)
PY

run_case() {
    local name="$1"; local frames="$2"; shift 2
    echo
    echo "=== Phase 9 case: ${name} ==="
    local log="$RUNTIME/${name}.log"
    local png="$RUNTIME/${name}.png"
    (
        cd bin
        rm -f screenshot.png
        env VULKAN_HIDE_UI=1 VULKAN_GRAPHICS_QUALITY=maximum \
            VULKAN_CAMERA_PATH=static VULKAN_BENCH_REPORT=1 \
            VULKAN_WINDOW_WIDTH=1280 VULKAN_WINDOW_HEIGHT=720 \
            VULKAN_BENCH_EXIT_AFTER="$frames" "$@" \
            timeout 1500 ./app > "../$log" 2>&1
    ) || { echo "FAIL: ${name} exited non-zero (see ${log})" >&2; exit 1; }
    if grep -nE 'Validation Error|VUID-|ERROR: |DEVICE_LOST|device lost' "$log" >/dev/null; then
        echo "FAIL: validation/device error in ${name}" >&2
        grep -nE 'Validation Error|VUID-|ERROR: |DEVICE_LOST|device lost' "$log" | head -20 >&2
        exit 1
    fi
    if ! grep -qE '\[MyApp\] atmosphere: enabled=' "$log"; then
        echo "FAIL: atmosphere settings never reached the renderer in ${name}" >&2
        exit 1
    fi
    if [ ! -f bin/screenshot.png ]; then
        echo "FAIL: no exit screenshot for ${name}" >&2; exit 1
    fi
    cp bin/screenshot.png "$png"
    echo "ok: ${name} ($(grep '\[Bench\]' "$log" | tail -1 || true))"
}

# ── 1. Representative sky/lighting/weather scenes ───────────────────────────
COMMON_MAIN=(VULKAN_SCENE="../$SCENES/main-atmosphere.vkscene" VULKAN_CLOUDS=1 VULKAN_ATMOSPHERE_QUALITY=high)
run_case clear_day "$FRAMES" "${COMMON_MAIN[@]}" \
    VULKAN_SUN=210,-35 VULKAN_CAMERA=-512,2048,0,0,-12,0
run_case sunrise "$FRAMES" "${COMMON_MAIN[@]}" \
    VULKAN_SUN=90,-4 VULKAN_SKY_WARMTH=0.6 VULKAN_CAMERA=-512,2048,0,0,-12,0
run_case sunset "$FRAMES" "${COMMON_MAIN[@]}" \
    VULKAN_SUN=270,-4 VULKAN_SKY_WARMTH=0.6 VULKAN_CAMERA=-512,2048,0,0,-12,0
run_case night "$FRAMES" VULKAN_SCENE="../$SCENES/main-atmosphere.vkscene" \
    VULKAN_CLOUDS=0 VULKAN_ATMOSPHERE_QUALITY=high VULKAN_SUN=300,35 \
    VULKAN_SKY_MAP=1 VULKAN_CAMERA=-512,2048,0,0,-12,0

OW_BASE=(VULKAN_ATMOSPHERE_QUALITY=high VULKAN_NO_VEG=1 VULKAN_CLOUDS=1)
run_case mountain_landscape "$FRAMES" "${OW_BASE[@]}" \
    VULKAN_SCENE="../$SCENES/open-world-clear.vkscene" VULKAN_SUN=210,-25
run_case foggy_valley "$FRAMES" "${OW_BASE[@]}" \
    VULKAN_SCENE="../$SCENES/open-world-fog.vkscene" VULKAN_SUN=210,-12 \
    VULKAN_FOG_DENSITY=0.00015 VULKAN_LOCAL_FOG_DENSITY=0.0010
run_case overcast "$FRAMES" "${OW_BASE[@]}" \
    VULKAN_SCENE="../$SCENES/open-world-overcast.vkscene" VULKAN_SUN=210,-20
run_case heavy_rain 6 "${OW_BASE[@]}" \
    VULKAN_SCENE="../$SCENES/open-world-rain.vkscene" VULKAN_SUN=210,-15
run_case snowfall 5 "${OW_BASE[@]}" \
    VULKAN_SCENE="../$SCENES/open-world-snow.vkscene" VULKAN_SUN=210,-15

# ── 2. Debug views (atmosphere scattering, cloud density/shadow, fog density,
#        extinction, precipitation density) ─────────────────────────────────
run_case debug_atmosphere_scattering 2 \
    VULKAN_SCENE="../$SCENES/main-atmosphere.vkscene" \
    VULKAN_CLOUDS=1 VULKAN_ATMOSPHERE_QUALITY=high VULKAN_SUN=210,-35 \
    VULKAN_DEBUG_MODE=168 VULKAN_CAMERA=-512,2048,0,0,-12,0
run_case debug_fog_density 2 VULKAN_SCENE="../$SCENES/open-world-fog.vkscene" \
    VULKAN_ATMOSPHERE_QUALITY=high VULKAN_NO_VEG=1 VULKAN_CLOUDS=1 \
    VULKAN_SUN=210,-12 VULKAN_DEBUG_MODE=169
run_case debug_atmosphere_extinction 2 \
    VULKAN_SCENE="../$SCENES/main-atmosphere.vkscene" \
    VULKAN_CLOUDS=1 VULKAN_ATMOSPHERE_QUALITY=high VULKAN_SUN=210,-35 \
    VULKAN_DEBUG_MODE=170 VULKAN_CAMERA=-512,2048,0,0,-12,0
run_case debug_precipitation_density 2 VULKAN_SCENE="../$SCENES/open-world-rain.vkscene" \
    VULKAN_ATMOSPHERE_QUALITY=high VULKAN_NO_VEG=1 VULKAN_CLOUDS=1 \
    VULKAN_SUN=210,-15 VULKAN_DEBUG_MODE=171
run_case debug_cloud_density 2 \
    VULKAN_SCENE="../$SCENES/main-atmosphere.vkscene" \
    VULKAN_CLOUDS=1 VULKAN_ATMOSPHERE_QUALITY=high VULKAN_SUN=210,-35 \
    VULKAN_DEBUG_MODE=45 VULKAN_CAMERA=-512,2048,0,0,-12,0
run_case debug_cloud_shadows 2 VULKAN_SCENE="../$SCENES/open-world-clear.vkscene" \
    VULKAN_ATMOSPHERE_QUALITY=high VULKAN_NO_VEG=1 VULKAN_CLOUDS=1 \
    VULKAN_SUN=210,-25 VULKAN_DEBUG_MODE=47

# ── 3. Pixel A/B assertions ─────────────────────────────────────────────────
echo
echo "=== pixel assertions ==="
diff_pct() { $DIFF "$1" "$2" | sed -n 's/.*differing=\([0-9.]*\).*/\1/p'; }
assert_diff() {
    local a="$1" b="$2" threshold="$3" label="$4"
    local d; d=$(diff_pct "$RUNTIME/$a.png" "$RUNTIME/$b.png")
    if ! awk -v d="$d" -v t="$threshold" 'BEGIN{exit !(d > t)}'; then
        echo "FAIL: ${label} changed only ${d}% of pixels (need >${threshold}%)" >&2; exit 1
    fi
    echo "ok: ${label}: ${d}% pixels differ"
}

assert_diff clear_day sunrise 5 "sunrise changes sky/lighting"
assert_diff clear_day sunset 5 "sunset changes sky/lighting"
assert_diff clear_day night 10 "night changes sky/lighting"
assert_diff mountain_landscape foggy_valley 1 "terrain fog changes the valley frame"
assert_diff mountain_landscape overcast 1 "overcast weather changes the frame"
assert_diff overcast heavy_rain 1 "heavy rain changes the frame"
assert_diff overcast snowfall 1 "snowfall changes the frame"
assert_diff clear_day debug_atmosphere_scattering 20 "scattering debug view differs"
assert_diff clear_day debug_atmosphere_extinction 20 "extinction debug view differs"
assert_diff foggy_valley debug_fog_density 5 "fog debug view differs"
assert_diff heavy_rain debug_precipitation_density 5 "precipitation debug view differs"
assert_diff clear_day debug_cloud_density 20 "cloud density debug view differs"
assert_diff mountain_landscape debug_cloud_shadows 10 "cloud shadow debug view differs"

# Save a compact summary table of the benchmark lines when available.
{
    echo "case,gpu_ms,post_ms,sky_ms,cpu_update_ms,cpu_record_ms"
    for log in "$RUNTIME"/*.log; do
        name=$(basename "$log" .log)
        line=$(grep '\[Bench\] frames=' "$log" | tail -1 || true)
        [ -z "$line" ] && continue
        gpu=$(sed -n 's/.*gpu=\([0-9.]*\).*/\1/p' <<< "$line")
        post=$(sed -n 's/.*post=\([0-9.]*\).*/\1/p' <<< "$line")
        sky=$(sed -n 's/.*sky=\([0-9.]*\).*/\1/p' <<< "$line")
        cpuu=$(sed -n 's/.*cpu_update=\([0-9.]*\).*/\1/p' <<< "$line")
        cpur=$(sed -n 's/.*cpu_record=\([0-9.]*\).*/\1/p' <<< "$line")
        echo "$name,$gpu,$post,$sky,$cpuu,$cpur"
    done
} > "$OUT/runtime/summary.csv"

echo
echo "All Phase 9 visual cases passed (validation-clean)."
echo "Screenshots + logs: $RUNTIME/"
