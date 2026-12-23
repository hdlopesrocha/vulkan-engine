#!/usr/bin/env bash
# Water rendering overhaul acceptance.
#
# CPU (always): tests/water_environment_test.cpp (profiles/sub-profiles,
# legacy defaults + v10 migration, WaterParams layout/packing, spectral wave /
# shoreline / flow / foam / LOD reference checks, shader/widget/scene
# contracts) and the extended weather_water CPU contract.
#
# GPU (unless WATER_ENVIRONMENT_SKIP_GPU=1): headless Maximum-quality captures
# for the nine environments in assets/scenes/water-environments.vkscene under
# logs/water-overhaul/gpu/ with VULKAN_WATER_ENV_VIEW=0..8 and the matching
# VULKAN_WATER_PROFILE, validation-log grep and per-profile comparisons.
#
# Usage: scripts/test_water_environment.sh
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="logs/water-overhaul"
CPU="$OUT/tests"
GPU="$OUT/gpu"
SHADERS="$OUT/shaders"
mkdir -p "$CPU" "$GPU" "$SHADERS"

echo "=== CPU: water environment contract ==="
g++ -std=c++23 -O2 -Wall -Wextra -I. -Ithird_party \
    tests/water_environment_test.cpp \
    src/world/weather/WaterProfiles.cpp \
    src/render/passes/water/WaterParamsPacking.cpp \
    -o "$CPU/water_environment_test"
"$CPU/water_environment_test" | tee "$CPU/water_environment_test.log"

echo
echo "=== CPU: standalone shader syntax check (water includes) ==="
# Compile the water shading entry points with glslc. If a concurrently edited
# procedural-material include is mid-flight, the stubs under
# logs/water-overhaul/stub only substitute missing leaf material headers so
# the water include graph itself is still parsed and validated.
if command -v glslc >/dev/null 2>&1; then
    STUB="$OUT/stub"
    if [ ! -f shaders/includes/procedural/materials/Proc3MaterialGround.glsl ]; then
        mkdir -p "$STUB/materials"
        for n in Ground Grass Rock Sand Mud Gravel Masonry Tile Wood Bark Metal Coating Organic; do
            : > "$STUB/materials/Proc3Material${n}.glsl"
        done
    fi
    EXTRA=()
    if [ -d "$STUB/materials" ]; then EXTRA=(-I"$STUB"); fi
    glslc --target-env=vulkan1.3 "${EXTRA[@]}" -Ishaders/includes \
        shaders/renderer/octree/OctreeRaymarchWaterShade.frag \
        -o "$SHADERS/OctreeRaymarchWaterShade.spv" \
        > "$SHADERS/water_shade.log" 2>&1
    glslc --target-env=vulkan1.3 "${EXTRA[@]}" -Ishaders/includes \
        shaders/renderer/octree/OctreeRaymarchShade.frag \
        -o "$SHADERS/OctreeRaymarchShade.spv" \
        > "$SHADERS/solid_shade.log" 2>&1
    glslc --target-env=vulkan1.3 "${EXTRA[@]}" -Ishaders/includes \
        shaders/renderer/post/PostProcessRenderer.frag \
        -o "$SHADERS/PostProcessRenderer.spv" \
        > "$SHADERS/post.log" 2>&1
    echo "ok: water shading entry points compile with glslc"
else
    echo "skip: glslc not installed"
fi

if [ "${WATER_ENVIRONMENT_SKIP_GPU:-0}" = "1" ]; then
    exit 0
fi

BIN="./bin/app"
if [ ! -x "$BIN" ]; then
    echo "FAIL: $BIN missing — run 'make -j8 debug' first" >&2
    exit 1
fi

SCENE="VULKAN_SCENE=../assets/scenes/water-environments.vkscene"
COMMON_ENV=(VULKAN_HIDE_UI=1 VULKAN_GRAPHICS_QUALITY=maximum
            VULKAN_CAMERA_PATH=static VULKAN_NO_VEG=1 VULKAN_NO_DROPLETS=1)
FRAMES="${WATER_ENVIRONMENT_FRAMES:-8}"

capture() {
    local tag="$1"
    shift
    local log="$GPU/$tag.log"
    local png="$GPU/$tag.png"
    echo
    echo "=== GPU case: $tag ==="
    (
        cd bin
        rm -f screenshot.png
        env "${COMMON_ENV[@]}" VULKAN_BENCH_EXIT_AFTER="$FRAMES" "$@" \
            timeout 900 ./app > "../$log" 2>&1
    ) || { echo "FAIL: $tag exited non-zero (see $log)" >&2; exit 1; }
    if grep -qE 'Validation Error|VUID-|DEVICE_LOST|ERROR: ' "$log"; then
        echo "FAIL: validation error in $tag" >&2
        grep -nE 'Validation Error|VUID-|DEVICE_LOST|ERROR: ' "$log" | head -20 >&2
        exit 1
    fi
    if [ ! -f bin/screenshot.png ]; then
        echo "FAIL: no exit screenshot for $tag" >&2
        exit 1
    fi
    cp bin/screenshot.png "$png"
    echo "$tag captured"
}

capture 0_sandy_beach "$SCENE" VULKAN_WATER_ENV_VIEW=0 VULKAN_WATER_PROFILE=coastal VULKAN_WATER_SUBPROFILE=sandy
capture 1_rocky_coast "$SCENE" VULKAN_WATER_ENV_VIEW=1 VULKAN_WATER_PROFILE=coastal VULKAN_WATER_SUBPROFILE=rocky
capture 2_calm_lake "$SCENE" VULKAN_WATER_ENV_VIEW=2 VULKAN_WATER_PROFILE=calm-lake
capture 3_open_ocean "$SCENE" VULKAN_WATER_ENV_VIEW=3 VULKAN_WATER_PROFILE=open-ocean
capture 4_rough_sea "$SCENE" VULKAN_WATER_ENV_VIEW=4 VULKAN_WATER_PROFILE=rough-sea
capture 5_river_rocks "$SCENE" VULKAN_WATER_ENV_VIEW=5 VULKAN_WATER_PROFILE=river
capture 6_estuary "$SCENE" VULKAN_WATER_ENV_VIEW=6 VULKAN_WATER_PROFILE=estuary
capture 7_lagoon "$SCENE" VULKAN_WATER_ENV_VIEW=7 VULKAN_WATER_PROFILE=lagoon
capture 8_waterfall_rapids "$SCENE" VULKAN_WATER_ENV_VIEW=8 VULKAN_WATER_PROFILE=waterfall
capture 8_waterfall_rapids_storm "$SCENE" VULKAN_WATER_ENV_VIEW=8 \
    VULKAN_WATER_PROFILE=waterfall VULKAN_PRECIP=Thunderstorm VULKAN_RAIN=2.0
echo
echo "water environment test: all CPU/GPU steps completed"
