#!/usr/bin/env bash
# Procedural tree-biome regression test.
#
# Guards the nine-layer forest change: cork, eucalyptus and pine each own three
# generation layers (young/mature/old), every layer stamps ONE generated tree
# and bakes its own impostor atlas, and the generations are mixed inside each
# family's groves. The fixed cameras are derived from the deterministic patch
# centroids printed by HeightmapIslandTerrain.
#
# Checks:
#   * 3 families x 3 generations = 9 tree layers are baked and stamped,
#   * every forest view differs from the no-tree baseline,
#   * cork/eucalyptus/pine forests look different from each other,
#   * repeated runs place the same deterministic forest,
#   * the Settings cork toggle removes the cork forest from the same view,
#   * no validation errors.
#
# Usage: scripts/test_trees.sh
# VULKAN_TEST_FRAMES tunes the post-load capture delay.
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="logs/trees"
mkdir -p "$OUT"
OUT_ABS="$(realpath "$OUT")"
FRAMES="${VULKAN_TEST_FRAMES:-4}"
TREES_PER_FAMILY="${VULKAN_TEST_TREES_PER_FAMILY:-36}"
BIN="./bin/app"

if [ ! -x "$BIN" ]; then
    echo "FAIL: $BIN missing - run 'make -j8 debug' first" >&2
    exit 1
fi
APP_ABS="$(realpath "$BIN")"

# Isolated CWD: the app writes screenshot.png and pipeline_cache.bin relative
# to CWD, and another agent/user session may run the same binary from bin/.
# Symlink the read-only runtime resources and keep mutable files in /tmp.
RUN_CWD="/tmp/opencode/vulkan-tree-test-cwd"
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

# Deterministic patch 0 centroids from HeightmapIslandTerrain's layout log.
CAM_CORK="-1102,300,850,0,-15,0"
CAM_EUCALYPTUS="-531,300,500,0,-15,0"
CAM_PINE="-1760,300,2000,0,-15,0"

capture() {
    local name="$1" pose="$2"
    shift 2
    local attempt=1
    while true; do
        (
            cd "$RUN_CWD"
            rm -f screenshot.png
            env VULKAN_MAIN_SCENE=1 VULKAN_HIDE_UI=1 VULKAN_NO_VEG=1 \
                VULKAN_CLOUD_TIME=0 VULKAN_TREES_PER_FAMILY="$TREES_PER_FAMILY" \
                VULKAN_CAMERA="$pose" VULKAN_BENCH_EXIT_AFTER="$FRAMES" \
                "$@" \
                timeout 900 "$APP_ABS" > "${OUT_ABS}/${name}.log" 2>&1
        ) && break
        if grep -q "Permission denied" "${OUT}/${name}.log" && [ "$attempt" -lt 3 ]; then
            echo "retry: ${name} (bin/app is being relinked)"
            attempt=$((attempt + 1))
            sleep 5
            continue
        fi
        echo "FAIL: ${name} exited non-zero" >&2
        exit 1
    done

    if grep -nE 'Validation Error|VUID-|DEVICE_LOST' "${OUT}/${name}.log" >/dev/null; then
        echo "FAIL: validation error / device loss in ${name}" >&2
        grep -nE 'Validation Error|VUID-|DEVICE_LOST' "${OUT}/${name}.log" | head >&2
        exit 1
    fi
    if [ ! -s "${RUN_CWD}/screenshot.png" ]; then
        echo "FAIL: ${name} produced no screenshot" >&2
        exit 1
    fi
    cp "${RUN_CWD}/screenshot.png" "${OUT}/${name}.png"
    echo "ok: ${name}"
}

# No-tree baseline at the cork camera.
capture trees_baseline "$CAM_CORK" VULKAN_NO_TREES=1

# Three deterministic cork repeats and one view of each other family.
capture trees_cork_run1 "$CAM_CORK"
capture trees_cork_run2 "$CAM_CORK"
capture trees_cork_run3 "$CAM_CORK"
capture trees_eucalyptus "$CAM_EUCALYPTUS"
capture trees_pine "$CAM_PINE"

# Settings toggle validation: the same cork camera with the cork family off.
capture trees_cork_off "$CAM_CORK" VULKAN_CORK_TREES=0

for name in trees_cork_run1 trees_cork_run2 trees_cork_run3 trees_eucalyptus trees_pine; do
    if ! grep -q "trees: 108 instances across 3 families x 3 generations" "${OUT}/${name}.log"; then
        echo "FAIL: ${name} did not place 3 x 3 generation forests" >&2
        grep -E "trees:|patch" "${OUT}/${name}.log" | head >&2 || true
        exit 1
    fi
    layers=$(grep -c "instances, .* foliage clusters, height" "${OUT}/${name}.log" || true)
    if [ "$layers" -ne 9 ]; then
        echo "FAIL: ${name} baked ${layers}/9 generation layers" >&2
        grep -E "Cork Oak|Eucalyptus|Pine" "${OUT}/${name}.log" >&2 || true
        exit 1
    fi
    for layer in "Cork Oak - Young" "Cork Oak - Middle-Aged" "Cork Oak - Old" \
                 "Eucalyptus - Young" "Eucalyptus - Mature" "Eucalyptus - Old" \
                 "Pine - Young" "Pine - Mature" "Pine - Old"; do
        if ! grep -q "${layer}: " "${OUT}/${name}.log"; then
            echo "FAIL: ${name} missing layer ${layer}" >&2
            exit 1
        fi
    done
done
echo "ok: nine generation layers, three families, 108 instances"

diff_stats() {
    python3 scripts/png_diff.py "$1" "$2" |
        sed -E 's/.*mean=([0-9.]+).*differing=([0-9.]+).*/\1 \2/'
}

# A/B: the forest must change the same view substantially.
read -r DIFF_PCT DIFFERING_PCT < <(
    diff_stats "${OUT}/trees_baseline.png" "${OUT}/trees_cork_run1.png"
)
echo "cork vs baseline: mean=${DIFF_PCT} differing=${DIFFERING_PCT}%"
if ! awk -v d="$DIFF_PCT" 'BEGIN{exit !(d > 2.0)}'; then
    echo "FAIL: tree A/B mean diff ${DIFF_PCT} too small" >&2
    exit 1
fi

# Determinism: the same camera and seed must reproduce the same forest.
read -r REPEAT_MEAN REPEAT_PCT < <(
    diff_stats "${OUT}/trees_cork_run1.png" "${OUT}/trees_cork_run2.png"
)
echo "cork run1 vs run2: mean=${REPEAT_MEAN} differing=${REPEAT_PCT}%"
if ! awk -v d="$REPEAT_MEAN" 'BEGIN{exit !(d < 5.0)}'; then
    echo "FAIL: repeated runs do not converge (mean diff ${REPEAT_MEAN})" >&2
    exit 1
fi

# Families must be visually distinct, not three copies of the same grove.
read -r COR_MEAN COR_PCT < <(
    diff_stats "${OUT}/trees_cork_run1.png" "${OUT}/trees_eucalyptus.png"
)
read -r EUC_MEAN EUC_PCT < <(
    diff_stats "${OUT}/trees_eucalyptus.png" "${OUT}/trees_pine.png"
)
echo "cork vs eucalyptus: mean=${COR_MEAN} differing=${COR_PCT}%"
echo "eucalyptus vs pine: mean=${EUC_MEAN} differing=${EUC_PCT}%"
if ! awk -v a="$COR_MEAN" -v b="$EUC_MEAN" 'BEGIN{exit !(a > 3.0 && b > 3.0)}'; then
    echo "FAIL: tree families are not visually distinct" >&2
    exit 1
fi

# Settings toggle: disabling cork must remove the cork grove from its view.
read -r OFF_MEAN OFF_PCT < <(
    diff_stats "${OUT}/trees_cork_run1.png" "${OUT}/trees_cork_off.png"
)
echo "cork on vs cork disabled: mean=${OFF_MEAN} differing=${OFF_PCT}%"
if ! awk -v d="$OFF_MEAN" 'BEGIN{exit !(d > 1.0)}'; then
    echo "FAIL: cork settings toggle did not change the view" >&2
    exit 1
fi

echo
echo "Tree test passed. Captures: ${OUT}/"
