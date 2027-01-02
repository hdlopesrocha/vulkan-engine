#!/usr/bin/env bash
# Maximum-quality headless captures of the persistent global Earth
# representation scene (assets/scenes/earth-global.vkscene). Captures the
# complete global planet from space with zero terrain chunks, then regional,
# local and camera-vicinity surface refinements plus an ocean view through the
# existing Vulkan solid/octree/lighting path. Requires `make -j8 debug`.
#
# Usage: scripts/capture_earth_global.sh [view ...]
#   views: space regional local surface ocean (default: all five)
# Environment: EARTH_CAPTURE_FRAMES (default 6), EARTH_CAPTURE_TIMEOUT (900)
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="${EARTH_CAPTURE_LOG_DIR:-logs/earth-global-planetary-representation}"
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
            auth_file="/tmp/opencode/earth-globe-xauth-${num}"
            rm -f "$auth_file"
            xauth -f "$auth_file" add ":${num}" . 0123456789abcdef0123456789abcdef \
                >/dev/null 2>&1 || true
            Xwayland ":${num}" -rootless -noreset -accessx -core -auth "$auth_file" \
                >"/tmp/opencode/earth-globe-xwayland-${num}.log" 2>&1 &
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

RUN_CWD="/tmp/opencode/earth-globe-cwd"
mkdir -p "$RUN_CWD"
for entry in bin/*; do
    name="$(basename "$entry")"
    case "$name" in
        screenshot.png|pipeline_cache.bin|procedural_materials.bin) continue ;;
    esac
    ln -sfn "$(realpath "$entry")" "${RUN_CWD}/${name}"
done
[ -f "${RUN_CWD}/pipeline_cache.bin" ] || cp -f bin/pipeline_cache.bin "${RUN_CWD}/pipeline_cache.bin" 2>/dev/null || true

FRAMES="${EARTH_CAPTURE_FRAMES:-6}"
TIMEOUT="${EARTH_CAPTURE_TIMEOUT:-900}"

run_view() {
    local view="$1"
    local name="earth_${view}"
    local log="${OUT_ABS}/${name}.log"
    local png="${OUT_ABS}/${name}.png"
    set +e
    (cd "$RUN_CWD" && rm -f screenshot.png && \
        env VULKAN_EARTH_SCENE=1 \
            VULKAN_EARTH_VIEW="${view}" \
            VULKAN_GRAPHICS_QUALITY=maximum \
            VULKAN_HIDE_UI=1 VULKAN_NO_DROPLETS=1 VULKAN_NO_TREES=1 \
            VULKAN_NO_VEG=1 VULKAN_CLOUDS=0 VULKAN_ATMOSPHERE=0 \
            VULKAN_BENCH_REPORT=1 VULKAN_BENCH_EXIT_AFTER="${FRAMES}" \
            timeout "$TIMEOUT" "$APP_ABS" > "$log" 2>&1)
    local rc=$?
    set -e
    if [ "$rc" -ne 0 ]; then
        echo "FAIL: Earth capture '${name}' exited ${rc}" >&2
        tail -40 "$log" >&2 || true
        exit 1
    fi
    if grep -nE 'Validation Error|VUID-|DEVICE_LOST' "$log" >/dev/null; then
        echo "FAIL: validation error in Earth capture '${name}'" >&2
        grep -nE 'Validation Error|VUID-|DEVICE_LOST' "$log" | head >&2
        exit 1
    fi
    [ -s "${RUN_CWD}/screenshot.png" ] || { echo "FAIL: no screenshot for '${name}'" >&2; exit 1; }
    cp "${RUN_CWD}/screenshot.png" "$png"
    echo "captured ${png}"
    grep -E '\[EarthGlobalScene\]|\[EarthGlobeRenderer\]|\[Bench\]' "$log" | tail -8 || true
    if [ "$view" = "space" ]; then
        if ! grep -q 'chunks=0 terrainInitialized=0' "$log"; then
            echo "FAIL: space view did not report zero terrain chunks" >&2
            grep -E '\[EarthGlobalScene\]' "$log" >&2 || true
            exit 1
        fi
        if grep -q 'persistent Earth octree initialized' "$log"; then
            echo "FAIL: space view initialized octree terrain chunks" >&2
            exit 1
        fi
    fi
}

if [ "$#" -gt 0 ]; then
    VIEWS=("$@")
else
    VIEWS=(space regional local surface ocean)
fi
for view in "${VIEWS[@]}"; do
    case "$view" in
        space|globe|regional|local|surface|maximum|ocean|coast) run_view "$view" ;;
        *) echo "unknown view '$view'" >&2; exit 2 ;;
    esac
done
