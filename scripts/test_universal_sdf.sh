#!/usr/bin/env bash
# Universal procedural SDF material acceptance test (CPU portion + optional
# headless SDF Materials scene validation).
#
# Usage: scripts/test_universal_sdf.sh
# Set UNIVERSAL_SDF_SKIP_GPU=1 for the fast CPU-only check.
set -euo pipefail
cd "$(dirname "$0")/.."

CPU_BIN="${TMPDIR:-/tmp}/universal_sdf_test"
g++ -std=c++23 -O2 -Wall -Wextra -I. \
    tests/universal_sdf_test.cpp \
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
    -o "$CPU_BIN"
"$CPU_BIN"

if [ "${UNIVERSAL_SDF_SKIP_GPU:-0}" = "1" ]; then
    exit 0
fi

OUT="logs/universal_sdf"
mkdir -p "$OUT"
for shader in \
    bin/shaders/renderer/octree/OctreeRaymarchTrace.frag.spv \
    bin/shaders/renderer/octree/OctreeRaymarchTraceFlat.frag.spv \
    bin/shaders/renderer/octree/OctreeRaymarchShade.frag.spv \
    bin/shaders/renderer/octree/OctreeRaymarchWaterShade.frag.spv \
    bin/shaders/computation/procedural/ProceduralTextureSurface.comp.spv \
    bin/shaders/computation/procedural/ProceduralTextureThumbnail.comp.spv \
    bin/shaders/computation/procedural/ProceduralSdfValidation.comp.spv \
    bin/shaders/computation/procedural/SnowValidation.comp.spv; do
    if [ ! -f "$shader" ]; then
        echo "FAIL: missing compiled shader $shader (run 'make -j8 debug')" >&2
        exit 1
    fi
done
flat=$(stat -c %s bin/shaders/renderer/octree/OctreeRaymarchTraceFlat.frag.spv)
proc=$(stat -c %s bin/shaders/renderer/octree/OctreeRaymarchTrace.frag.spv)
if [ "$flat" -gt 600000 ] || [ "$proc" -gt 740000 ] || [ "$flat" -ge "$proc" ]; then
    echo "FAIL: octree trace SPIR-V guards flat=${flat} proc=${proc}" >&2
    exit 1
fi

# Numerical validation: actual GPU finite-difference gradients of the
# procedural field vs the declared conservative Lipschitz bound, over all 113
# profiles, including the SurfaceShift offset.
LIP_BIN="${TMPDIR:-/tmp}/sdf_lipschitz_gpu_test"
g++ -std=c++23 -O2 -Wall -Wextra -I. -Ithird_party/Vulkan-Headers/include \
    tests/sdf_lipschitz_gpu_test.cpp \
    src/geometry/procedural/ProceduralCompositionTechnique.cpp \
    src/geometry/procedural/ProceduralTextureCatalog.cpp \
    src/geometry/procedural/ProceduralTextureFamily.cpp \
    src/geometry/procedural/ProceduralSdfBounds.cpp \
    src/geometry/procedural/ProceduralCoordinateSpace.cpp \
    src/geometry/procedural/ProceduralDisplacementEncoding.cpp \
    src/geometry/procedural/ProceduralTextureSettings.cpp \
    src/geometry/procedural/StadiumMaterialProfiles.cpp \
    src/geometry/procedural/ProceduralTextureDocument.cpp \
    $(pkg-config --cflags --libs vulkan) -o "$LIP_BIN"
"$LIP_BIN" bin/shaders/computation/procedural/ProceduralSdfValidation.comp.spv \
    bin/shaders/computation/procedural/SnowValidation.comp.spv | tee "${OUT}/lipschitz_gpu.log"
grep -q "ok: SDF field gradients respect declared conservative bounds" "${OUT}/lipschitz_gpu.log"

BIN="./bin/app"
[ -x "$BIN" ] || { echo "FAIL: $BIN missing - run 'make -j8 debug' first" >&2; exit 1; }
RUN_CWD="/tmp/opencode/universal-sdf-test-cwd"
rm -rf "$RUN_CWD"; mkdir -p "$RUN_CWD"
for entry in bin/*; do
    name="$(basename "$entry")"
    case "$name" in screenshot.png|pipeline_cache.bin|procedural_materials.bin) continue ;; esac
    ln -sfn "$(realpath "$entry")" "${RUN_CWD}/${name}"
done
[ -f bin/pipeline_cache.bin ] && cp -f bin/pipeline_cache.bin "${RUN_CWD}/pipeline_cache.bin"
OUT_ABS="$(realpath "$OUT")"
APP_ABS="$(realpath "$BIN")"

run_case() {
    local name="$1"; shift
    set +e
    (cd "$RUN_CWD" && rm -f screenshot.png && \
        env VULKAN_HIDE_UI=1 VULKAN_NO_VEG=1 VULKAN_NO_TREES=1 \
            VULKAN_BENCH_EXIT_AFTER="${FRAMES:-4}" \
            "$@" timeout 300 "$APP_ABS" > "${OUT_ABS}/${name}.log" 2>&1)
    local rc=$?
    set -e
    if [ "$rc" -ne 0 ]; then
        echo "FAIL: app run '${name}' exited ${rc}" >&2; tail -20 "${OUT}/${name}.log" >&2 || true; exit 1
    fi
    if grep -nE 'Validation Error|VUID-|DEVICE_LOST' "${OUT}/${name}.log" >/dev/null; then
        echo "FAIL: validation error in ${name}" >&2
        grep -nE 'Validation Error|VUID-|DEVICE_LOST' "${OUT}/${name}.log" | head >&2; exit 1
    fi
    grep -q "SDF Materials test scene selected" "${OUT}/${name}.log" || {
        echo "FAIL: SDF Materials scene not selected in ${name}" >&2; exit 1; }
    [ -s "${RUN_CWD}/screenshot.png" ] && cp "${RUN_CWD}/screenshot.png" "${OUT}/${name}.png"
}

# Scene coverage: frame representative test pads through the real octree
# raymarcher with live displaced procedural SDF geometry.
run_case sdf_materials_brick VULKAN_SDF_MATERIALS_TEST=0
FRAMES=4 run_case sdf_materials_snow VULKAN_SDF_MATERIALS_TEST=4

echo "ok: universal SDF acceptance (CPU + GPU bounds + headless SDF Materials scene)"
