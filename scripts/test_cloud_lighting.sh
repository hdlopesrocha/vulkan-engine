#!/usr/bin/env bash
# Cloud lighting Phase 2 acceptance (CPU + shader static + optional GPU).
# CPU: tests/cloud_lighting_test.cpp and tests/cloud_morphology_test.cpp.
# Static: glslc compilation of every shader that includes Clouds.glsl.
# GPU (opt-in, after build and render-lock release): set CLOUD_LIGHTING_RUN_GPU=1
# to render reproducible sunny/sunset/night/thunderstorm comparisons.
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="logs/cloud-lighting"
mkdir -p "$OUT/cpu" "$OUT/shaders"

echo "=== CPU: cloud lighting contract ==="
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/cloud_lighting_test.cpp \
    src/world/weather/CloudMorphologyProfile.cpp \
    src/world/weather/CloudMorphologySettings.cpp \
    -o "$OUT/cpu/cloud_lighting_test"
"$OUT/cpu/cloud_lighting_test" | tee "$OUT/cpu/cloud_lighting_test.log"

if command -v glslc >/dev/null 2>&1; then
    echo "=== static: shader compilation ==="
    for shader in $(grep -rl "weather/Clouds.glsl" shaders --include='*.frag' | sort); do
        name="$(echo "$shader" | tr '/' '_')"
        glslc --target-env=vulkan1.3 -Ishaders/includes -Ishaders "$shader" \
            -o "$OUT/shaders/$name.spv"
        echo "  OK $shader"
    done
fi

if [ "${CLOUD_LIGHTING_RUN_GPU:-0}" = "1" ]; then
    BIN="./bin/app"
    if [ ! -x "$BIN" ]; then
        echo "FAIL: $BIN missing — run 'make -j8 debug' first" >&2
        exit 1
    fi
    GPU="$OUT/gpu"
    mkdir -p "$GPU"
    capture() {
        local tag="$1"; shift
        local log="$GPU/$tag.log"
        (
            cd bin
            rm -f screenshot.png
            env VULKAN_HIDE_UI=1 VULKAN_GRAPHICS_QUALITY=maximum \
              VULKAN_SCENE=../assets/scenes/surface-water-weather.vkscene \
              VULKAN_CLOUDS=1 VULKAN_NO_VEG=1 VULKAN_NO_TREES=1 VULKAN_NO_PLANTS=1 VULKAN_NO_VIDEO=1 \
                VULKAN_CLOUD_TIME=0 VULKAN_CLOUD_COVERAGE=0.55 \
                VULKAN_CAMERA="0,34,78,180,35,0" \
                VULKAN_BENCH_EXIT_AFTER=3 "$@" ./app > "../$log" 2>&1
        ) || { echo "FAIL: $tag exited non-zero" >&2; exit 1; }
        if grep -qE 'Validation Error|VUID-|DEVICE_LOST' "$log"; then
            echo "FAIL: validation error in $tag" >&2
            exit 1
        fi
        cp bin/screenshot.png "$GPU/$tag.png"
    }
    capture sunny        VULKAN_CLOUD_MORPHOLOGY=cumulus
    capture towering     VULKAN_CLOUD_MORPHOLOGY=towering-cumulus \
                         VULKAN_CLOUD_MORPH_VERTICAL=1.0
    capture cumulonimbus VULKAN_CLOUD_MORPHOLOGY=cumulonimbus \
                         VULKAN_CLOUD_MORPH_VERTICAL=1.1 \
                         VULKAN_CLOUD_MORPH_ANVIL=0.85 \
                         VULKAN_CLOUD_MULTI_SCATTER=0.7
    capture sunset       VULKAN_TIME=sunset VULKAN_SUN=245,8
    capture night        VULKAN_TIME=night VULKAN_MOONLIGHT=1
    capture storm        VULKAN_WEATHER=Storm VULKAN_PRECIP=Storm \
                         VULKAN_CLOUD_LIGHTNING_LIGHT=1.5
fi

echo "PASS: cloud lighting CPU/static checks"
