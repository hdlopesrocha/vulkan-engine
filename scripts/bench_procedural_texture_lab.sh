#!/usr/bin/env bash
# Measures the Procedural Texture Lab's real GPU composition cost as the
# number of active material entries grows (1, 2, 4, 8). Uses the existing
# [Bench] report (actual GPU timestamps, traversal + solid frame costs) and
# saves each run under logs/procedural_texture_lab/profile_active_N.{log,json}.
#
# Usage: scripts/bench_procedural_texture_lab.sh
# Optional: LAB_BENCH_FRAMES=24
set -euo pipefail
cd "$(dirname "$0")/.."

FRAMES="${LAB_BENCH_FRAMES:-24}"
OUT="logs/procedural_texture_lab"
mkdir -p "$OUT"
BIN="./bin/app"
if [ ! -x "$BIN" ]; then
    echo "FAIL: $BIN missing - run 'make -j8 debug' first" >&2
    exit 1
fi
APP_ABS="$(realpath "$BIN")"
OUT_ABS="$(realpath "$OUT")"
RUN_CWD="/tmp/opencode/procedural-texture-lab-bench-cwd"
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

# Warm the pipeline cache once with the lab scene.
set +e
(cd "$RUN_CWD" && rm -f screenshot.png && \
    env VULKAN_HIDE_UI=1 VULKAN_NO_VEG=1 VULKAN_NO_TREES=1 \
        VULKAN_BENCH_EXIT_AFTER=2 \
        VULKAN_PROCEDURAL_TEXTURE_LAB=1 VULKAN_LAB_PRESET="Rock + Moss" \
        timeout 900 "$APP_ABS" > "${OUT_ABS}/profile_warmup.log" 2>&1)
rc=$?
set -e
if [ "$rc" -ne 0 ]; then
    echo "FAIL: warmup exited with status $rc" >&2
    tail -20 "${OUT}/profile_warmup.log" >&2 || true
    exit 1
fi

for n in 1 2 4 8; do
    log="${OUT}/profile_active_${n}.log"
    set +e
    (cd "$RUN_CWD" && rm -f screenshot.png && \
        env VULKAN_HIDE_UI=1 VULKAN_NO_VEG=1 VULKAN_NO_TREES=1 \
            VULKAN_BENCH_EXIT_AFTER="$FRAMES" \
            VULKAN_BENCH_REPORT=1 VULKAN_LAB_STATS=1 \
            VULKAN_PROCEDURAL_TEXTURE_LAB=1 \
            VULKAN_LAB_PRESET="Rock + Moss" \
            VULKAN_LAB_FILL_ENTRIES=8 \
            VULKAN_LAB_MAX_ACTIVE="$n" \
            timeout 900 "$APP_ABS" > "${OUT_ABS}/profile_active_${n}.log" 2>&1)
    rc=$?
    set -e
    if [ "$rc" -ne 0 ]; then
        echo "FAIL: profile active=$n exited with status $rc" >&2
        tail -20 "$log" >&2 || true
        exit 1
    fi
    if grep -nE 'Validation Error|VUID-|DEVICE_LOST' "$log" >/dev/null; then
        echo "FAIL: validation error in profile active=$n" >&2
        grep -nE 'Validation Error|VUID-|DEVICE_LOST' "$log" | head >&2
        exit 1
    fi
    bench="$(grep -m1 '^\[Bench\] frames=' "$log" || true)"
    if [ -z "$bench" ]; then
        echo "FAIL: missing [Bench] report for active=$n" >&2
        exit 1
    fi
    gpu="$(printf '%s\n' "$bench" | sed -n 's/.* gpu=\([0-9.]*\).*/\1/p')"
    traversal="$(printf '%s\n' "$bench" | sed -n 's/.* traversal=\([0-9.]*\).*/\1/p')"
    solid="$(printf '%s\n' "$bench" | sed -n 's/.* solid=\([0-9.]*\).*/\1/p')"
    printf 'active=%s gpu_ms=%s traversal_ms=%s solid_ms=%s\n' "$n" "$gpu" "$traversal" "$solid"
    printf '{"active":%s,"gpu_ms":%s,"traversal_ms":%s,"solid_ms":%s,"frames":%s}\n' \
        "$n" "${gpu:-0}" "${traversal:-0}" "${solid:-0}" "$FRAMES" \
        > "${OUT}/profile_active_${n}.json"
done
