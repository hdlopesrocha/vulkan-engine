#!/usr/bin/env bash
# Phase 6 cloud/world environmental interaction acceptance (CPU + static + GPU opt-in).
set -euo pipefail
cd "$(dirname "$0")/.."
OUT="logs/cloud-environment"
mkdir -p "$OUT/cpu" "$OUT/shaders"
echo "=== CPU: cloud/world interaction contract ==="
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/cloud_world_interaction_test.cpp \
    src/world/weather/WeatherEvolution.cpp \
    src/world/weather/WeatherEvolutionSettings.cpp \
    src/world/weather/WeatherEvolutionStage.cpp \
    src/world/weather/WeatherEvolutionMode.cpp \
    src/world/weather/WeatherScenario.cpp \
    src/world/weather/CloudDynamicsSettings.cpp \
    -o "$OUT/cpu/cloud_world_interaction_test"
"$OUT/cpu/cloud_world_interaction_test" | tee "$OUT/cpu/cloud_world_interaction_test.log"
if command -v glslc >/dev/null 2>&1; then
    echo "=== static: shader compilation ==="
    for shader in $(grep -rl "weather/Clouds.glsl" shaders --include='*.frag' | sort) \
                  shaders/computation/weather/SurfaceWaterAccumulate.comp \
                  shaders/computation/weather/RainParticles.comp \
                  shaders/computation/weather/SurfaceWaterGround.comp; do
        glslc --target-env=vulkan1.3 -Ishaders/includes -Ishaders "$shader" \
            -o "$OUT/shaders/$(echo "$shader" | tr '/' '_').spv"
        echo "  OK $shader"
    done
fi
if [ "${CLOUD_WORLD_RUN_GPU:-0}" = "1" ]; then
    BIN="./bin/app"
    [ -x "$BIN" ] || { echo "FAIL: $BIN missing — build first" >&2; exit 1; }
    mkdir -p "$OUT/gpu"
    capture() {
        local tag="$1"; shift
        local log="$OUT/gpu/$tag.log"
        ( cd bin; rm -f screenshot.png
          env VULKAN_HIDE_UI=1 VULKAN_GRAPHICS_QUALITY=maximum VULKAN_GENERATE_SCENE=main VULKAN_CLOUDS=1 \
              VULKAN_CLOUD_TIME=0 VULKAN_CLOUD_COVERAGE=0.55 \
              VULKAN_BENCH_EXIT_AFTER=3 "$@" ./app > "../$log" 2>&1 ) \
            || { echo "FAIL: $tag" >&2; exit 1; }
        grep -qE 'Validation Error|VUID-|DEVICE_LOST' "$log" \
            && { echo "FAIL: validation $tag" >&2; exit 1; }
        cp bin/screenshot.png "$OUT/gpu/$tag.png"
    }
    capture scattered VULKAN_CLOUD_MORPHOLOGY=cumulus \
        VULKAN_CAMERA="-512,80,0,0,2,0"
    capture storm_approach VULKAN_WEATHER_SCENARIO=mature-thunderstorm \
        VULKAN_WEATHER_EVOLUTION_WARMUP=30 \
        VULKAN_CAMERA="-512,80,0,0,2,0"
    capture rain_surface VULKAN_WEATHER_SCENARIO=widespread-rain \
        VULKAN_WEATHER_EVOLUTION_WARMUP=30 \
        VULKAN_SURFACE_WATER=1 VULKAN_CAMERA="-512,80,0,0,2,0"
    capture wet_debug VULKAN_WEATHER_SCENARIO=clearing-after-rain \
        VULKAN_WEATHER_EVOLUTION_WARMUP=30 \
        VULKAN_DEBUG_MODE=114 VULKAN_CAMERA="-512,80,0,0,2,0"
    capture shadow_debug VULKAN_DEBUG_MODE=193 \
        VULKAN_CLOUD_MORPHOLOGY=cumulus VULKAN_CAMERA="-512,80,0,0,2,0"
    capture precip_debug VULKAN_WEATHER_SCENARIO=mature-thunderstorm \
        VULKAN_WEATHER_EVOLUTION_WARMUP=20 \
        VULKAN_DEBUG_MODE=194 VULKAN_CAMERA="-512,80,0,0,2,0"
fi
echo "PASS: cloud/world interaction CPU/static checks"
