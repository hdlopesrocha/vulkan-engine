#!/usr/bin/env bash
# Procedural Texture Lab acceptance test.
# 1. Compiles and runs the Vulkan-free CPU model / GPU-layout / preset test.
# 2. Runs the real app headlessly through the registered
#    procedural-texture-lab scene for the eight representative built-in
#    compositions, captures screenshots, and checks validation cleanliness.
# 3. Runs the loaded-fallback comparison path and all ten shader preview modes.
# 4. Runs a live material edit and verifies the GPU composition table updates
#    without rebuilding the octree/scene.
#
# Usage: scripts/test_procedural_texture_lab.sh
# Set PROCEDURAL_LAB_SKIP_GPU=1 for the fast CPU-only check.
set -euo pipefail
cd "$(dirname "$0")/.."

CPU_BIN="${TMPDIR:-/tmp}/procedural_texture_lab_test"
g++ -std=c++23 -O2 -Wall -Wextra -I. -Ithird_party/Vulkan-Headers/include \
    tests/procedural_texture_lab_test.cpp \
    src/geometry/procedural/lab/LabCompositionMath.cpp \
    src/geometry/procedural/lab/LabGpuPack.cpp \
    src/geometry/procedural/lab/LabPreset.cpp \
    src/geometry/procedural/lab/LabDistributionStyle.cpp \
    src/geometry/procedural/lab/LabMappingSpace.cpp \
    src/geometry/procedural/lab/LabNoiseAlgorithm.cpp \
    src/geometry/procedural/lab/LabPreviewMode.cpp \
    src/geometry/procedural/lab/LabShape.cpp \
    src/geometry/procedural/lab/ProceduralTextureLabState.cpp \
    src/geometry/procedural/ProceduralCompositionTechnique.cpp \
    src/geometry/procedural/ProceduralSdfNodeOp.cpp \
    src/geometry/procedural/ProceduralSdfGraph.cpp \
    src/geometry/procedural/ProceduralSdfGraphCompiler.cpp \
    src/geometry/procedural/ProceduralSdfGraphValidation.cpp \
    src/geometry/procedural/ProceduralSdfGraphGpuPack.cpp \
    src/geometry/procedural/ProceduralTextureCatalog.cpp \
    src/geometry/procedural/ProceduralTextureFamily.cpp \
    src/geometry/procedural/ProceduralTextureSourceMetrics.cpp \
    src/geometry/procedural/ProceduralTextureStudioCatalog.cpp \
    src/geometry/procedural/ProceduralTextureQualityTier.cpp \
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

if [ "${PROCEDURAL_LAB_SKIP_GPU:-0}" = "1" ]; then
    exit 0
fi

OUT="logs/procedural_texture_lab"
mkdir -p "$OUT"
for shader in \
    bin/shaders/renderer/octree/OctreeRaymarchTrace.frag.spv \
    bin/shaders/renderer/octree/OctreeRaymarchShade.frag.spv \
    bin/shaders/renderer/octree/OctreeRaymarchTraceFlat.frag.spv \
    bin/shaders/renderer/octree/OctreeRaymarchShadeFlat.frag.spv \
    bin/shaders/computation/procedural/ProceduralTextureThumbnail.comp.spv; do
    if [ ! -f "$shader" ]; then
        echo "FAIL: missing compiled shader $shader (run 'make -j8 debug')" >&2
        exit 1
    fi
done

BIN="./bin/app"
if [ ! -x "$BIN" ]; then
    echo "FAIL: $BIN missing - run 'make -j8 debug' first" >&2
    exit 1
fi
APP_ABS="$(realpath "$BIN")"
OUT_ABS="$(realpath "$OUT")"

RUN_CWD="/tmp/opencode/procedural-texture-lab-test-cwd"
rm -rf "$RUN_CWD"
mkdir -p "$RUN_CWD"
for entry in bin/*; do
    name="$(basename "$entry")"
    case "$name" in
        screenshot.png|pipeline_cache.bin|lab_presets) continue ;;
    esac
    ln -sfn "$(realpath "$entry")" "${RUN_CWD}/${name}"
done
if [ -f bin/pipeline_cache.bin ]; then
    cp -f bin/pipeline_cache.bin "${RUN_CWD}/pipeline_cache.bin"
fi

run_app() {
    local name="$1"; shift
    set +e
    (cd "$RUN_CWD" && rm -f screenshot.png && \
        env VULKAN_HIDE_UI=1 VULKAN_NO_VEG=1 VULKAN_NO_TREES=1 \
            VULKAN_BENCH_EXIT_AFTER="${FRAMES:-4}" \
            "$@" timeout 900 "$APP_ABS" > "${OUT_ABS}/${name}.log" 2>&1)
    local rc=$?
    set -e
    if [ "$rc" -ne 0 ]; then
        echo "FAIL: app run '${name}' exited with status ${rc}" >&2
        tail -30 "${OUT}/${name}.log" >&2 || true
        exit 1
    fi
    local log="${OUT}/${name}.log"
    if grep -nE 'Validation Error|VUID-|DEVICE_LOST' "$log" >/dev/null; then
        echo "FAIL: validation error / device loss in ${name}" >&2
        grep -nE 'Validation Error|VUID-|DEVICE_LOST' "$log" | head >&2
        exit 1
    fi
    if ! grep -q "\[MyApp::setup\] Procedural Texture Lab scene selected" "$log"; then
        echo "FAIL: lab scene was not selected in ${name}" >&2
        exit 1
    fi
    if ! grep -q "LocalScene::loadScene Ok!" "$log"; then
        echo "FAIL: lab scene did not load in ${name}" >&2
        exit 1
    fi
    if ! grep -q "\[ProceduralTextureLab\] loader ready" "$log"; then
        echo "FAIL: lab loader ready log missing in ${name}" >&2
        exit 1
    fi
    if ! grep -q "\[ProceduralTextureLab\] table upload active=" "$log"; then
        echo "FAIL: GPU composition table upload missing in ${name}" >&2
        exit 1
    fi
    if [ -s "${RUN_CWD}/screenshot.png" ]; then
        cp "${RUN_CWD}/screenshot.png" "${OUT}/${name}.png"
    fi
}

# 1) Eight representative built-in compositions (multi-material, organic
#    transitions, all noise algorithms/styles, studio lighting, saved shots).
presets=(
    "Rock + Moss|rock_moss"
    "Sand + Gravel|sand_gravel"
    "Soil + Grass|soil_grass"
    "Rock + Sand + Soil|rock_sand_soil"
    "Wood + Moss|wood_moss"
    "Metal + Rust|metal_rust"
    "Brick + Mortar|brick_mortar"
    "Snow + Rock|snow_rock"
)
for entry in "${presets[@]}"; do
    preset="${entry%%|*}"
    slug="${entry##*|}"
    FRAMES=4 run_app "preset_${slug}" \
        VULKAN_PROCEDURAL_TEXTURE_LAB=1 \
        VULKAN_LAB_PRESET="$preset" \
        VULKAN_LAB_STATS=1
    if ! grep -q "\[ProceduralTextureLab\] loader ready shape=" "logs/procedural_texture_lab/preset_${slug}.log"; then
        echo "FAIL: loader ready state missing for ${preset}" >&2; exit 1
    fi
    if grep -q "LocalScene::loadScene Ok!" "logs/procedural_texture_lab/preset_${slug}.log" && \
       [ "$(grep -c 'LocalScene::loadScene Ok!' "logs/procedural_texture_lab/preset_${slug}.log")" -ne 1 ]; then
        echo "FAIL: unexpected extra scene load for ${preset}" >&2; exit 1
    fi
done
if [ -s "${OUT}/preset_rock_moss.png" ] && [ -s "${OUT}/preset_snow_rock.png" ]; then
    if cmp -s "${OUT}/preset_rock_moss.png" "${OUT}/preset_snow_rock.png"; then
        echo "FAIL: different compositions rendered identical screenshots" >&2
        exit 1
    fi
fi

# 2) Loaded-fallback comparison path: SDF disabled on every entry falls back
#    to the flat/loaded texture path (distinct from the procedural render).
FRAMES=4 run_app "loaded_fallback" \
    VULKAN_PROCEDURAL_TEXTURE_LAB=1 \
    VULKAN_LAB_PRESET="Rock + Moss" \
    VULKAN_LAB_LOADED=1 \
    VULKAN_LAB_STATS=1
if [ -s "${OUT}/preset_rock_moss.png" ] && [ -s "${OUT}/loaded_fallback.png" ]; then
    if cmp -s "${OUT}/preset_rock_moss.png" "${OUT}/loaded_fallback.png"; then
        echo "FAIL: loaded fallback screenshot equals procedural composition" >&2
        exit 1
    fi
fi

# 3) All ten shader-evaluated preview modes in one run (one mode per frame),
#    plus representative individual-mode captures.
FRAMES=14 run_app "preview_sweep" \
    VULKAN_PROCEDURAL_TEXTURE_LAB=1 \
    VULKAN_LAB_PRESET="Rock + Moss" \
    VULKAN_LAB_STATS=1 \
    VULKAN_LAB_PREVIEW_SWEEP=1
for id in 0 1 2 3 4 5 6 7 8 9; do
    if ! grep -q "\[ProceduralTextureLab\] preview sweep mode=${id} " "logs/procedural_texture_lab/preview_sweep.log"; then
        echo "FAIL: preview sweep did not exercise mode ${id}" >&2; exit 1
    fi
done
FRAMES=3 run_app "preview_albedo" \
    VULKAN_PROCEDURAL_TEXTURE_LAB=1 \
    VULKAN_LAB_PRESET="Rock + Moss" \
    VULKAN_LAB_PREVIEW=1 \
    VULKAN_LAB_STATS=1
FRAMES=3 run_app "preview_metallic" \
    VULKAN_PROCEDURAL_TEXTURE_LAB=1 \
    VULKAN_LAB_PRESET="Metal + Rust" \
    VULKAN_LAB_PREVIEW=5 \
    VULKAN_LAB_STATS=1
FRAMES=3 run_app "preview_distribution" \
    VULKAN_PROCEDURAL_TEXTURE_LAB=1 \
    VULKAN_LAB_PRESET="Rock + Sand + Soil" \
    VULKAN_LAB_PREVIEW=7 \
    VULKAN_LAB_STATS=1

# 4) Live update propagation without octree rebuild.
FRAMES=8 run_app "live_edit" \
    VULKAN_PROCEDURAL_TEXTURE_LAB=1 \
    VULKAN_LAB_PRESET="Rock + Moss" \
    VULKAN_LAB_STATS=1 \
    VULKAN_LAB_LIVE_EDIT=1
if ! grep -q "\[ProceduralTextureLab\] headless live edit" "logs/procedural_texture_lab/live_edit.log"; then
    echo "FAIL: headless lab live edit did not run" >&2; exit 1
fi
if [ "$(grep -c 'LocalScene::loadScene Ok!' "logs/procedural_texture_lab/live_edit.log")" -ne 1 ]; then
    echo "FAIL: live material edit rebuilt the scene" >&2; exit 1
fi
if [ "$(grep -c '\[ProceduralTextureLab\] table upload' "logs/procedural_texture_lab/live_edit.log")" -lt 2 ]; then
    echo "FAIL: live material edit did not upload the modified GPU table" >&2; exit 1
fi

# 5) Shape/object transform rebuild path (rounded cube / plane / extend).
for spec in "1|rounded_cube" "2|plane" "3|extend"; do
    shape="${spec%%|*}"
    slug="${spec##*|}"
    FRAMES=3 run_app "shape_${slug}" \
        VULKAN_PROCEDURAL_TEXTURE_LAB=1 \
        VULKAN_LAB_PRESET="Rock + Moss" \
        VULKAN_LAB_SHAPE="$shape" \
        VULKAN_LAB_OBJECT_SCALE=1.05 \
        VULKAN_LAB_ROTATION="20,-10,5" \
        VULKAN_LAB_OBJECT_SPACE=1 \
        VULKAN_LAB_STATS=1
done

echo "ok: procedural texture lab (CPU model/presets/layout + 8 representative compositions, loaded fallback, all 10 preview modes, live table edits, shapes, validation clean)"
