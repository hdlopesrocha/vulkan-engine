#!/usr/bin/env bash
# Maximum-quality headless captures of the persistent Moon-local lunar octree
# scene (assets/scenes/moon-terrain.vkscene). Captures the far globe, regional,
# local and maximum-resolution near-surface LOD tiers through the existing
# SDF octree raymarcher and shadow/lighting path. Requires `make -j8 debug`.
#
# Usage: scripts/capture_moon_octree.sh [view ...]
#   views: far regional local surface (default: all four)
# Environment: MOON_CAPTURE_FRAMES (default 6), MOON_CAPTURE_TIMEOUT (600)
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="${MOON_CAPTURE_LOG_DIR:-logs/moon-persistent-octree}"
mkdir -p "$OUT"
OUT_ABS="$(realpath "$OUT")"
APP_ABS="$(realpath bin/app)"
[ -x "$APP_ABS" ] || { echo "FAIL: bin/app missing (run 'make -j8 debug')" >&2; exit 1; }

# A private nested Xwayland display on the active Wayland session keeps
# DRI3/Present so the engine selects the real RADV hardware device; the shared
# :0 display may be blocked by another GPU client. Falls back to Xvfb only if
# Xwayland/xauth is unavailable (software WARP is not valid hardware evidence).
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
        for num in 96 97 98 99 100 101 102 103; do
            [ -e "/tmp/.X${num}-lock" ] && continue
            auth_file="/tmp/opencode/moon-octree-xauth-${num}"
            rm -f "$auth_file"
            xauth -f "$auth_file" add ":${num}" . 0123456789abcdef0123456789abcdef                 >/dev/null 2>&1 || true
            Xwayland ":${num}" -rootless -noreset -accessx -core -auth "$auth_file" \
                >"/tmp/opencode/moon-octree-xwayland-${num}.log" 2>&1 &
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

RUN_CWD="/tmp/opencode/moon-octree-cwd"
mkdir -p "$RUN_CWD"
for entry in bin/*; do
    name="$(basename "$entry")"
    case "$name" in
        screenshot.png|pipeline_cache.bin|procedural_materials.bin) continue ;;
    esac
    ln -sfn "$(realpath "$entry")" "${RUN_CWD}/${name}"
done
[ -f "${RUN_CWD}/pipeline_cache.bin" ] || cp -f bin/pipeline_cache.bin "${RUN_CWD}/pipeline_cache.bin" 2>/dev/null || true

FRAMES="${MOON_CAPTURE_FRAMES:-6}"
TIMEOUT="${MOON_CAPTURE_TIMEOUT:-600}"

run_view() {
    local view="$1"
    local name="moon_${view}"
    local log="${OUT_ABS}/${name}.log"
    local png="${OUT_ABS}/${name}.png"
    set +e
    (cd "$RUN_CWD" && rm -f screenshot.png && \
        env VULKAN_MOON_SCENE=1 \
            VULKAN_MOON_VIEW="${view}" \
            VULKAN_GRAPHICS_QUALITY=maximum \
            VULKAN_HIDE_UI=1 VULKAN_NO_DROPLETS=1 VULKAN_NO_TREES=1 \
            VULKAN_NO_VEG=1 VULKAN_CLOUDS=0 VULKAN_ATMOSPHERE=0 \
            VULKAN_BENCH_REPORT=1 VULKAN_BENCH_EXIT_AFTER="${FRAMES}" \
            timeout "$TIMEOUT" "$APP_ABS" > "$log" 2>&1)
    local rc=$?
    set -e
    if [ "$rc" -ne 0 ]; then
        echo "FAIL: lunar capture '${name}' exited ${rc}" >&2
        tail -30 "$log" >&2 || true
        exit 1
    fi
    if grep -nE 'Validation Error|VUID-|DEVICE_LOST' "$log" >/dev/null; then
        echo "FAIL: validation error in lunar capture '${name}'" >&2
        grep -nE 'Validation Error|VUID-|DEVICE_LOST' "$log" | head >&2
        exit 1
    fi
    [ -s "${RUN_CWD}/screenshot.png" ] || { echo "FAIL: no screenshot for '${name}'" >&2; exit 1; }
    cp "${RUN_CWD}/screenshot.png" "$png"
    echo "captured ${png}"
    grep -E '\[MoonTerrainScene\]|\[Bench\]|lunar' "$log" | tail -8 || true
}

if [ "$#" -gt 0 ]; then
    VIEWS=("$@")
else
    VIEWS=(far regional local surface)
fi
for view in "${VIEWS[@]}"; do
    case "$view" in
        far|regional|local|surface|maximum) run_view "$view" ;;
        *) echo "unknown view '$view'" >&2; exit 2 ;;
    esac
done
