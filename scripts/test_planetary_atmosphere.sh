#!/usr/bin/env bash
# Phase 4 planetary atmosphere/sky acceptance (CPU + shader static + GPU opt-in).
set -euo pipefail
cd "$(dirname "$0")/.."
OUT="logs/planetary-atmosphere"
mkdir -p "$OUT/cpu" "$OUT/shaders"
echo "=== CPU: planetary atmosphere contract ==="
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/planetary_atmosphere_test.cpp \
    src/world/weather/AtmosphereScaleMode.cpp \
    src/world/weather/AtmosphereLut.cpp \
    -o "$OUT/cpu/planetary_atmosphere_test"
"$OUT/cpu/planetary_atmosphere_test" | tee "$OUT/cpu/planetary_atmosphere_test.log"
if command -v glslc >/dev/null 2>&1; then
    echo "=== static: shader compilation ==="
    for shader in shaders/renderer/sky/SkyRenderer.frag \
                  shaders/renderer/sky/SkyRendererEquirect.frag \
                  shaders/renderer/post/PostProcessRenderer.frag \
                  shaders/renderer/sdf/SdfRenderer.frag; do
        glslc --target-env=vulkan1.3 -Ishaders/includes -Ishaders "$shader" \
            -o "$OUT/shaders/$(echo "$shader" | tr '/' '_').spv"
        echo "  OK $shader"
    done
fi
if [ "${PLANETARY_ATMOSPHERE_RUN_GPU:-0}" = "1" ]; then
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
    capture local_clear VULKAN_ATMOSPHERE_MODE=local \
        VULKAN_CAMERA="0,34,78,180,35,0"
    capture planet_clear VULKAN_ATMOSPHERE_MODE=planet \
        VULKAN_CAMERA="0,34,78,180,35,0"
    capture planet_hazy VULKAN_ATMOSPHERE_MODE=planet \
        VULKAN_ATMOSPHERE_AEROSOL=2.5 VULKAN_ATMOSPHERE_VISIBILITY=8 \
        VULKAN_CAMERA="0,34,78,180,35,0"
    capture planet_sunset VULKAN_ATMOSPHERE_MODE=planet \
        VULKAN_TIME=sunset VULKAN_SUN=245,6 \
        VULKAN_CAMERA="0,34,78,180,35,0"
    capture planet_high VULKAN_ATMOSPHERE_MODE=planet \
        VULKAN_CAMERA="0,45000,0,180,-15,0"
    capture planet_space VULKAN_ATMOSPHERE_MODE=planet \
        VULKAN_CAMERA="0,150000,0,180,-20,0"
fi
echo "PASS: planetary atmosphere CPU/static checks"
