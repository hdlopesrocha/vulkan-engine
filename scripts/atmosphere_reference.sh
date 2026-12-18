#!/usr/bin/env bash
# Reference scenes A-F + the five comparative configurations from the
# atmospheric validation plan (the handbook src/world/weather/sky/atmosphere chapter, "Reference scenes").
#
# Every run uses the SAME procedural landscape, camera, resolution and frame
# count; only the atmospheric/cloud configuration changes. Outputs land in
# logs/atmosphere-reference/<scene>/<config>.{png,log} (git-ignored) plus a
# machine-readable summary.csv for the report tables.
#
# Matrix: 6 scenes x 5 configurations (scene A skips the two cloud-shadow
# configurations: a clear sky has no cloud to cast one).
#
# Usage:
#   scripts/atmosphere_reference.sh              # full matrix (~45 min)
#   ATMOSPHERE_REF_SCENES="D E" scripts/atmosphere_reference.sh
#   ATMOSPHERE_REF_CONFIGS="none all" scripts/atmosphere_reference.sh
#   ATMOSPHERE_REF_FORCE=1 ...                   # re-run existing captures
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="logs/atmosphere-reference"
mkdir -p "$OUT"
CSV="$OUT/summary.csv"
BIN="./bin/app"
FRAMES="${ATMOSPHERE_REF_FRAMES:-3}"

# Fixed capture conditions: same pose, same resolution, same quality tier.
CAMERA="-512,2048,0,0,-12,0"
COMMON="VULKAN_HIDE_UI=1 VULKAN_GENERATE_SCENE=main VULKAN_ATMOSPHERE_QUALITY=high VULKAN_BENCH_REPORT=1 VULKAN_CAMERA=$CAMERA"

if [ ! -x "$BIN" ]; then
    echo "FAIL: $BIN missing — run 'make -j8 debug' first" >&2
    exit 1
fi
make shaders > /tmp/ref-shaders.log 2>&1 || { echo "FAIL: shader compile" >&2; exit 1; }

# ── Scene conditions ────────────────────────────────────────────────────────
# A clear: no cloud, low density, high sun.
# B static: partial coverage, cloud clock frozen (stationary).
# C moving: partial coverage, live clock, moderate ground fog.
# D dense: high density + steep height falloff (ground mist).
# E sunrise: sun 3 deg above the horizon, lifted scattering.
# F combined: everything at once, fog noise on.
scene_env() {
    case "$1" in
    A) echo "VULKAN_CLOUDS=0 VULKAN_FOG_DENSITY=0.00001 VULKAN_SUN=210,-35" ;;
    B) echo "VULKAN_CLOUDS=1 VULKAN_CLOUD_COVERAGE=0.45 VULKAN_CLOUD_TIME=0 VULKAN_FOG_DENSITY=0.00004 VULKAN_SUN=210,-35" ;;
    C) echo "VULKAN_CLOUDS=1 VULKAN_CLOUD_COVERAGE=0.55 VULKAN_FOG_DENSITY=0.0002 VULKAN_SUN=210,-35" ;;
    D) echo "VULKAN_CLOUDS=1 VULKAN_CLOUD_COVERAGE=0.35 VULKAN_CLOUD_TIME=0 VULKAN_FOG_DENSITY=0.0008 VULKAN_FOG_FALLOFF=0.004 VULKAN_SUN=210,-20" ;;
    E) echo "VULKAN_CLOUDS=1 VULKAN_CLOUD_COVERAGE=0.45 VULKAN_CLOUD_TIME=0 VULKAN_FOG_DENSITY=0.0003 VULKAN_SKY_WARMTH=0.85 VULKAN_SUN=210,-3" ;;
    F) echo "VULKAN_CLOUDS=1 VULKAN_CLOUD_COVERAGE=0.60 VULKAN_FOG_DENSITY=0.0005 VULKAN_FOG_NOISE=0.4 VULKAN_FOG_FALLOFF=0.0025 VULKAN_SUN=210,-18" ;;
    *) echo "" ;;
    esac
}

# ── Comparative configurations ──────────────────────────────────────────────
# 1 none     : original renderer (atmosphere off, clouds off)
# 2 fog      : atmosphere on, scattering blend 0 (fog + aerial perspective only)
# 3 fog+scat : atmosphere on, full scattering, no clouds
# 4 shadow   : clouds on, atmosphere off (cloud shadow transmittance alone)
# 5 all      : everything on
config_env() {
    case "$1" in
    none)     echo "VULKAN_ATMOSPHERE=0 VULKAN_CLOUDS=0" ;;
    fog)      echo "VULKAN_ATMOSPHERE=1 VULKAN_SCATTER_STRENGTH=0 VULKAN_CLOUDS=0" ;;
    fog+scat) echo "VULKAN_ATMOSPHERE=1 VULKAN_SCATTER_STRENGTH=1 VULKAN_CLOUDS=0" ;;
    shadow)   echo "VULKAN_ATMOSPHERE=0 VULKAN_CLOUDS=1" ;;
    all)      echo "VULKAN_ATMOSPHERE=1 VULKAN_SCATTER_STRENGTH=1 VULKAN_CLOUDS=1" ;;
    *) echo "" ;;
    esac
}

SCENES="${ATMOSPHERE_REF_SCENES:-A B C D E F}"
CONFIGS="${ATMOSPHERE_REF_CONFIGS:-none fog fog+scat shadow all}"
FORCE="${ATMOSPHERE_REF_FORCE:-0}"

if [ ! -f "$CSV" ]; then
    echo "scene,config,frames,gpu_ms,post_ms,sky_ms,cpu_update_ms,cpu_record_ms,validation" > "$CSV"
fi

# run_one <scene> <config>
run_one() {
    local scene="$1" config="$2"
    local dir="$OUT/$scene"
    local png="$dir/$config.png" log="$dir/$config.log"
    mkdir -p "$dir"
    # Scene A has no cloud to shadow with: those configurations are skipped.
    if [ "$scene" = "A" ] && { [ "$config" = "shadow" ] || [ "$config" = "all" ]; }; then
        printf '%s,%s,0,,,,,,n/a-clear-sky\n' "$scene" "$config" >> "$CSV"
        return 0
    fi
    if [ -f "$png" ] && [ -f "$log" ] && [ "$FORCE" != "1" ]; then
        echo "skip: $scene/$config (already captured)"
        return 0
    fi
    echo "=== reference scene $scene / $config ==="
    # shellcheck disable=SC2086
    (
        cd bin
        rm -f screenshot.png
        env $COMMON $(scene_env "$scene") $(config_env "$config") \
            VULKAN_BENCH_EXIT_AFTER="$FRAMES" \
            timeout 1500 ./app > "../$log" 2>&1
    ) || { echo "FAIL: $scene/$config exited non-zero" >&2; exit 1; }

    local validation=ok
    if grep -qE 'Validation Error|VUID-|DEVICE_LOST' "$log"; then
        validation=FAIL
        echo "FAIL: validation error in $scene/$config" >&2
        grep -E 'Validation Error|VUID-|DEVICE_LOST' "$log" | head -5 >&2
    fi
    cp bin/screenshot.png "$png"

    # Parse the [Bench] line: frames=N gpu=.. post=.. sky=.. cpu_update=.. cpu_record=..
    local line; line="$(grep '\[Bench\] frames=' "$log" | tail -1 || true)"
    local frames=0 gpu="" post="" sky="" cup="" crp=""
    if [ -n "$line" ]; then
        frames=$(sed -n 's/.*frames=\([0-9]*\).*/\1/p' <<< "$line")
        gpu=$(sed -n 's/.*gpu=\([0-9.]*\).*/\1/p' <<< "$line")
        post=$(sed -n 's/.*post=\([0-9.]*\).*/\1/p' <<< "$line")
        sky=$(sed -n 's/.*sky=\([0-9.]*\).*/\1/p' <<< "$line")
        cup=$(sed -n 's/.*cpu_update=\([0-9.]*\).*/\1/p' <<< "$line")
        crp=$(sed -n 's/.*cpu_record=\([0-9.]*\).*/\1/p' <<< "$line")
    fi
    printf '%s,%s,%s,%s,%s,%s,%s,%s,%s\n' \
        "$scene" "$config" "$frames" "$gpu" "$post" "$sky" "$cup" "$crp" "$validation" >> "$CSV"
    echo "ok: $scene/$config (gpu=${gpu}ms post=${post}ms)"
}

for scene in $SCENES; do
    for config in $CONFIGS; do
        run_one "$scene" "$config"
    done
done

echo
echo "Reference matrix complete. Captures + logs: $OUT/"
echo "Summary: $CSV"
