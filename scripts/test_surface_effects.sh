#!/usr/bin/env bash
# GPU SDF Surface Effects System acceptance runner.
#
# 1. Compiles and runs the Vulkan-free CPU contract test (model, validation,
#    presets/JSON, material-cycle checks, GPU packing/layout/bounds).
# 2. (unless SURFACE_EFFECTS_SKIP_GPU=1) guards the octree trace SPIR-V sizes.
# 3. (unless SURFACE_EFFECTS_SKIP_GPU=1) runs the surface-effects-lab scene
#    headlessly in Maximum graphics mode and validates the log/screenshots.
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="logs/sdf-surface-effects"
mkdir -p "$OUT"
CPU_BIN="${OUT}/surface_effect_test"
g++ -std=c++23 -O2 -Wall -Wextra -I. -Ithird_party/Vulkan-Headers/include \
    tests/surface_effect_test.cpp \
    src/geometry/materials/SurfaceEffectLayer.cpp \
    src/geometry/materials/SurfaceEffectStack.cpp \
    src/geometry/materials/SurfaceEffectPreset.cpp \
    src/geometry/materials/SurfaceEffectStore.cpp \
    src/geometry/materials/SurfaceEffectGpuPack.cpp \
    src/geometry/materials/SurfaceEffectStoragePlan.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    -o "$CPU_BIN"
"$CPU_BIN"

if [ "${SURFACE_EFFECTS_SKIP_GPU:-0}" = "1" ]; then
    exit 0
fi

BIN="./bin/app"
if [ ! -x "$BIN" ]; then
    echo "FAIL: $BIN missing - run 'make -j8 debug' first" >&2
    exit 1
fi
APP_ABS="$(realpath "$BIN")"

TRACE_FLAT="./bin/shaders/renderer/octree/OctreeRaymarchTraceFlat.frag.spv"
TRACE_PROC="./bin/shaders/renderer/octree/OctreeRaymarchTrace.frag.spv"
for spv in "$TRACE_FLAT" "$TRACE_PROC"; do
    [ -f "$spv" ] || { echo "FAIL: missing $spv (run 'make shaders')" >&2; exit 1; }
done
flat_bytes="$(stat -c %s "$TRACE_FLAT")"
proc_bytes="$(stat -c %s "$TRACE_PROC")"
if [ "$flat_bytes" -gt 600000 ] || [ "$proc_bytes" -gt 740000 ] ||    [ "$flat_bytes" -ge "$proc_bytes" ]; then
    echo "FAIL: octree trace SPIR-V guard flat=${flat_bytes} proc=${proc_bytes}" >&2
    exit 1
fi
echo "ok: octree trace SPIR-V guard flat=${flat_bytes} B proc=${proc_bytes} B"

RUN_CWD="/tmp/opencode/surface-effects-test-cwd"
mkdir -p "$RUN_CWD"
for entry in bin/*; do
    name="$(basename "$entry")"
    case "$name" in
        screenshot.png|pipeline_cache.bin|procedural_materials.bin|surface_effects.json) continue ;;
    esac
    ln -sfn "$(realpath "$entry")" "${RUN_CWD}/${name}"
done
# Reuse the persistent warm shader cache; seed from bin on first run.
[ -f "${RUN_CWD}/pipeline_cache.bin" ] || cp -f bin/pipeline_cache.bin "${RUN_CWD}/pipeline_cache.bin"

run_case() {
    local name="$1"; shift
    local log="${OUT}/${name}.log"
    rm -f "${RUN_CWD}/screenshot.png" "${RUN_CWD}/surface_effects.json"
    ( cd "$RUN_CWD" && env \
        DISPLAY="${DISPLAY:-:0}" \
        VULKAN_HIDE_UI=1 VULKAN_NO_VEG=1 VULKAN_NO_TREES=1 VULKAN_NO_VIDEO=1 \
        VULKAN_GRAPHICS_QUALITY=maximum \
        VULKAN_BENCH_EXIT_AFTER="${FRAMES:-3}" \
        "$@" "$APP_ABS" ) > "$log" 2>&1
    if grep -nE "Validation Error|VUID-|DEVICE_LOST|Segmentation fault|Aborted" "$log" >/dev/null; then
        echo "FAIL: validation/device error in $log" >&2
        grep -nE "Validation Error|VUID-|DEVICE_LOST|Segmentation fault|Aborted" "$log" >&2
        exit 1
    fi
    if [ ! -f "${RUN_CWD}/screenshot.png" ]; then
        echo "FAIL: $name did not produce screenshot.png" >&2
        exit 1
    fi
    cp "${RUN_CWD}/screenshot.png" "${OUT}/${name}.png"
}

# Main lab scene (Maximum quality, all visual + geometric layers).
run_case lab VULKAN_SURFACE_EFFECTS_LAB=1
grep -q "SurfaceEffects] lab configured: slots=33 activeStacks=26 layers=64 geometryLayers=7" \
    "${OUT}/lab.log"

# Original-material A/B control (empty stacks) and a geometric debug view.
run_case lab_disabled VULKAN_SURFACE_EFFECTS_LAB=1 VULKAN_SURFACE_EFFECT_DISABLE=1
grep -q "SurfaceEffects] lab configured: slots=33 activeStacks=0 layers=0 geometryLayers=0" \
    "${OUT}/lab_disabled.log"
run_case debug_stack VULKAN_SURFACE_EFFECTS_LAB=1 VULKAN_DEBUG_MODE=148
run_case debug_composed VULKAN_SURFACE_EFFECTS_LAB=1 VULKAN_DEBUG_MODE=157
run_case debug_geometry VULKAN_SURFACE_EFFECTS_LAB=1 VULKAN_DEBUG_MODE=164

python3 scripts/png_diff.py "${OUT}/lab.png" "${OUT}/lab_disabled.png" \
    > "${OUT}/lab_ab_diff.txt"
cat "${OUT}/lab_ab_diff.txt"

echo "PASS: surface effects CPU + Maximum-quality GPU acceptance"
