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
    mkdir -p "$OUT/gpu"
    echo "GPU lab capture runs are defined by the scene/capture script; ensure bin/app and display."
fi
echo "PASS: weather lab CPU/static checks"
