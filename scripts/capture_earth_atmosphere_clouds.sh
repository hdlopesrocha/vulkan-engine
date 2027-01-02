#!/usr/bin/env bash
# Maximum-quality headless captures for TASK 04: Earth spherical atmosphere,
# volumetric procedural clouds and continuous atmospheric entry. Requires
# `make -j8 debug`.
#
# Usage: scripts/capture_earth_atmosphere_clouds.sh [stage ...]
#   stages: orbit space limb upper entry clouds descent surface
#           weather_clear weather_thin weather_dense weather_storm
#           weather_rain weather_haze weather_sunrise weather_night
# Environment: EARTH_ATMOSPHERE_FRAMES (default 4),
#              EARTH_ATMOSPHERE_TIMEOUT (default 900)
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="${EARTH_ATMOSPHERE_CAPTURE_LOG_DIR:-logs/earth-atmosphere-volumetric-clouds}"
mkdir -p "$OUT"
OUT_ABS="$(realpath "$OUT")"
APP_ABS="$(realpath bin/app)"
[ -x "$APP_ABS" ] || { echo "FAIL: bin/app missing (run 'make -j8 debug')" >&2; exit 1; }

XVFB_PID=""
XWAYLAND_PID=""
cleanup_display() {
    [ -n "$XWAYLAND_PID" ] && kill "$XWAYLAND_PID" 2>/dev/null || true
    [ -n "$XVFB_PID" ] && kill "$XVFB_PID" 2>/dev/null || true
}
trap cleanup_display EXIT
start_display() {
    if command -v Xwayland >/dev/null 2>&1 && command -v xauth >/dev/null 2>&1 &&
       [ -n "${WAYLAND_DISPLAY:-}" ]; then
        local num auth_file
        for num in 106 107 108 109 110 111 112 113; do
            [ -e "/tmp/.X${num}-lock" ] && continue
            auth_file="/tmp/opencode/earth-atmo-xauth-${num}"
            rm -f "$auth_file"
            xauth -f "$auth_file" add ":${num}" . 0123456789abcdef0123456789abcdef \
                >/dev/null 2>&1 || true
            Xwayland ":${num}" -rootless -noreset -accessx -core -auth "$auth_file" \
                >"/tmp/opencode/earth-atmo-xwayland-${num}.log" 2>&1 &
            XWAYLAND_PID=$!
            sleep 1.2
            if kill -0 "$XWAYLAND_PID" 2>/dev/null &&
               [ -e "/tmp/.X11-unix/X${num}" ]; then
                export DISPLAY=":${num}"
                export XAUTHORITY="$auth_file"
                unset WAYLAND_DISPLAY
                return 0
            fi
            kill "$XWAYLAND_PID" 2>/dev/null || true
            XWAYLAND_PID=""
        done
    fi
    return 0
}
start_display

RUN_CWD="/tmp/opencode/earth-atmosphere-cwd"
mkdir -p "$RUN_CWD"
for entry in bin/*; do
    name="$(basename "$entry")"
    case "$name" in
        screenshot.png|pipeline_cache.bin|procedural_materials.bin) continue ;;
    esac
    ln -sfn "$(realpath "$entry")" "${RUN_CWD}/${name}"
done
[ -f "${RUN_CWD}/pipeline_cache.bin" ] || cp -f bin/pipeline_cache.bin "${RUN_CWD}/pipeline_cache.bin" 2>/dev/null || true

FRAMES="${EARTH_ATMOSPHERE_FRAMES:-4}"
TIMEOUT="${EARTH_ATMOSPHERE_TIMEOUT:-900}"

run_capture() {
    local view="$1"
    local weather="$2"
    local name="$3"
    shift 3
    local log="${OUT_ABS}/${name}.log"
    local png="${OUT_ABS}/${name}.png"
    local zero_terrain="VULKAN_EARTH_ZERO_TERRAIN=1"
    if [ "$name" = "stage_surface_local" ]; then
        zero_terrain="VULKAN_EARTH_ZERO_TERRAIN=0"
    fi
    set +e
    (cd "$RUN_CWD" && rm -f screenshot.png && \
        env VULKAN_EARTH_SCENE=1 \
            VULKAN_EARTH_VIEW="${view}" \
            VULKAN_EARTH_WEATHER="${weather}" \
            "${zero_terrain}" \
            VULKAN_GRAPHICS_QUALITY=maximum \
            VULKAN_WINDOW_WIDTH=1280 VULKAN_WINDOW_HEIGHT=720 \
            VULKAN_HIDE_UI=1 VULKAN_NO_DROPLETS=1 VULKAN_NO_TREES=1 \
            VULKAN_NO_VEG=1 VULKAN_CLOUDS=1 VULKAN_ATMOSPHERE=1 \
            VULKAN_CLOUD_COVERAGE=0.55 \
            VULKAN_BENCH_REPORT=1 VULKAN_BENCH_EXIT_AFTER="${FRAMES}" \
            "$@" \
            timeout "$TIMEOUT" "$APP_ABS" > "$log" 2>&1)
    local rc=$?
    set -e
    if [ "$rc" -ne 0 ]; then
        echo "FAIL: Earth atmosphere capture '${name}' exited ${rc}" >&2
        tail -40 "$log" >&2 || true
        exit 1
    fi
    if grep -nE 'Validation Error|VUID-|DEVICE_LOST|ERROR: ' "$log" >/dev/null; then
        echo "FAIL: validation error in Earth atmosphere capture '${name}'" >&2
        grep -nE 'Validation Error|VUID-|DEVICE_LOST|ERROR: ' "$log" | head >&2
        exit 1
    fi
    [ -s "${RUN_CWD}/screenshot.png" ] || { echo "FAIL: no screenshot for '${name}'" >&2; exit 1; }
    python3 - "${RUN_CWD}/screenshot.png" "$png" <<'PY'
import shutil, struct, sys
src, dst = sys.argv[1], sys.argv[2]
with open(src, 'rb') as f:
    head = f.read(24)
if head[:8] != b'\x89PNG\r\n\x1a\n':
    raise SystemExit('not a PNG')
w, h = struct.unpack('>II', head[16:24])
if (w, h) != (1280, 720):
    raise SystemExit(f'unexpected capture resolution {w}x{h}, expected 1280x720')
shutil.copyfile(src, dst)
print(f'captured {dst} {w}x{h}')
PY
    grep -E '\[EarthGlobeRenderer\] (initialized|uploaded|atmosphere|first draw)|\[EarthGlobalScene\] persistent|\[Bench\]' "$log" | tail -10 || true
    if ! grep -q '\[EarthGlobeRenderer\] atmosphere:' "$log"; then
        echo "FAIL: Earth atmosphere/cloud pass did not report state in '${name}'" >&2
        exit 1
    fi
    # Atmosphere/cloud captures (except the explicit local-terrain surface
    # comparison) run with VULKAN_EARTH_ZERO_TERRAIN=1: the atmosphere and
    # clouds must render completely with zero detailed terrain chunks at every
    # altitude (independent of chunk residency).
    if [ "$name" != "stage_surface_local" ]; then
        if ! grep -q 'chunks=0 terrainInitialized=0' "$log"; then
            echo "FAIL: view '${name}' did not report zero terrain chunks" >&2
            grep -E '\[EarthGlobalScene\]' "$log" >&2 || true
            exit 1
        fi
        if grep -q 'persistent Earth octree initialized' "$log"; then
            echo "FAIL: view '${name}' initialized octree terrain chunks" >&2
            exit 1
        fi
    else
        if ! grep -q 'persistent Earth octree initialized' "$log"; then
            echo "FAIL: surface_local comparison did not refine local terrain" >&2
            exit 1
        fi
    fi
}

run_stage() {
    local stage="$1"
    case "$stage" in
        orbit) run_capture orbit thin stage_orbit ;;
        space) run_capture space thin stage_space ;;
        limb) run_capture limb thin stage_limb ;;
        upper) run_capture upper thin stage_upper ;;
        entry) run_capture entry thin stage_entry ;;
        clouds) run_capture clouds thin stage_clouds ;;
        descent) run_capture descent thin stage_descent ;;
        surface) run_capture surface clear stage_surface ;;
        surface_local) run_capture surface clear stage_surface_local ;;
        weather_clear) run_capture space clear weather_clear ;;
        weather_thin) run_capture space thin weather_thin ;;
        weather_dense) run_capture space dense weather_dense ;;
        weather_storm) run_capture space storm weather_storm ;;
        weather_rain) run_capture space rain weather_rain ;;
        weather_haze) run_capture space haze weather_haze ;;
        weather_sunrise) run_capture space sunrise weather_sunrise VULKAN_SUN=228,5 ;;
        weather_night) run_capture space night weather_night VULKAN_SUN=228,-18 ;;
        *) echo "unknown stage '${stage}'" >&2; exit 2 ;;
    esac
}

if [ "$#" -gt 0 ]; then
    for stage in "$@"; do run_stage "$stage"; done
else
    for stage in orbit space limb upper entry clouds descent surface surface_local \
                 weather_clear weather_thin weather_dense weather_storm \
                 weather_rain weather_haze weather_sunrise weather_night; do
        run_stage "$stage"
    done
fi
echo "PASS: Earth atmosphere/cloud Maximum captures complete"
