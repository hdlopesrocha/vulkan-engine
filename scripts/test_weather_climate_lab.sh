#!/usr/bin/env bash
# Phase 7 Weather & Climate Laboratory acceptance (CPU + static + GPU opt-in).
set -euo pipefail
cd "$(dirname "$0")/.."
OUT="logs/weather-lab"
mkdir -p "$OUT/cpu" "$OUT/shaders"
echo "=== CPU: weather lab contract ==="
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/weather_lab_test.cpp \
    src/world/weather/WeatherLabModel.cpp \
    src/world/weather/WeatherRegion.cpp \
    src/world/weather/WeatherRegionType.cpp \
    src/world/weather/WeatherEvolution.cpp \
    src/world/weather/WeatherEvolutionSettings.cpp \
    src/world/weather/WeatherEvolutionStage.cpp \
    src/world/weather/WeatherEvolutionMode.cpp \
    src/world/weather/WeatherScenario.cpp \
    src/world/weather/CloudDynamicsSettings.cpp \
    src/core/io/DocumentJson.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    -o "$OUT/cpu/weather_lab_test"
"$OUT/cpu/weather_lab_test" | tee "$OUT/cpu/weather_lab_test.log"
if command -v glslc >/dev/null 2>&1; then
    echo "=== static: shader compilation ==="
    for shader in shaders/renderer/sky/SkyRenderer.frag \
                  shaders/renderer/sky/SkyRendererEquirect.frag \
                  shaders/renderer/post/PostProcessRenderer.frag; do
        glslc --target-env=vulkan1.3 -Ishaders/includes -Ishaders "$shader" \
            -o "$OUT/shaders/$(echo "$shader" | tr '/' '_').spv"
        echo "  OK $shader"
    done
fi
if [ "${WEATHER_LAB_RUN_GPU:-0}" = "1" ]; then
    BIN="./bin/app"
    [ -x "$BIN" ] || { echo "FAIL: $BIN missing — build first" >&2; exit 1; }
    GPU="$OUT/gpu"
    mkdir -p "$GPU"
    FRAMES="${WEATHER_LAB_FRAMES:-3}"
    STATS="python3 scripts/png_region_stats.py"
    capture() {
        local tag="$1"; shift
        local log="$GPU/$tag.log"
        local png="$GPU/$tag.png"
        echo "=== GPU: $tag ==="
        (
            cd bin
            rm -f screenshot.png
            env VULKAN_HIDE_UI=1 VULKAN_GRAPHICS_QUALITY=maximum \
                VULKAN_SCENE=../assets/scenes/surface-water-weather.vkscene \
                VULKAN_CLOUDS=1 VULKAN_CLOUD_TIME=0 VULKAN_CLOUD_COVERAGE=0.55 \
                VULKAN_NO_VEG=1 VULKAN_NO_TREES=1 VULKAN_NO_PLANTS=1 VULKAN_NO_VIDEO=1 \
                VULKAN_BENCH_EXIT_AFTER="$FRAMES" "$@" \
                timeout 900 ./app > "../$log" 2>&1
        ) || { echo "FAIL: $tag exited non-zero (see $log)" >&2; exit 1; }
        if grep -qE 'Validation Error|VUID-|DEVICE_LOST|ERROR: ' "$log"; then
            echo "FAIL: validation error in $tag" >&2
            grep -nE 'Validation Error|VUID-|DEVICE_LOST|ERROR: ' "$log" | head -20 >&2
            exit 1
        fi
        [ -f bin/screenshot.png ] || { echo "FAIL: no screenshot for $tag" >&2; exit 1; }
        cp bin/screenshot.png "$png"
        echo "$tag: $($STATS "$png" 0 0 1 1 2>/dev/null | head -1 || true)"
    }

    SCENE_ENV=(VULKAN_GRAPHICS_QUALITY=maximum VULKAN_WEATHER_SCENARIO=fair-cumulus
               VULKAN_WEATHER_EVOLUTION_WARMUP=40
               VULKAN_SIM_PAUSED=1 VULKAN_PRECIP=NoRain
               VULKAN_CAMERA="0,34,78,180,35,0")
    capture lab_control "${SCENE_ENV[@]}"
    capture lab_low "${SCENE_ENV[@]}" VULKAN_WEATHER_LAB=low
    capture lab_front "${SCENE_ENV[@]}" VULKAN_WEATHER_EVOLUTION_WARMUP=60 \
        VULKAN_WEATHER_LAB=front
    capture lab_storm "${SCENE_ENV[@]}" VULKAN_WEATHER_LAB=storm
    capture lab_convective "${SCENE_ENV[@]}" VULKAN_WEATHER_EVOLUTION=assisted \
        VULKAN_WEATHER_LAB=convective
    capture lab_override "${SCENE_ENV[@]}" \
        VULKAN_WEATHER_EVOLUTION=direct-override VULKAN_WEATHER_LAB=combined \
        VULKAN_WEATHER_EVOLUTION_WARMUP=12
    capture lab_surface_storm "${SCENE_ENV[@]}" VULKAN_WEATHER_LAB=storm \
        VULKAN_PRECIP=Storm VULKAN_RAIN=1.5 VULKAN_SURFACE_WATER=1 \
        VULKAN_CAMERA="0,34,78,0,-22,0"

    # Persistence + deterministic replay: save before warm-up, then load the
    # scenario and replay the identical warm-up; images must match.
    SAVE_PATH="$(cd "$OUT/gpu" && pwd)/lab_scenario.vkweatherlab"
    rm -f "$SAVE_PATH"
    capture lab_save_replay VULKAN_GRAPHICS_QUALITY=maximum \
        VULKAN_WEATHER_SCENARIO=fair-cumulus \
        VULKAN_WEATHER_EVOLUTION_WARMUP=40 \
        VULKAN_SIM_PAUSED=1 VULKAN_PRECIP=NoRain \
        VULKAN_WEATHER_LAB=storm \
        VULKAN_WEATHER_LAB_SAVE="$SAVE_PATH" \
        VULKAN_CAMERA="0,34,78,180,35,0"
    [ -s "$SAVE_PATH" ] || { echo "FAIL: lab save file not written" >&2; exit 1; }
    capture lab_load_replay VULKAN_GRAPHICS_QUALITY=maximum \
        VULKAN_WEATHER_SCENARIO=fair-cumulus \
        VULKAN_WEATHER_EVOLUTION_WARMUP=40 \
        VULKAN_SIM_PAUSED=1 VULKAN_PRECIP=NoRain \
        VULKAN_WEATHER_LAB_LOAD="$SAVE_PATH" \
        VULKAN_CAMERA="0,34,78,180,35,0"

    echo "=== GPU assertions ==="
    FAIL=0
    fail() { echo "FAIL: $*" >&2; FAIL=1; }
    if [ -f scripts/png_diff.py ]; then
        DIFF="python3 scripts/png_diff.py"
        d=$($DIFF "$GPU/lab_control.png" "$GPU/lab_low.png" | sed -n 's/.*differing=\([0-9.]*\).*/\1/p')
        awk -v d="${d:-0}" 'BEGIN{exit !(d > 0.02)}' || fail "low-pressure lab region did not change image (${d:-0}%)"
        echo "ok: low-pressure lab region differs from control (${d:-0}%)"
        d=$($DIFF "$GPU/lab_control.png" "$GPU/lab_storm.png" | sed -n 's/.*differing=\([0-9.]*\).*/\1/p')
        awk -v d="${d:-0}" 'BEGIN{exit !(d > 0.02)}' || fail "storm lab region did not change image (${d:-0}%)"
        echo "ok: storm lab region differs from control (${d:-0}%)"
        d=$($DIFF "$GPU/lab_storm.png" "$GPU/lab_save_replay.png" | sed -n 's/.*differing=\([0-9.]*\).*/\1/p')
        awk -v d="${d:-0}" 'BEGIN{exit !(d < 0.01)}' || fail "save run diverged from lab_storm (${d:-0}%)"
        d=$($DIFF "$GPU/lab_storm.png" "$GPU/lab_load_replay.png" | sed -n 's/.*differing=\([0-9.]*\).*/\1/p')
        awk -v d="${d:-0}" 'BEGIN{exit !(d < 0.01)}' || fail "load replay diverged from lab_storm (${d:-0}%)"
        echo "ok: save/load deterministic replay matches (diff ${d:-0}%)"
    fi
    [ "$FAIL" = "1" ] && { echo "FAIL: weather lab GPU checks failed" >&2; exit 1; }
fi
echo "PASS: weather lab CPU/static checks"
