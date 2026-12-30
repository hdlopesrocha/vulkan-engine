#!/usr/bin/env bash
# Phase 5 multi-scale cloud LOD acceptance (CPU + shader static + GPU opt-in).
set -euo pipefail
cd "$(dirname "$0")/.."
OUT="logs/cloud-lod"
mkdir -p "$OUT/cpu" "$OUT/shaders"
echo "=== CPU: cloud multi-scale LOD contract ==="
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/cloud_multiscale_lod_test.cpp \
    src/world/weather/CloudMorphologyProfile.cpp \
    src/world/weather/CloudMorphologySettings.cpp \
    -o "$OUT/cpu/cloud_multiscale_lod_test"
"$OUT/cpu/cloud_multiscale_lod_test" | tee "$OUT/cpu/cloud_multiscale_lod_test.log"
if command -v glslc >/dev/null 2>&1; then
    echo "=== static: shader compilation ==="
    for shader in $(grep -rl "weather/Clouds.glsl" shaders --include='*.frag' | sort); do
        glslc --target-env=vulkan1.3 -Ishaders/includes -Ishaders "$shader" \
            -o "$OUT/shaders/$(echo "$shader" | tr '/' '_').spv"
        echo "  OK $shader"
    done
fi
if [ "${CLOUD_LOD_RUN_GPU:-0}" = "1" ]; then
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
              VULKAN_BENCH_EXIT_AFTER=3 "$@" ./app > "../$log" 2>&1 ) \
            || { echo "FAIL: $tag" >&2; exit 1; }
        grep -qE 'Validation Error|VUID-|DEVICE_LOST' "$log" \
            && { echo "FAIL: validation $tag" >&2; exit 1; }
        cp bin/screenshot.png "$OUT/gpu/$tag.png"
    }
    capture close_cumulus VULKAN_CLOUD_MORPHOLOGY=cumulus \
        VULKAN_CAMERA="0,400,78,180,50,0"
    capture cumulonimbus_mid VULKAN_CLOUD_MORPHOLOGY=cumulonimbus \
        VULKAN_CLOUD_MORPH_ANVIL=0.85 VULKAN_CAMERA="0,34,78,180,35,0"
    capture cumulonimbus_far VULKAN_CLOUD_MORPHOLOGY=cumulonimbus \
        VULKAN_CLOUD_MORPH_ANVIL=0.85 VULKAN_CAMERA="0,34,78,180,18,0"
    capture horizon VULKAN_CLOUD_MORPHOLOGY=cumulus \
        VULKAN_CAMERA="0,34,78,180,6,0"
    capture high_alt VULKAN_ATMOSPHERE_MODE=planet \
        VULKAN_CAMERA="0,45000,0,180,-30,0"
    capture space VULKAN_ATMOSPHERE_MODE=planet \
        VULKAN_CAMERA="0,150000,0,180,-40,0"
    capture lod_debug VULKAN_DEBUG_MODE=189 \
        VULKAN_CAMERA="0,34,78,180,35,0"
    capture lod_projected VULKAN_DEBUG_MODE=190 \
        VULKAN_CAMERA="0,34,78,180,35,0"
fi
echo "PASS: cloud multi-scale LOD CPU/static checks"
