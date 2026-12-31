#!/usr/bin/env bash
# Procedural 3D SDF material + texture generator acceptance test. The live
# procedural path evaluates four-component 3D SDF materials in the raymarcher
# and shading path from the scene profile table (binding 45); the generator
# bakes a representative 3D slice into the five texture arrays as preview and
# fallback.
#
# 1. Compiles and runs the Vulkan-free CPU catalogue/settings/layout test.
# 2. Runs the real app headlessly through the Test scene material picker for:
#      * a loaded brick texture (MSB clear) and its procedural counterpart
#        (MSB set) — both scenes load/scene once and validation is clean;
#      * a live procedural profile edit (brick junction depth/moss/colour/...)
#        through the widget settings path + generator update pump;
#      * a multi-material Test shape (per-entry loaded/procedural mix);
#      * every material family representative and every one of the 113 source
#        textures generated on the GPU (cache eviction path included);
#      * the Dynamic Materials scene using the Open World terrain stamped with
#        the procedural LandBrush MSB sentinel and Material Groups.
# 3. Checks logs for validation cleanliness, generated base/layer lines,
#    dispatch counts, material-picker thumbnail passes, scene loading and
#    writes screenshots under logs/procedural_materials/.
#
# Usage: scripts/test_procedural_materials.sh
# Set PROCEDURAL_SKIP_GPU=1 for the fast CPU-only check.
set -euo pipefail
cd "$(dirname "$0")/.."

CPU_BIN="${TMPDIR:-/tmp}/procedural_material_test"
g++ -std=c++23 -O2 -Wall -Wextra -I. -Ithird_party/Vulkan-Headers/include \
    $(find src/core/settings/document -name '*.cpp' | sort) \
    src/world/weather/VolumetricSunlightSettings.cpp \
    src/core/io/DocumentJson.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    tests/procedural_material_test.cpp \
    src/geometry/procedural/ProceduralCompositionTechnique.cpp \
    src/geometry/procedural/ProceduralCoordinateSpace.cpp \
    src/geometry/procedural/ProceduralDisplacementEncoding.cpp \
    src/geometry/procedural/ProceduralTextureCatalog.cpp \
    src/geometry/procedural/ProceduralTextureFamily.cpp \
    src/geometry/procedural/ProceduralSdfBounds.cpp \
    src/geometry/procedural/ProceduralTextureSettings.cpp \
    src/geometry/procedural/StadiumMaterialProfiles.cpp \
    src/geometry/procedural/ProceduralTextureDocument.cpp \
    src/geometry/procedural/ProceduralMaterialRecipeCatalog.cpp \
    -o "$CPU_BIN"
"$CPU_BIN"

# CPU contract test for pure procedural tree-brush activation queue, generation
# tokens, base pinning/eviction protection and slot exhaustion.
ACT_BIN="${TMPDIR:-/tmp}/procedural_material_activation_test"
g++ -std=c++23 -O2 -Wall -Wextra -I. -Ithird_party -Ithird_party/Vulkan-Headers/include \
    tests/procedural_material_activation_test.cpp \
    src/render/gpu/resources/procedural/ProceduralMaterialActivation.cpp \
    -o "$ACT_BIN"
"$ACT_BIN"

# CPU failure-injection contract for synchronous procedural base generation,
# assigned-base regeneration, activation readiness and texture-array recreation
# failure/retry. Uses the test-only PROCEDURAL_MATERIAL_GENERATOR_TEST_SEAM to
# replace GPU dispatch with deterministic outcomes; no Vulkan calls run.
GEN_BIN="${TMPDIR:-/tmp}/procedural_material_generator_test"
g++ -std=c++23 -O2 -Wall -Wextra -Wshadow -Werror \
    -DPROCEDURAL_MATERIAL_GENERATOR_TEST_SEAM \
    -ffunction-sections -fdata-sections -Wl,--gc-sections \
    -isystem . -isystem third_party/imgui -isystem third_party/imgui/backends \
    -isystem third_party/Vulkan-Headers/include -isystem /usr/include/stb \
    tests/procedural_material_generator_test.cpp \
    src/render/gpu/resources/procedural/ProceduralMaterialGenerator.cpp \
    src/render/gpu/resources/procedural/ProceduralMaterialActivation.cpp \
    src/geometry/procedural/ProceduralTextureSettings.cpp \
    -o "$GEN_BIN"
"$GEN_BIN"

# CPU contract test for continuous 3D coordinates, true-SDF displacement,
# conservative Lipschitz bounds/stepping, central-difference normals,
# categorized per-material GLSL file coverage and CPU microbenchmark.
DISP_BIN="${TMPDIR:-/tmp}/procedural_displacement_test"
g++ -std=c++23 -O2 -Wall -Wextra -I. -Ithird_party/Vulkan-Headers/include \
    $(find src/core/settings/document -name '*.cpp' | sort) \
    src/world/weather/VolumetricSunlightSettings.cpp \
    src/core/io/DocumentJson.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    tests/procedural_displacement_test.cpp \
    src/geometry/procedural/ProceduralCompositionTechnique.cpp \
    src/geometry/procedural/ProceduralCoordinateSpace.cpp \
    src/geometry/procedural/ProceduralDisplacementEncoding.cpp \
    src/geometry/procedural/ProceduralTextureCatalog.cpp \
    src/geometry/procedural/ProceduralTextureFamily.cpp \
    src/geometry/procedural/ProceduralSdfBounds.cpp \
    src/geometry/procedural/ProceduralTextureSettings.cpp \
    src/geometry/procedural/StadiumMaterialProfiles.cpp \
    src/geometry/procedural/ProceduralTextureDocument.cpp \
    src/geometry/procedural/ProceduralMaterialRecipeCatalog.cpp \
    -o "$DISP_BIN"
"$DISP_BIN"

if [ "${PROCEDURAL_SKIP_GPU:-0}" = "1" ]; then
    exit 0
fi

# Guard the flat/procedural octree trace SPIR-V split before running the app:
# the flat module must exclude the live 3D procedural evaluator. The guards
# include the shared geometric SurfaceEffectField mask core (binding 47/48)
# which is compiled into both trace variants; the flat variant still stays well
# below the procedural variant (Size before surface effects: 352k / 612k).
OUT="logs/procedural_materials"
mkdir -p "$OUT"
TRACE_FLAT="bin/shaders/renderer/octree/OctreeRaymarchTraceFlat.frag.spv"
TRACE_PROC="bin/shaders/renderer/octree/OctreeRaymarchTrace.frag.spv"
for shader in "$TRACE_FLAT" "$TRACE_PROC" \
    bin/shaders/renderer/octree/OctreeRaymarchShadeFlat.frag.spv \
    bin/shaders/renderer/octree/OctreeRaymarchWaterShadeFlat.frag.spv \
    bin/shaders/renderer/octree/OctreeRaymarchTelemetryFlat.frag.spv \
    bin/shaders/computation/procedural/ProceduralTextureThumbnail.comp.spv \
    bin/shaders/computation/procedural/ProceduralTexturePreview.comp.spv; do
    if [ ! -f "$shader" ]; then
        echo "FAIL: missing compiled shader $shader (run 'make -j8 debug')" >&2
        exit 1
    fi
done
flat_bytes=$(stat -c %s "$TRACE_FLAT")
proc_bytes=$(stat -c %s "$TRACE_PROC")
if [ "$flat_bytes" -gt 600000 ]; then
    echo "FAIL: flat octree trace SPIR-V ${flat_bytes} B exceeds 600000 B guard" >&2
    exit 1
fi
# Raised from 480000 B for the Procedural Texture Lab composition
# distribution/geometry helpers and the shared unified SurfaceRuntime
# Graph geometry interpreter (flat variant remains under 600000 B).
if [ "$proc_bytes" -gt 740000 ]; then
    echo "FAIL: procedural octree trace SPIR-V ${proc_bytes} B exceeds 740000 B guard" >&2
    exit 1
fi
if [ "$flat_bytes" -ge "$proc_bytes" ]; then
    echo "FAIL: flat trace (${flat_bytes} B) is not smaller than procedural (${proc_bytes} B)" >&2
    exit 1
fi
echo "ok: octree trace SPIR-V guard flat=${flat_bytes} B procedural=${proc_bytes} B"

OUT_ABS="$(realpath "$OUT")"
BIN="./bin/app"
if [ ! -x "$BIN" ]; then
    echo "FAIL: $BIN missing - run 'make -j8 debug' first" >&2
    exit 1
fi
APP_ABS="$(realpath "$BIN")"

# Run in a stable cwd with bin assets/shaders symlinked; keep one pipeline cache
# warm across all cases.
RUN_CWD="/tmp/opencode/procedural-materials-test-cwd"
rm -rf "$RUN_CWD"
mkdir -p "$RUN_CWD"
for entry in bin/*; do
    name="$(basename "$entry")"
    case "$name" in
        screenshot.png|pipeline_cache.bin|procedural_materials.bin) continue ;;
    esac
    ln -sfn "$(realpath "$entry")" "${RUN_CWD}/${name}"
done
if [ -f bin/pipeline_cache.bin ]; then
    cp -f bin/pipeline_cache.bin "${RUN_CWD}/pipeline_cache.bin"
fi

run_app() {
    local name="$1"; shift
    set +e
    (cd "$RUN_CWD" && rm -f screenshot.png procedural_materials.bin && \
        env VULKAN_HIDE_UI=1 VULKAN_NO_VEG=1 VULKAN_NO_TREES=1 \
            VULKAN_BENCH_EXIT_AFTER="${FRAMES:-4}" \
            "$@" timeout 300 "$APP_ABS" > "${OUT_ABS}/${name}.log" 2>&1)
    local rc=$?
    set -e
    if [ "$rc" -ne 0 ]; then
        echo "FAIL: app run '${name}' exited with status ${rc}" >&2
        tail -20 "${OUT}/${name}.log" >&2 || true
        exit 1
    fi
    local log="${OUT}/${name}.log"
    if grep -nE 'Validation Error|VUID-|DEVICE_LOST' "$log" >/dev/null; then
        echo "FAIL: validation error / device loss in ${name}" >&2
        grep -nE 'Validation Error|VUID-|DEVICE_LOST' "$log" | head >&2
        exit 1
    fi
    if [ -s "${RUN_CWD}/screenshot.png" ]; then
        cp "${RUN_CWD}/screenshot.png" "${OUT}/${name}.png"
    fi
}

# 1) Loaded vs procedural brick in the default Cube Test shape (index 0).
run_app loaded_brick VULKAN_TEST_SCENE=1 \
    VULKAN_TEST_MATERIAL_BASE=57 VULKAN_TEST_MATERIAL_PROC=0
run_app procedural_brick VULKAN_TEST_SCENE=1 \
    VULKAN_TEST_MATERIAL_BASE=57 VULKAN_TEST_MATERIAL_PROC=1
LOG="${OUT}/procedural_brick.log"
grep -q "\[MyApp::setup\] Test Objects scene selected: Cube" "$LOG" || {
    echo "FAIL: default Test shape Cube not selected" >&2; exit 1; }
grep -q "\[ProceduralMaterials\] generated base=57 name=Pavement_Brick_001" "$LOG" || {
    echo "FAIL: procedural brick base 57 was not generated" >&2;
    grep -n "ProceduralMaterials" "$LOG" | head >&2; exit 1; }
grep -q "\[ProceduralMaterials\] thumbnails refreshed bases=113 size=64" "$LOG" || {
    echo "FAIL: Test scene material-picker thumbnails were not generated" >&2;
    grep -n "ProceduralMaterials" "$LOG" | head >&2; exit 1; }
load_count=$(grep -c "LocalScene::loadScene Ok!" "$LOG" || true)
if [ "$load_count" -ne 1 ]; then
    echo "FAIL: expected exactly one scene load in procedural brick run, got ${load_count}" >&2
    exit 1
fi
if cmp -s "${OUT}/loaded_brick.png" "${OUT}/procedural_brick.png"; then
    echo "FAIL: loaded and procedural brick screenshots are identical" >&2
    exit 1
fi
# Variant selection: loaded-only stays on the flat/flat variant and never
# compiles the procedural shader modules; procedural Minimal flat keeps live
# 3D material shading (shade=procedural) while the trace stays flat because
# displacement CSG is off.
if ! grep -q "shader variant trace=flat shade=flat selected" "${OUT}/loaded_brick.log"; then
    echo "FAIL: loaded brick did not select the flat/flat shader variant" >&2;
    grep -n "shader variant" "${OUT}/loaded_brick.log" | head >&2 || true; exit 1
fi
if grep -qE "shader variant trace=procedural|shader variant .*shade=procedural|compiling split (traversal|shading|water shading) pipeline \(procedural\)" "${OUT}/loaded_brick.log"; then
    echo "FAIL: loaded-only brick built/selected a procedural shader variant" >&2; exit 1
fi
if ! grep -q "shader variant trace=flat shade=procedural selected" "${OUT}/procedural_brick.log"; then
    echo "FAIL: procedural brick Minimal flat did not keep live 3D procedural shading" >&2;
    grep -n "shader variant" "${OUT}/procedural_brick.log" | head >&2 || true; exit 1
fi
if grep -q "compiling split traversal pipeline (procedural)" "${OUT}/procedural_brick.log"; then
    echo "FAIL: procedural brick Minimal flat compiled the procedural CSG trace" >&2; exit 1
fi

# 2) Live edit of the brick profile: settle/throttle pump must regenerate
#    without rebuilding the scene.
FRAMES=12 run_app procedural_edit VULKAN_TEST_SCENE=1 \
    VULKAN_TEST_MATERIAL_BASE=57 VULKAN_TEST_MATERIAL_PROC=1 \
    VULKAN_PROCEDURAL_TEST_EDIT=brick
LOG="${OUT}/procedural_edit.log"
edit_count=$(grep -c "\[ProceduralMaterials\] generated base=57 " "$LOG" || true)
if [ "$edit_count" -lt 2 ]; then
    echo "FAIL: expected initial + live-edited generation of base 57, got ${edit_count}" >&2
    grep -n "ProceduralMaterials" "$LOG" | head >&2
    exit 1
fi
thumb_count=$(grep -c "\[ProceduralMaterials\] thumbnails refreshed bases=113 size=64" "$LOG" || true)
if [ "$thumb_count" -lt 2 ]; then
    echo "FAIL: expected initial + live-edited thumbnail refresh, got ${thumb_count}" >&2
    grep -n "ProceduralMaterials" "$LOG" | head >&2
    exit 1
fi
if ! grep -q "\[ProceduralMaterials\] headless live edit: brick base=57 (no scene rebuild)" "$LOG"; then
    echo "FAIL: headless live edit did not run" >&2; exit 1
fi
if grep -q "LocalScene::loadScene Ok!" "$LOG" && [ "$(grep -c 'LocalScene::loadScene Ok!' "$LOG")" -ne 1 ]; then
    echo "FAIL: live edit rebuilt the scene" >&2; exit 1
fi

# 3) Multi-material shape (Grass/Sand Sphere index 68 after Cube insertion): entry A procedural
#    brick, entry B loaded Roof_Tiles_Terracotta_005, validating per-entry MSB
#    in the explicit Texture Mixer.
run_app multi_material VULKAN_TEST_SCENE=1 VULKAN_TEST_SHAPE=68 \
    VULKAN_TEST_MATERIAL_BASE=57 VULKAN_TEST_MATERIAL_PROC=1 \
    VULKAN_TEST_MATERIAL2_BASE=39 VULKAN_TEST_MATERIAL2_PROC=0
LOG="${OUT}/multi_material.log"
grep -q "Test Objects scene selected: Grass/Sand Sphere" "$LOG" || {
    echo "FAIL: multi-material Test shape not selected" >&2; exit 1; }
grep -q "generated base=57 " "$LOG" || {
    echo "FAIL: procedural entry in multi-material mixer was not generated" >&2; exit 1; }

# 4) One representative of every material family.
run_app all_families VULKAN_PROCEDURAL_TEST_EDIT=all_families
LOG="${OUT}/all_families.log"
for base in 1 3 7 8 70 49 57 35 53 29 5 90 4; do
    grep -q "generated base=${base} " "$LOG" || {
        echo "FAIL: representative base ${base} was not generated" >&2; exit 1; }
done

# 5) Every one of the 113 source textures generates procedurally (including
#    cache eviction when the 41-layer cache is full).
run_app all_bases VULKAN_PROCEDURAL_TEST_EDIT=all_bases
LOG="${OUT}/all_bases.log"
gen_count=$(grep -c "\[ProceduralMaterials\] generated base=" "$LOG" || true)
if [ "$gen_count" -lt 113 ]; then
    echo "FAIL: expected all 113 bases generated (including startup base 0), got ${gen_count}" >&2
    exit 1
fi
if ! grep -q "cache evicted base" "$LOG"; then
    echo "FAIL: expected cache eviction coverage in all-bases run" >&2
    exit 1
fi

# 6) Dynamic Materials scene: Open World terrain reused unchanged, stamped with
#    the procedural LandBrush sentinel and every Material Group variation
#    generated procedurally into the cache.
FRAMES=3 run_app dynamic_materials VULKAN_DYNAMIC_MATERIALS=1 VULKAN_PROCEDURAL_STATS=1
LOG="${OUT}/dynamic_materials.log"
grep -q "\[MyApp::setup\] Dynamic Materials scene selected" "$LOG" || {
    echo "FAIL: Dynamic Materials scene was not selected" >&2; exit 1; }
grep -q "OpenWorld.loadScene: procedural terrain brushIndex" "$LOG" || {
    echo "FAIL: Dynamic Materials terrain was not stamped with the procedural MSB sentinel" >&2;
    grep -n "OpenWorld.loadScene" "$LOG" | head >&2; exit 1; }
grep -q "(base 255)" "$LOG" || {
    echo "FAIL: Dynamic Materials did not use the LandBrush sentinel base" >&2; exit 1; }
gen_count=$(grep -c "\[ProceduralMaterials\] generated base=" "$LOG" || true)
if [ "$gen_count" -lt 33 ]; then
    echo "FAIL: expected startup + all material-group variations generated (>=33), got ${gen_count}" >&2
    exit 1
fi
if ! grep -q "\[LocalScene\] raymarch root budget: 2/32" "$LOG"; then
    echo "FAIL: Dynamic Materials did not reuse the Open World terrain/water roots" >&2;
    grep -n "raymarch root budget" "$LOG" | head >&2 || true; exit 1;
fi

echo "ok: procedural textures (CPU catalogue/model test + all 113 GPU bases, loaded/procedural comparison, live edit, material-picker thumbnails, multi-material, Dynamic Materials, validation clean)"
