#!/usr/bin/env bash
# Forest biome placement regression test.
#
# Guards the MainSceneLoader forest change: the Trees layer must contain many
# instances of ONE generated tree, grouped into compact groves on the
# grass-bearing biomes. The same fixed camera is rendered several times with
# the shared default scene so the logs and captures prove:
#   * the loader places 96 instances in six forest patches,
#   * every instance comes from the single generated forest tree,
#   * the forest actually covers the terrain region (A/B against no trees),
#   * repeated runs place the same deterministic forest (small pixel diff),
#   * no validation errors are introduced.
#
# Usage: scripts/test_forests.sh
# Cameras are derived from the deterministic patch centroids printed by
# MainSceneLoader; VULKAN_TEST_FRAMES tunes the post-load capture delay.
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="logs/forests"
mkdir -p "$OUT"
OUT_ABS="$(realpath "$OUT")"
FRAMES="${VULKAN_TEST_FRAMES:-4}"
BIN="./bin/app"

if [ ! -x "$BIN" ]; then
    echo "FAIL: $BIN missing - run 'make -j8 debug' first" >&2
    exit 1
fi
APP_ABS="$(realpath "$BIN")"

# Run from an isolated CWD: the app writes screenshot.png and pipeline_cache.bin
# relative to CWD, and another agent/user session may be running the same binary
# from bin/. Symlink the read-only runtime resources and keep the mutable files
# in /tmp so captures never race and no untracked links land in the repo.
RUN_CWD="/tmp/opencode/vulkan-forest-test-cwd"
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

# Patch 0 and patch 1 centroids from the default 96-tree layout.
CAM_PATCH0="-990,300,450,0,-15,0"
CAM_PATCH1="-1494,330,1930,0,-15,0"

capture() {
    local name="$1" pose="$2" trees="$3"
    local attempt=1
    while true; do
        (
            cd "$RUN_CWD"
            rm -f screenshot.png
            env VULKAN_MAIN_SCENE=1 VULKAN_HIDE_UI=1 VULKAN_NO_VEG=1 \
                VULKAN_CLOUD_TIME=0 VULKAN_FOREST_TREES="$trees" \
                VULKAN_CAMERA="$pose" VULKAN_BENCH_EXIT_AFTER="$FRAMES" \
                timeout 900 "$APP_ABS" > "${OUT_ABS}/${name}.log" 2>&1
        ) && break
        # A concurrent build may relink bin/app between the executable check
        # and the launch; retry that transient ETXTBSY/permission case.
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

# Baseline: same camera, no tree instances. The forest A/B is measured
# against this frame.
capture forest_baseline "$CAM_PATCH0" 0
if ! grep -q "forests: 0 patches, 0 tree instances" "${OUT}/forest_baseline.log"; then
    echo "FAIL: baseline unexpectedly placed trees" >&2
    grep -E "forests:" "${OUT}/forest_baseline.log" >&2 || true
    exit 1
fi

capture forest_patch0_run1 "$CAM_PATCH0" 96
capture forest_patch0_run2 "$CAM_PATCH0" 96
capture forest_patch0_run3 "$CAM_PATCH0" 96
capture forest_patch1 "$CAM_PATCH1" 96

for name in forest_patch0_run1 forest_patch0_run2 forest_patch0_run3 forest_patch1; do
    if ! grep -q "forests: 6 patches, 96 tree instances" "${OUT}/${name}.log"; then
        echo "FAIL: ${name} did not place the expected 6 x 96 forest" >&2
        grep -E "forests:|forest patch" "${OUT}/${name}.log" | head >&2 || true
        exit 1
    fi
    if ! grep -q "instances from one generated tree" "${OUT}/${name}.log"; then
        echo "FAIL: ${name} did not reuse the single generated tree" >&2
        exit 1
    fi
done
echo "ok: six forest patches, 96 instances of one generated tree"

# A/B: the forest must change the same view substantially.
read -r DIFF_PCT DIFFERING_PCT < <(
    python3 scripts/png_diff.py "${OUT}/forest_baseline.png" \
        "${OUT}/forest_patch0_run1.png" |
        sed -E 's/.*mean=([0-9.]+).*differing=([0-9.]+).*/\1 \2/'
)
echo "forest vs baseline: mean=${DIFF_PCT} differing=${DIFFERING_PCT}%"
if ! awk -v d="$DIFF_PCT" 'BEGIN{exit !(d > 2.0)}'; then
    echo "FAIL: forest A/B mean diff ${DIFF_PCT} too small" >&2
    exit 1
fi

# Determinism: the same camera and seed must reproduce the same forest. The
# sky/water still animate slightly, so allow a small residual diff.
read -r REPEAT_MEAN REPEAT_PCT < <(
    python3 scripts/png_diff.py "${OUT}/forest_patch0_run1.png" \
        "${OUT}/forest_patch0_run2.png" |
        sed -E 's/.*mean=([0-9.]+).*differing=([0-9.]+).*/\1 \2/'
)
echo "run1 vs run2: mean=${REPEAT_MEAN} differing=${REPEAT_PCT}%"
if ! awk -v d="$REPEAT_MEAN" 'BEGIN{exit !(d < 5.0)}'; then
    echo "FAIL: repeated runs do not converge (mean diff ${REPEAT_MEAN})" >&2
    exit 1
fi

# The forest replaces brown ground with green canopy: the lower frame must be
# greener than the no-tree baseline.
region_stats() {
    python3 scripts/png_region_stats.py "$1" 0 0.35 1 1 |
        sed -E 's/mean=([0-9.]+),([0-9.]+),[0-9.]+.*/\1 \2/'
}
read -r BASE_R BASE_G < <(region_stats "${OUT}/forest_baseline.png")
read -r FOREST_R FOREST_G < <(region_stats "${OUT}/forest_patch0_run1.png")
BASE_GREEN=$(awk -v r="$BASE_R" -v g="$BASE_G" 'BEGIN{print g-r}')
FOREST_GREEN=$(awk -v r="$FOREST_R" -v g="$FOREST_G" 'BEGIN{print g-r}')
echo "lower-frame green dominance: baseline=${BASE_GREEN} forest=${FOREST_GREEN}"
if ! awk -v b="$BASE_GREEN" -v f="$FOREST_GREEN" 'BEGIN{exit !(f > b + 4.0)}'; then
    echo "FAIL: forest does not add green canopy over the baseline" >&2
    exit 1
fi

echo
echo "Forest test passed. Captures: ${OUT}/"
