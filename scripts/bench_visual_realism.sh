#!/usr/bin/env bash
# Measured AMD Radeon 680M benchmark for the visual-realism iteration.
# Uses the dedicated Realism Test scene and the persistent warm pipeline cache
# so only steady-state GPU/CPU frame cost is measured. Each case runs with
# VULKAN_BENCH_REPORT=1 and records the [Bench] mean/median/p95 lines.
#
# Usage: scripts/bench_visual_realism.sh
# Environment: BENCH_FRAMES (default 12), BENCH_TIMEOUT (default 600),
#              OUT (default logs/visual_realism_bench)
set -euo pipefail
cd "$(dirname "$0")/.."

FRAMES="${BENCH_FRAMES:-12}"
TIMEOUT="${BENCH_TIMEOUT:-600}"
OUT="${OUT:-logs/visual_realism_bench}"
APP_ABS="$(realpath bin/app)"
[ -x "$APP_ABS" ] || { echo "FAIL: bin/app missing (run 'make -j8 debug')" >&2; exit 1; }
mkdir -p "$OUT"
OUT_ABS="$(realpath "$OUT")"

RUN_CWD="/tmp/opencode/visual-realism-cwd"
mkdir -p "$RUN_CWD"
for entry in bin/*; do
    name="$(basename "$entry")"
    case "$name" in screenshot.png|pipeline_cache.bin|procedural_materials.bin) continue ;; esac
    ln -sfn "$(realpath "$entry")" "${RUN_CWD}/${name}"
done
[ -f "${RUN_CWD}/pipeline_cache.bin" ] || cp -f bin/pipeline_cache.bin "${RUN_CWD}/pipeline_cache.bin"

CSV="${OUT}/results.csv"
printf '%s\n' "case,view,gpu_ms,traversal_ms,solid_ms,gpu_median_ms,gpu_p95_ms,cpu_update_ms,status" > "$CSV"

COMMON_ENV=(
    VULKAN_REALISM_TEST=1
    VULKAN_HIDE_UI=1
    VULKAN_NO_TREES=1
    VULKAN_NO_DROPLETS=1
    VULKAN_GRAPHICS_QUALITY=minimal
    VULKAN_DISPLACEMENT=0
    VULKAN_SHADOWS=1
    VULKAN_REFLECTIONS=1
    VULKAN_REFRACTIONS=1
    VULKAN_CLOUDS=1
    VULKAN_ATMOSPHERE=1
    VULKAN_ATMOSPHERE_RAYS=1
    VULKAN_SEASON=summer
    VULKAN_WEATHER=partly
    VULKAN_TIME=afternoon
    VULKAN_SNOW=1
    VULKAN_SNOW_AMOUNT=0.9
    VULKAN_SNOW_HEIGHT=1.2
    VULKAN_SNOW_TEMP=-6
    VULKAN_BENCH_REPORT=1
)

run_case() {
    local name="$1" view="$2"; shift 2
    local log="${OUT_ABS}/${name}.log"
    set +e
    (cd "$RUN_CWD" && rm -f screenshot.png && \
        env "${COMMON_ENV[@]}" VULKAN_REALISM_VIEW="${view}" \
            VULKAN_BENCH_EXIT_AFTER="${FRAMES}" "$@" \
            timeout "$TIMEOUT" "$APP_ABS" > "$log" 2>&1)
    local rc=$?
    set -e
    if [ "$rc" -ne 0 ]; then
        echo "FAIL: bench '${name}' exited ${rc}" >&2; tail -20 "$log" >&2 || true; exit 1
    fi
    if grep -nE 'Validation Error|VUID-|DEVICE_LOST' "$log" >/dev/null; then
        echo "FAIL: validation error in '${name}'" >&2; exit 1
    fi
    local line
    line="$(grep '^\[Bench\] frames=' "$log" | tail -1 || true)"
    [ -n "$line" ] || { echo "FAIL: missing bench line in ${name}" >&2; exit 1; }
    local gpu trav solid med p95 upd
    gpu="$(sed -n 's/.* gpu=\([0-9.]*\).*/\1/p' <<<"$line")"
    trav="$(sed -n 's/.* traversal=\([0-9.]*\).*/\1/p' <<<"$line")"
    solid="$(sed -n 's/.* solid=\([0-9.]*\).*/\1/p' <<<"$line")"
    med="$(sed -n 's/.* gpu_median=\([0-9.]*\).*/\1/p' <<<"$line")"
    p95="$(sed -n 's/.* gpu_p95=\([0-9.]*\).*/\1/p' <<<"$line")"
    upd="$(sed -n 's/.* cpu_update=\([0-9.]*\).*/\1/p' <<<"$line")"
    printf '%s\n' "${name},${view},${gpu},${trav},${solid},${med},${p95},${upd},ok" >> "$CSV"
    printf '  %-24s gpu=%8.3f traversal=%8.3f solid=%7.3f median=%8.3f p95=%8.3f cpu_upd=%6.3f\n' \
        "$name" "$gpu" "$trav" "$solid" "$med" "$p95" "$upd"
}

# Steady overview/shoreline baselines and per-feature A/B toggles.
run_case overview_default      0
run_case overview_wet_snow     0 VULKAN_SNOW_TEMP=0.8
run_case overview_no_snow      0 VULKAN_SNOW=0
run_case overview_grass        0 VULKAN_GRASS=1 VULKAN_SNOW=0
run_case shore_default         1 VULKAN_SNOW=0
run_case shore_no_foam         1 VULKAN_SNOW=0 VULKAN_WATER_FOAM=0
run_case shore_no_reflections  1 VULKAN_SNOW=0 VULKAN_REFLECTIONS=0
run_case shore_no_refractions  1 VULKAN_SNOW=0 VULKAN_REFRACTIONS=0

echo "ok: visual realism benchmark -> ${CSV}"
