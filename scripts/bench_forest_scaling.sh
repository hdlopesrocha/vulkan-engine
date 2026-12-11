#!/usr/bin/env bash
# Forest density scaling / stress harness.
#
# Runs the Madeira scene-local biome forest at the requested trees-per-family
# budgets and captures one engine log per level. Everything except the
# instance count comes from the existing implementation: 64 m OSM scatter,
# 6 m forest SDF leaf, the nine family x generation tree models, the same
# foliage card settings, and the same octree/node limits.
#
# Usage:
#   scripts/bench_forest_scaling.sh                 # the five report levels
#   CONFIGS="2400 5000" scripts/bench_forest_scaling.sh
#   FRAMES=60 scripts/bench_forest_scaling.sh
#
# VULKAN_TREE_SYNC_FOREST=1 makes the loader wait for the whole forest so the
# bench frames and the final raymarch table are measured after all units are
# attached. It changes only the wait, not placement, generation or stamping.
set -uo pipefail
cd "$(dirname "$0")/.."

CONFIGS="${CONFIGS:-2400 5000 7500 10000 13100}"
FRAMES="${FRAMES:-60}"
OUT="${OUT:-logs/forest_scaling}"
mkdir -p "$OUT"

if [[ ! -x bin/app ]]; then
    echo "error: bin/app not found; build with 'make -j8 debug' first" >&2
    exit 1
fi

for perFamily in $CONFIGS; do
    total=$((perFamily * 3))
    log="$OUT/trees_${perFamily}.log"
    echo "=== ${perFamily}/family (${total} requested) -> ${log} ==="
    (
        cd bin
        /usr/bin/time -v env \
            VULKAN_GENERATE_SCENE=madeira \
            VULKAN_TREES_PER_FAMILY="$perFamily" \
            VULKAN_TREE_SYNC_FOREST=1 \
            VULKAN_BENCH_EXIT_AFTER="$FRAMES" \
            VULKAN_HIDE_UI=1 \
            VULKAN_CAMERA_PATH=static \
            ./app
    ) >"$log" 2>&1
    status=$?
    echo "exit=${status}"
    grep -E "\[MadeiraForest\] [0-9]+ instances|placed and stamped|\[load\] Madeira forest (total|stamp)|SDF raymarch table:|budget revision|\[gpu\] total=|Maximum resident set size|Command terminated by signal" "$log" | tail -8
done
