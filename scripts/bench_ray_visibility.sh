#!/usr/bin/env bash
# A/B timing and counter comparison for the ray visibility / opacity system.
#
# Runs each scene twice, once with the visibility/opacity system enabled
# (default) and once with VULKAN_VISIBILITY=0 (original nearest-hit behaviour),
# using identical camera, resolution, quality, hardware and frame count. Writes
# logs and screenshots under logs/ray_visibility_bench/<case>/{on,off}/ and
# prints the [Bench] means plus a png_diff summary.
#
# Usage: scripts/bench_ray_visibility.sh [case ...]
# Cases: displacement visibility lighting main (default: all)
set -euo pipefail
cd "$(dirname "$0")/.."

FRAMES="${VULKAN_BENCH_FRAMES:-32}"
OUT="logs/ray_visibility_bench"
mkdir -p "$OUT"
OUT_ABS="$(realpath "$OUT")"
RUN_CWD="/tmp/opencode/vulkan-ray-visibility-bench-cwd"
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

run_one() {
    local case_name="$1" mode="$2"; shift 2
    local dir="${OUT_ABS}/${case_name}/${mode}"
    mkdir -p "$dir"
    local log="${dir}/run.log"
    (cd "$RUN_CWD" && rm -f screenshot.png && \
        timeout 2400 env VULKAN_HIDE_UI=1 VULKAN_NO_VEG=1 \
            VULKAN_CAMERA_PATH=static VULKAN_BENCH_REPORT=1 \
            VULKAN_BENCH_EXIT_AFTER="${FRAMES}" "$@" ./app > "${log}" 2>&1)
    cp "${RUN_CWD}/screenshot.png" "${dir}/frame.png"
    local bench
    bench=$(grep -E '^\[Bench\] frames=' "$log" | tail -1 || true)
    local gpu
    gpu=$(grep -E '^\[gpu\] total=' "$log" | tail -1 || true)
    echo "  ${case_name}/${mode}: ${bench}"
    if [ -n "$gpu" ]; then echo "    last gpu: ${gpu}"; fi
    if grep -nE 'Validation Error|VUID-|ERROR: |DEVICE_LOST' "$log" >/dev/null; then
        echo "FAIL: validation error in ${case_name}/${mode}" >&2
        exit 1
    fi
}

run_case() {
    local case_name="$1"; shift
    echo "=== bench case: ${case_name} ==="
    run_one "$case_name" on "$@"
    run_one "$case_name" off VULKAN_VISIBILITY=0 "$@"
    local diff
    diff=$(python3 scripts/png_diff.py "${OUT}/${case_name}/on/frame.png" "${OUT}/${case_name}/off/frame.png")
    echo "  on/off pixel diff: ${diff}"
}

cases=("$@")
if [ "${#cases[@]}" -eq 0 ]; then
    cases=(displacement visibility lighting main)
fi
for c in "${cases[@]}"; do
    case "$c" in
        displacement) run_case displacement VULKAN_DISPLACEMENT_TEST=1 ;;
        visibility)   run_case visibility VULKAN_VISIBILITY_TEST=1 ;;
        lighting)     run_case lighting VULKAN_LIGHTING_TEST=1 VULKAN_SHADOWS=1 ;;
        main)         run_case main VULKAN_MAIN_SCENE=1 VULKAN_NO_TREES=1 VULKAN_SHADOWS=1 VULKAN_DIFFUSE_GI=1 VULKAN_GRAPHICS_QUALITY=maximum ;;
        *) echo "unknown case: $c" >&2; exit 2 ;;
    esac
done
echo "ok: benchmark cases complete (logs under ${OUT}/)"
