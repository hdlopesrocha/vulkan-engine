#!/usr/bin/env bash
# Cloud morphology Phase 1 acceptance (CPU + shader static + optional GPU).
#
# CPU: tests/cloud_morphology_test.cpp (profile parsing/defaults/sanitisation,
#      CloudSettings defaults and appended layout, SkyUniform 1376 B packing,
#      ellipsoid-bound conservative/Lipschitz checks, large-k smooth-union
#      checks, inward-only erosion support contract, shader/widget/serialization
#      source contracts).
# Static: glslc compilation of every real shader that includes Clouds.glsl.
# GPU (opt-in, requires bin/app built and render lock free):
#      CLOUD_MORPH_RUN_GPU=1 runs reproducible old/new comparison captures
#      under logs/cloud-morphology/gpu/ (Cumulus, Towering, Cumulonimbus).
#
# Usage: scripts/test_cloud_morphology.sh
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="logs/cloud-morphology"
mkdir -p "$OUT/cpu" "$OUT/shaders"

echo "=== CPU: cloud morphology contract ==="
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/cloud_morphology_test.cpp \
    src/world/weather/CloudMorphologyProfile.cpp \
    src/world/weather/CloudMorphologySettings.cpp \
    -o "$OUT/cpu/cloud_morphology_test"
"$OUT/cpu/cloud_morphology_test" | tee "$OUT/cpu/cloud_morphology_test.log"

if command -v glslc >/dev/null 2>&1; then
    echo "=== static: shader compilation ==="
    for shader in $(grep -rl "weather/Clouds.glsl" shaders --include='*.frag' | sort); do
        name="$(echo "$shader" | tr '/' '_')"
        glslc --target-env=vulkan1.3 -Ishaders/includes -Ishaders "$shader" \
            -o "$OUT/shaders/$name.spv"
        echo "  OK $shader"
    done
fi

if [ "${CLOUD_MORPH_RUN_GPU:-0}" = "1" ]; then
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
                VULKAN_BENCH_EXIT_AFTER=3 \
                "$@" ./app > "../$log" 2>&1
        ) || { echo "FAIL: $tag exited non-zero" >&2; exit 1; }
        if grep -qE 'Validation Error|VUID-|DEVICE_LOST' "$log"; then
            echo "FAIL: validation error in $tag" >&2
            exit 1
        fi
        cp bin/screenshot.png "$GPU/$tag.png"
    }
    capture cumulus    VULKAN_CLOUD_MORPHOLOGY=cumulus
    capture towering   VULKAN_CLOUD_MORPHOLOGY=towering-cumulus \
                       VULKAN_CLOUD_MORPH_VERTICAL=1.0
    capture cumulonimbus VULKAN_CLOUD_MORPHOLOGY=cumulonimbus \
                         VULKAN_CLOUD_MORPH_VERTICAL=1.1 \
                         VULKAN_CLOUD_MORPH_ANVIL=0.85
fi

echo "PASS: cloud morphology CPU/static checks"
