#!/usr/bin/env bash
# Lighting Test performance sweep (scene-owned lights).
#
# Runs the dedicated `lighting-test` scene with the initial light profiles
# selected by VULKAN_LIGHT_PROFILE / VULKAN_LIGHT_COUNT and records the
# steady-state [Bench] line for each. The profiles only choose the scene's
# initial collection; rendering uses the normal scene-light path.
#
# Usage: scripts/test_lighting_scene.sh
#   LIGHT_FRAMES=64         ready frames per profile
#   LIGHT_PROFILES="..."     profiles to run (default: directional point points mixed)
#   LIGHT_SCALING=1          also run point counts 1,4,8,16,32
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="logs/lighting-scene"
mkdir -p "$OUT"
BIN="./bin/app"
FRAMES="${LIGHT_FRAMES:-64}"
PROFILES="${LIGHT_PROFILES:-directional point points mixed}"
SCALING="${LIGHT_SCALING:-1}"

if [ ! -x "$BIN" ]; then
    echo "FAIL: $BIN missing — run 'make -j8 debug' first" >&2
    exit 1
fi
make shaders > "${TMPDIR:-/tmp}/lighting_shaders.log" 2>&1 \
    || { echo "FAIL: shader compile" >&2; exit 1; }

run_case() {
    local tag="$1"
    shift
    local log="$OUT/$tag.log"
    echo "=== $tag ==="
    (
        cd bin
        env VULKAN_LIGHTING_TEST=1 VULKAN_HIDE_UI=1 VULKAN_SHADOWS=1 \
            VULKAN_BENCH_REPORT=1 VULKAN_BENCH_EXIT_AFTER="$FRAMES" \
            "$@" ./app > "../$log" 2>&1
    ) || { echo "FAIL: $tag exited non-zero (see $log)" >&2; exit 1; }
    if grep -qE 'Validation Error|VUID-|DEVICE_LOST' "$log"; then
        echo "FAIL: validation error in $tag (see $log)" >&2
        exit 1
    fi
    grep -m1 '^\[Bench\] frames=' "$log" || {
        echo "FAIL: no [Bench] summary in $tag" >&2
        exit 1
    }
}

printf '%-16s %10s %10s %10s %10s %10s\n' \
    "profile" "gpu_ms" "cpu_ubo_ms" "cpu_update_ms" "traversal" "solid"
extract() { # extract <key> <line>
    sed -n "s/.*[[:space:]]$1=\\([^[:space:]]*\\).*/\\1/p" <<<"$2"
}

summarize() {
    local tag="$1" line="$2"
    printf '%-16s %10s %10s %10s %10s %10s\n' "$tag" \
        "$(extract gpu "$line")" "$(extract cpu_record_ubo "$line")" \
        "$(extract cpu_update "$line")" "$(extract traversal "$line")" \
        "$(extract solid "$line")"
}

for profile in $PROFILES; do
    run_case "$profile" VULKAN_LIGHT_PROFILE="$profile" >/dev/null
    line=$(grep -m1 '^\[Bench\] frames=' "$OUT/$profile.log")
    summarize "$profile" "$line"
done

if [ "$SCALING" = "1" ]; then
    echo
    printf '%-16s %10s %10s %10s %10s %10s\n' \
        "points" "gpu_ms" "cpu_ubo_ms" "cpu_update_ms" "traversal" "solid"
    for count in 1 4 8 16 32; do
        tag="points-$count"
        run_case "$tag" VULKAN_LIGHT_PROFILE=points \
            VULKAN_LIGHT_COUNT="$count" >/dev/null
        line=$(grep -m1 '^\[Bench\] frames=' "$OUT/$tag.log")
        summarize "$count" "$line"
    done
fi

echo
echo "Raw logs: $OUT/"
