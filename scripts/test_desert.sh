#!/usr/bin/env bash
# Desert plant biome regression test.
#
# Runs the Desert scene headlessly and checks the four-family x two-generation
# plant population: eight cached src/world/atlases in 12x4 tree-impostor layout,
# eight scene-local octree layers (ids 17..24), 80 placed instances, baked
# impostors and leaf cards, validation-clean execution and a saved screenshot.
#
# Usage: scripts/test_desert.sh
# VULKAN_TEST_FRAMES tunes the post-load capture delay.
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="logs/desert"
mkdir -p "$OUT"
OUT_ABS="$(realpath "$OUT")"
FRAMES="${VULKAN_TEST_FRAMES:-4}"
BIN="./bin/app"

if [ ! -x "$BIN" ]; then
    echo "FAIL: $BIN missing - run 'make -j8 debug' first" >&2
    exit 1
fi
APP_ABS="$(realpath "$BIN")"

# Isolated CWD: the app writes screenshot.png and pipeline_cache.bin relative
# to CWD, and another agent/user session may run the same binary from bin/.
RUN_CWD="/tmp/opencode/vulkan-desert-test-cwd"
rm -rf "$RUN_CWD"
mkdir -p "$RUN_CWD"
for entry in bin/*; do
    name="$(basename "$entry")"
    case "$name" in
        screenshot.png|pipeline_cache.bin) continue ;;
    esac
    ln -sfn "$(realpath "$entry")" "${RUN_CWD}/${name}"
done
if [ -f bin/pipeline_cache.bin ]; then
    cp -f bin/pipeline_cache.bin "${RUN_CWD}/pipeline_cache.bin"
fi

(cd "$RUN_CWD" && rm -f screenshot.png && \
    env VULKAN_DESERT_SCENE=1 VULKAN_HIDE_UI=1 VULKAN_NO_VEG=1 \
        VULKAN_BENCH_EXIT_AFTER="$FRAMES" \
        timeout 900 "$APP_ABS" > "${OUT_ABS}/desert.log" 2>&1)

if grep -nE 'Validation Error|VUID-|DEVICE_LOST' "${OUT}/desert.log" >/dev/null; then
    echo "FAIL: validation error / device loss in desert run" >&2
    grep -nE 'Validation Error|VUID-|DEVICE_LOST' "${OUT}/desert.log" | head >&2
    exit 1
fi
if [ ! -s "${RUN_CWD}/screenshot.png" ]; then
    echo "FAIL: desert run produced no screenshot" >&2
    exit 1
fi
cp "${RUN_CWD}/screenshot.png" "${OUT}/desert.png"

if ! grep -q "\[PlantCache\] 8 desert plant models cached" "${OUT}/desert.log"; then
    echo "FAIL: plant model cache did not bake all 8 family/generation models" >&2
    grep -E "PlantCache" "${OUT}/desert.log" | head >&2 || true
    exit 1
fi
if ! grep -q "\[DesertPlants\] 80 instances across 4 families x 2 generations" "${OUT}/desert.log"; then
    echo "FAIL: desert plant population did not place 80 instances across 4 families x 2 generations" >&2
    grep -E "DesertPlants" "${OUT}/desert.log" | head >&2 || true
    exit 1
fi
plant_layers=$(grep -c "instances, .* capsules, .* clusters" "${OUT}/desert.log" || true)
if [ "$plant_layers" -ne 8 ]; then
    echo "FAIL: expected 8 plant layer placement lines, got ${plant_layers}" >&2
    exit 1
fi
impostor_layers=$(grep -c "TreeImpostorRenderer\] layer 1[7-9]\|TreeImpostorRenderer\] layer 2[0-4]" "${OUT}/desert.log" || true)
if [ "$impostor_layers" -ne 8 ]; then
    echo "FAIL: expected 8 plant impostor atlases uploaded, got ${impostor_layers}" >&2
    exit 1
fi
for layer in \
    "Saguaro Cactus - Young" "Saguaro Cactus - Mature" \
    "Spiral Agave - Young" "Spiral Agave - Mature" \
    "Flowering Yucca - Young" "Flowering Yucca - Mature" \
    "Desert Sunflower - Young" "Desert Sunflower - Mature"; do
    if ! grep -q "$layer" "${OUT}/desert.log"; then
        echo "FAIL: missing plant layer '${layer}' in desert run log" >&2
        exit 1
    fi
done
if ! grep -q "\[foliage\] tree cards:" "${OUT}/desert.log"; then
    echo "FAIL: desert plant leaf cards were not uploaded" >&2
    exit 1
fi
echo "ok: desert plant biome (8 src/world/layers, 80 instances, impostors + cards, validation clean)"
