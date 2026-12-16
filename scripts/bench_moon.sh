#!/usr/bin/env bash
# Measured AMD Radeon 680M benchmark for the Moon / Moonlight system.
# Uses the Realism Test scene with the persistent warm pipeline cache and
# VULKAN_BENCH_REPORT=1. Cases isolate Moonlight on/off, Moon shadows, phase,
# Moon Illusion, clouds and a Moonless baseline.
#
# Usage: scripts/bench_moon.sh
# Environment: BENCH_FRAMES (default 8), BENCH_TIMEOUT (default 600),
#              OUT (default logs/moon_bench)
set -euo pipefail
cd "$(dirname "$0")/.."

FRAMES="${BENCH_FRAMES:-8}"
TIMEOUT="${BENCH_TIMEOUT:-600}"
OUT="${OUT:-logs/moon_bench}"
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
printf '%s\n' "case,gpu_ms,post_ms,sky_ms,traversal_ms,solid_ms,gpu_median_ms,gpu_p95_ms,cpu_update_ms,status" > "$CSV"

COMMON_ENV=(
    VULKAN_REALISM_TEST=1
    VULKAN_HIDE_UI=1
    VULKAN_NO_VEG=1
    VULKAN_NO_TREES=1
    VULKAN_NO_DROPLETS=1
    VULKAN_GRAPHICS_QUALITY=minimal
    VULKAN_DISPLACEMENT=0
    VULKAN_CLOUDS=0
    VULKAN_SHADOWS=1
    VULKAN_ATMOSPHERE=1
    VULKAN_ATMOSPHERE_RAYS=1
    VULKAN_SEASON=summer
    VULKAN_WEATHER=clear
    VULKAN_TIME=night
    VULKAN_CLOUD_TIME=0
    VULKAN_REALISM_VIEW=0
    VULKAN_BENCH_REPORT=1
)

run_case() {
    local name="$1"; shift
    local log="${OUT_ABS}/${name}.log"
    set +e
    (cd "$RUN_CWD" && rm -f screenshot.png && \
        env "${COMMON_ENV[@]}" VULKAN_BENCH_EXIT_AFTER="${FRAMES}" "$@" \
            timeout "$TIMEOUT" "$APP_ABS" > "$log" 2>&1)
    local rc=$?
    set -e
    if [ "$rc" -ne 0 ]; then
        echo "FAIL: moon bench '${name}' exited ${rc}" >&2
        tail -20 "$log" >&2 || true
        exit 1
    fi
    if grep -nE 'Validation Error|VUID-|DEVICE_LOST' "$log" >/dev/null; then
        echo "FAIL: validation error in moon bench '${name}'" >&2
        exit 1
    fi
    local line
    line="$(grep '^\[Bench\] frames=' "$log" | tail -1 || true)"
    [ -n "$line" ] || { echo "FAIL: missing bench line in ${name}" >&2; exit 1; }
    local gpu post sky trav solid med p95 upd
    gpu="$(sed -n 's/.* gpu=\([0-9.]*\).*/\1/p' <<<"$line")"
    post="$(sed -n 's/.* post=\([0-9.]*\).*/\1/p' <<<"$line")"
    sky="$(sed -n 's/.* sky=\([0-9.]*\).*/\1/p' <<<"$line")"
    trav="$(sed -n 's/.* traversal=\([0-9.]*\).*/\1/p' <<<"$line")"
    solid="$(sed -n 's/.* solid=\([0-9.]*\).*/\1/p' <<<"$line")"
    med="$(sed -n 's/.* gpu_median=\([0-9.]*\).*/\1/p' <<<"$line")"
    p95="$(sed -n 's/.* gpu_p95=\([0-9.]*\).*/\1/p' <<<"$line")"
    upd="$(sed -n 's/.* cpu_update=\([0-9.]*\).*/\1/p' <<<"$line")"
    printf '%s\n' "${name},${gpu},${post},${sky},${trav},${solid},${med},${p95},${upd},ok" >> "$CSV"
    printf '  %-26s gpu=%8.3f post=%6.3f sky=%6.3f trav=%8.3f solid=%7.3f median=%8.3f cpu_upd=%6.3f\n' \
        "$name" "$gpu" "$post" "$sky" "$trav" "$solid" "$med" "$upd"
}

run_case moon_off VULKAN_MOON_OFF=1 VULKAN_SUN=135,20,0 VULKAN_MOON=135,20
run_case new_moon VULKAN_SUN=315,20,0 VULKAN_MOON=135,-20
run_case quarter_moon VULKAN_SUN=230.392,14.478,0 VULKAN_MOON=135,20
run_case full_moon VULKAN_SUN=135,20,0 VULKAN_MOON=135,20
run_case full_moon_no_shadows VULKAN_SUN=135,20,0 VULKAN_MOON=135,20 VULKAN_MOONLIGHT_SHADOWS=0
run_case full_moon_no_atmo_atten VULKAN_SUN=135,20,0 VULKAN_MOON=135,20 VULKAN_MOONLIGHT_ATMO=0
run_case moon_illusion_max VULKAN_SUN=135,20,0 VULKAN_MOON=135,20 VULKAN_MOON_ILLUSION_MAX=1.6
run_case moon_halo_off VULKAN_SUN=135,20,0 VULKAN_MOON=135,20 VULKAN_MOON_HALO=0

echo "ok: Moon/Moonlight benchmark -> ${CSV}"
