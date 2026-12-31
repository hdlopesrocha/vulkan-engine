#!/usr/bin/env bash
# Visual-realism acceptance and reproducible headless captures.
#
# CPU part (always): compiles/runs tests/visual_realism_test.cpp (clump field,
# float32 lattice counts, conservative bounds, debug IDs, scene id) and guards
# the flat/procedural octree trace SPIR-V sizes and the new shader includes.
#
# GPU part (unless VISUAL_REALISM_SKIP_GPU=1): runs the dedicated Realism Test
# scene headlessly with deterministic camera/weather overrides, saves the
# default overview plus foam/wetness/snow/clump debug captures, checks logs for
# Vulkan validation errors and scene selection. The first run compiles the flat
# octree pipelines once; later runs reuse the persistent pipeline cache.
#
# Usage:
#   scripts/test_visual_realism.sh
#   VISUAL_REALISM_SKIP_GPU=1 scripts/test_visual_realism.sh
#   REALISM_FRAMES=3 REALISM_VIEW=1 scripts/test_visual_realism.sh
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="${TMPDIR:-/tmp}/visual_realism_test"
g++ -std=c++23 -O2 -Wall -Wextra -I. \
    tests/visual_realism_test.cpp \
    src/geometry/procedural/ProceduralCompositionTechnique.cpp \
    src/geometry/procedural/ProceduralTextureCatalog.cpp \
    src/geometry/procedural/ProceduralTextureFamily.cpp \
    src/geometry/procedural/ProceduralSdfBounds.cpp \
    src/geometry/procedural/ProceduralCoordinateSpace.cpp \
    src/geometry/procedural/ProceduralDisplacementEncoding.cpp \
    src/geometry/procedural/ProceduralTextureSettings.cpp \
    src/geometry/procedural/StadiumMaterialProfiles.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    src/core/io/DocumentJson.cpp \
    src/geometry/procedural/ProceduralTextureDocument.cpp \
    $(pkg-config --cflags --libs vulkan) -o "$OUT"
"$OUT"

if [ "${VISUAL_REALISM_SKIP_GPU:-0}" = "1" ]; then
    exit 0
fi

TRACE_FLAT="bin/shaders/renderer/octree/OctreeRaymarchTraceFlat.frag.spv"
TRACE_PROC="bin/shaders/renderer/octree/OctreeRaymarchTrace.frag.spv"
SHADE_FLAT="bin/shaders/renderer/octree/OctreeRaymarchShadeFlat.frag.spv"
WATER_FLAT="bin/shaders/renderer/octree/OctreeRaymarchWaterShadeFlat.frag.spv"
for shader in "$TRACE_FLAT" "$TRACE_PROC" "$SHADE_FLAT" "$WATER_FLAT" \
    shaders/includes/weather/WaterFoam.glsl \
    shaders/includes/vegetation/VegetationClump.glsl; do
    [ -f "$shader" ] || { echo "FAIL: missing $shader (run 'make -j8 debug')" >&2; exit 1; }
done
flat=$(stat -c %s "$TRACE_FLAT")
proc=$(stat -c %s "$TRACE_PROC")
if [ "$flat" -gt 600000 ] || [ "$proc" -gt 740000 ] || [ "$flat" -ge "$proc" ]; then
    echo "FAIL: octree trace SPIR-V guard flat=${flat} proc=${proc}" >&2
    exit 1
fi
echo "ok: octree trace SPIR-V guard flat=${flat} proc=${proc}"

LOG_DIR="logs/visual_realism"
mkdir -p "$LOG_DIR"
LOG_ABS="$(realpath "$LOG_DIR")"
APP_ABS="$(realpath bin/app)"
[ -x "$APP_ABS" ] || { echo "FAIL: bin/app missing (run 'make -j8 debug')" >&2; exit 1; }

RUN_CWD="/tmp/opencode/visual-realism-cwd"
mkdir -p "$RUN_CWD"
for entry in bin/*; do
    name="$(basename "$entry")"
    case "$name" in screenshot.png|pipeline_cache.bin|procedural_materials.bin) continue ;; esac
    ln -sfn "$(realpath "$entry")" "${RUN_CWD}/${name}"
done
[ -f "${RUN_CWD}/pipeline_cache.bin" ] || cp -f bin/pipeline_cache.bin "${RUN_CWD}/pipeline_cache.bin"

FRAMES="${REALISM_FRAMES:-4}"
TIMEOUT="${REALISM_TIMEOUT:-1200}"
COMMON_ENV=(
    VULKAN_REALISM_TEST=1
    VULKAN_HIDE_UI=1
    VULKAN_NO_TREES=1
    VULKAN_NO_DROPLETS=1
    VULKAN_GRAPHICS_QUALITY=minimal
    VULKAN_DISPLACEMENT=0
    VULKAN_SHADOWS=1
    VULKAN_REFLECTIONS=1
    VULKAN_REFRACTIONS=1
    VULKAN_CLOUDS=1
    VULKAN_ATMOSPHERE=1
    VULKAN_ATMOSPHERE_RAYS=1
    VULKAN_SEASON=summer
    VULKAN_WEATHER=partly
    VULKAN_TIME=afternoon
    VULKAN_SNOW=1
    VULKAN_SNOW_AMOUNT=0.9
    VULKAN_SNOW_HEIGHT=1.2
    VULKAN_BENCH_REPORT=1
)

run_capture() {
    local name="$1"; shift
    local log="${LOG_ABS}/${name}.log"
    local png="${LOG_ABS}/${name}.png"
    set +e
    (cd "$RUN_CWD" && rm -f screenshot.png && \
        env "${COMMON_ENV[@]}" VULKAN_BENCH_EXIT_AFTER="${FRAMES}" "$@" \
            timeout "$TIMEOUT" "$APP_ABS" > "$log" 2>&1)
    local rc=$?
    set -e
    if [ "$rc" -ne 0 ]; then
        echo "FAIL: realism capture '${name}' exited ${rc}" >&2
        tail -25 "$log" >&2 || true
        exit 1
    fi
    if grep -nE 'Validation Error|VUID-|DEVICE_LOST' "$log" >/dev/null; then
        echo "FAIL: validation error in realism capture '${name}'" >&2
        grep -nE 'Validation Error|VUID-|DEVICE_LOST' "$log" | head >&2
        exit 1
    fi
    grep -q "Realism test scene selected" "$log" || {
        echo "FAIL: Realism test scene not selected in ${name}" >&2; exit 1; }
    [ -s "${RUN_CWD}/screenshot.png" ] && cp "${RUN_CWD}/screenshot.png" "$png"
    local bench
    bench="$(grep '^\[Bench\] frames=' "$log" | tail -1 || true)"
    echo "  ${name}: ${bench:-no bench line}"
}

# Deterministic default overview (warm summer, no dynamic snow cover so the
# shoreline, masonry, grass and material snow pads read clearly) and diagnostic
# views. Snow-crust captures switch to freezing / melting temperatures
# explicitly. Debug IDs: 33 WaterContact, 35 WaterFoamMask, 113 SnowWetness,
# 114 SurfaceWetness, 115 VegetationClump.
run_capture realism_overview VULKAN_REALISM_VIEW=0 VULKAN_DEBUG_MODE=0
run_capture realism_shore_foam VULKAN_REALISM_VIEW=1 VULKAN_DEBUG_MODE=35
run_capture realism_shore_default VULKAN_REALISM_VIEW=1 VULKAN_DEBUG_MODE=0
run_capture realism_shore_no_foam VULKAN_REALISM_VIEW=1 VULKAN_DEBUG_MODE=0 \
    VULKAN_WATER_FOAM=0
run_capture realism_shore_contact VULKAN_REALISM_VIEW=1 VULKAN_DEBUG_MODE=33
run_capture realism_wall VULKAN_REALISM_VIEW=2 VULKAN_DEBUG_MODE=0
run_capture realism_grass VULKAN_REALISM_VIEW=0 VULKAN_DEBUG_MODE=0 \
    VULKAN_GRASS=1
run_capture realism_snow_dry VULKAN_REALISM_VIEW=3 VULKAN_DEBUG_MODE=0 \
    VULKAN_SNOW_TEMP=-5
run_capture realism_snow_wet VULKAN_REALISM_VIEW=3 VULKAN_DEBUG_MODE=0 \
    VULKAN_SNOW_TEMP=0
run_capture realism_snow_melt VULKAN_REALISM_VIEW=3 VULKAN_DEBUG_MODE=113 \
    VULKAN_SNOW_TEMP=0
run_capture realism_surface_wetness VULKAN_REALISM_VIEW=3 VULKAN_DEBUG_MODE=114 \
    VULKAN_SNOW_TEMP=0
run_capture realism_vegetation_clump VULKAN_REALISM_VIEW=0 VULKAN_DEBUG_MODE=115

echo "ok: visual realism acceptance (CPU + headless captures under ${LOG_DIR})"
