#!/usr/bin/env bash
# Bladed-grass regression test.
#
# Guards the main-view vegetation cull: vegetation chunks are published from
# the raymarch table, but the merged IndirectRenderer.comp dispatch reads their
# flat AABB/instance table from descriptor binding 24. When that binding was
# left on the dummy cascade buffer after CSM shadows were removed, the cull
# emitted zero blade/impostor commands and no grass was drawn.
#
# The test renders the same ground-level Main scene with grass on and off and
# checks that the placement ran and the resulting images differ. Trees are
# disabled to keep the scene build fast; the grass path is independent of them.
#
# Usage: scripts/test_grass.sh
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="logs/grass"
mkdir -p "$OUT"
OUT_ABS="$(realpath "$OUT")"
FRAMES="${VULKAN_TEST_FRAMES:-90}"
BIN="./bin/app"

if [ ! -x "$BIN" ]; then
    echo "FAIL: $BIN missing - run 'make -j8 debug' first" >&2
    exit 1
fi
APP_ABS="$(realpath "$BIN")"

# Isolated CWD: screenshot.png/pipeline_cache.bin are CWD-relative and another
# session may run the same binary from bin/.
RUN_CWD="/tmp/opencode/vulkan-grass-test-cwd"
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

CAMERA="-1102,120,643,0,-5,0"

capture() {
    local name="$1"
    shift
    local attempt=1
    while true; do
        (
            cd "$RUN_CWD"
            rm -f screenshot.png
            env VULKAN_MAIN_SCENE=1 VULKAN_HIDE_UI=1 VULKAN_NO_TREES=1 \
                VULKAN_CLOUD_TIME=0 VULKAN_CAMERA="$CAMERA" \
                VULKAN_BENCH_EXIT_AFTER="$FRAMES" "$@" \
                timeout 600 "$APP_ABS" > "${OUT_ABS}/${name}.log" 2>&1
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
    if ! grep -qE '\[veg\] raymarch placement: samples=[1-9]' "${OUT}/${name}.log"; then
        echo "FAIL: ${name} produced no grass placement" >&2
        grep -E '\[veg\] raymarch placement' "${OUT}/${name}.log" >&2 || true
        exit 1
    fi
    if [ ! -s "${RUN_CWD}/screenshot.png" ]; then
        echo "FAIL: ${name} produced no screenshot" >&2
        exit 1
    fi
    cp "${RUN_CWD}/screenshot.png" "${OUT}/${name}.png"
    echo "ok: ${name}"
}

capture grass_on VULKAN_GRASS=1
capture grass_off VULKAN_NO_VEG=1

read -r DIFF_PCT DIFFERING_PCT < <(
    python3 scripts/png_diff.py "${OUT}/grass_on.png" "${OUT}/grass_off.png" |
        sed -E 's/.*mean=([0-9.]+).*differing=([0-9.]+).*/\1 \2/'
)
echo "grass on vs off: mean=${DIFF_PCT} differing=${DIFFERING_PCT}%"
if ! awk -v d="$DIFF_PCT" 'BEGIN{exit !(d > 1.0)}'; then
    echo "FAIL: grass A/B mean diff ${DIFF_PCT} too small (no blades drawn?)" >&2
    exit 1
fi

echo
echo "Grass test passed. Captures: ${OUT}/"
