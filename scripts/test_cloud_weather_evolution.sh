#!/usr/bin/env bash
# Dynamic weather and cloud evolution Phase 3 acceptance (CPU + static + GPU opt-in).
set -euo pipefail
cd "$(dirname "$0")/.."
OUT="logs/cloud-weather"
mkdir -p "$OUT/cpu" "$OUT/shaders"
echo "=== CPU: dynamic weather/cloud evolution contract ==="
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/cloud_weather_evolution_test.cpp \
    src/world/weather/WeatherEvolution.cpp \
    src/world/weather/WeatherEvolutionSettings.cpp \
    src/world/weather/WeatherEvolutionStage.cpp \
    src/world/weather/WeatherEvolutionMode.cpp \
    src/world/weather/WeatherScenario.cpp \
    src/world/weather/CloudDynamicsSettings.cpp \
    -o "$OUT/cpu/cloud_weather_evolution_test"
"$OUT/cpu/cloud_weather_evolution_test" | tee "$OUT/cpu/cloud_weather_evolution_test.log"
if command -v glslc >/dev/null 2>&1; then
    echo "=== static: shader compilation ==="
    for shader in $(grep -rl "weather/Clouds.glsl" shaders --include='*.frag' | sort); do
        glslc --target-env=vulkan1.3 -Ishaders/includes -Ishaders "$shader" \
            -o "$OUT/shaders/$(echo "$shader" | tr '/' '_').spv"
        echo "  OK $shader"
    done
fi
if [ "${CLOUD_WEATHER_RUN_GPU:-0}" = "1" ]; then
    BIN="./bin/app"
    [ -x "$BIN" ] || { echo "FAIL: $BIN missing — build first" >&2; exit 1; }
    mkdir -p "$OUT/gpu"
    capture() {
        local tag="$1"; shift
        local log="$OUT/gpu/$tag.log"
        ( cd bin; rm -f screenshot.png
          env VULKAN_HIDE_UI=1 VULKAN_GRAPHICS_QUALITY=maximum \
              VULKAN_SCENE=../assets/scenes/surface-water-weather.vkscene \
              VULKAN_CLOUDS=1 VULKAN_NO_VEG=1 VULKAN_NO_TREES=1 VULKAN_NO_PLANTS=1 VULKAN_NO_VIDEO=1 \
              VULKAN_CLOUD_TIME=0 VULKAN_CLOUD_COVERAGE=0.55 \
              VULKAN_CAMERA="0,34,78,180,35,0" VULKAN_BENCH_EXIT_AFTER=3 \
              "$@" ./app > "../$log" 2>&1 ) || { echo "FAIL: $tag" >&2; exit 1; }
        grep -qE 'Validation Error|VUID-|DEVICE_LOST' "$log" && { echo "FAIL: validation $tag" >&2; exit 1; }
        cp bin/screenshot.png "$OUT/gpu/$tag.png"
    }
    capture clear   VULKAN_WEATHER_SCENARIO=clear VULKAN_WEATHER_EVOLUTION_WARMUP=10
    capture fair    VULKAN_WEATHER_SCENARIO=fair-cumulus VULKAN_WEATHER_EVOLUTION_WARMUP=40
    capture tower   VULKAN_WEATHER_SCENARIO=developing-thunderstorms VULKAN_WEATHER_EVOLUTION_WARMUP=60
    capture storm   VULKAN_WEATHER_SCENARIO=mature-thunderstorm VULKAN_WEATHER_EVOLUTION_WARMUP=20
    capture clearing VULKAN_WEATHER_SCENARIO=clearing-after-rain VULKAN_WEATHER_EVOLUTION_WARMUP=30
    capture front   VULKAN_WEATHER_SCENARIO=incoming-cold-front VULKAN_WEATHER_EVOLUTION_WARMUP=120
fi
echo "PASS: dynamic weather/cloud evolution CPU/static checks"
