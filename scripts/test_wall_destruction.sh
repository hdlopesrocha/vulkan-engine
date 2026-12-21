#!/usr/bin/env bash
# SDF brick-wall destruction acceptance runner.
#
# CPU (always): compiles/runs tests/sdf_wall_destruction_test.cpp — procedural
# brick wall SDF, SDF-derived mass/inertia, reusable rigid-body world (broad
# phase, SDF contacts, solver, sleeping, ray cast), containment-triggered
# fracture, Voronoi fragments, dust/debris, exact checkpoints and determinism.
#
# GPU (unless WALL_DESTRUCTION_SKIP_GPU=1): runs the 4 s / 120-frame 30 FPS
# offline render autotest (`VULKAN_ANIMATION_AUTOTEST=wall_destruction`) in
# Maximum graphics quality on the dedicated Wall Destruction scene, checks
# validation-clean logs, the procedural brick floor, the saved per-sequence
# parameters (.vkanim), MP4 duration/fps/frame count/resolution and that the
# rendered image actually changes as the wall fractures.
#
# Usage:
#   scripts/test_wall_destruction.sh
#   WALL_DESTRUCTION_SKIP_GPU=1 scripts/test_wall_destruction.sh
#   WALL_DESTRUCTION_WIDTH=1920 WALL_DESTRUCTION_HEIGHT=1080 scripts/test_wall_destruction.sh
set -euo pipefail
cd "$(dirname "$0")/.."

ROOT="$(pwd)"
LOG_DIR="$ROOT/logs/sdf-wall-destruction/test"
mkdir -p "$LOG_DIR"

"$ROOT/scripts/test_sdf_wall_destruction.sh" | tee "$LOG_DIR/cpu_test.log"

if [ "${WALL_DESTRUCTION_SKIP_GPU:-0}" = "1" ]; then
    echo "Wall destruction CPU tests passed (GPU autotest skipped)."
    exit 0
fi

[ -x bin/app ] || { echo "FAIL: bin/app missing (run 'make -j8 debug')" >&2; exit 1; }
command -v ffprobe >/dev/null 2>&1 || { echo "FAIL: ffprobe required" >&2; exit 1; }
command -v ffmpeg >/dev/null 2>&1 || { echo "FAIL: ffmpeg required" >&2; exit 1; }

RUN_CWD="/tmp/opencode/wall-destruction-test-cwd"
rm -rf "$RUN_CWD"; mkdir -p "$RUN_CWD"
for entry in bin/*; do
    name="$(basename "$entry")"
    case "$name" in
        screenshot.png|pipeline_cache.bin|procedural_materials.bin|cache) continue ;;
    esac
    ln -sfn "$(realpath "$entry")" "$RUN_CWD/$name"
done
[ -f bin/pipeline_cache.bin ] && cp -f bin/pipeline_cache.bin "$RUN_CWD/pipeline_cache.bin"

WIDTH="${WALL_DESTRUCTION_WIDTH:-320}"
HEIGHT="${WALL_DESTRUCTION_HEIGHT:-180}"
OUT="$LOG_DIR/render"
rm -rf "$OUT"; mkdir -p "$OUT"
LOG="$OUT/run.log"

# Refresh stale X11 cookie (compositor restarts rotate the mutter auth file).
if command -v xdpyinfo >/dev/null 2>&1 && ! xdpyinfo >/dev/null 2>&1; then
    for auth in /run/user/"$(id -u)"/.mutter-Xwaylandauth.*; do
        if [ -f "$auth" ] && XAUTHORITY="$auth" xdpyinfo >/dev/null 2>&1; then
            export XAUTHORITY="$auth"
            export DISPLAY="${DISPLAY:-:0}"
            break
        fi
    done
fi

APP_ABS="$(realpath bin/app)"
set +e
(cd "$RUN_CWD" && env VULKAN_HIDE_UI=1 VULKAN_NO_VIDEO=1 \
    VULKAN_GRAPHICS_QUALITY=maximum \
    VULKAN_ANIMATION_AUTOTEST=wall_destruction \
    VULKAN_ANIMATION_WIDTH="$WIDTH" VULKAN_ANIMATION_HEIGHT="$HEIGHT" \
    VULKAN_ANIMATION_OUTPUT="$OUT" \
    VULKAN_ANIMATION_PROJECT_OUTPUT="$OUT" \
    timeout 900 "$APP_ABS") > "$LOG" 2>&1
rc=$?
set -e
if [ "$rc" -ne 0 ]; then
    echo "FAIL: wall destruction autotest exited $rc (see $LOG)" >&2
    tail -30 "$LOG" >&2 || true
    exit 1
fi
if grep -nE 'Validation Error|VUID-|DEVICE_LOST|device lost' "$LOG" >/dev/null; then
    echo "FAIL: Vulkan validation/device-loss error in $LOG" >&2
    grep -nE 'Validation Error|VUID-|DEVICE_LOST|device lost' "$LOG" | head >&2
    exit 1
fi
grep -q '\[AnimationStudioTest\] complete.*encoded=120.*submitted=120.*failed=0' "$LOG" ||
    { echo "FAIL: autotest did not encode all 120 frames" >&2; tail -20 "$LOG" >&2; exit 1; }
grep -q '\[WallDestruction\] configured' "$LOG" ||
    { echo "FAIL: wall destruction simulation was not configured" >&2; exit 1; }
grep -q 'wall destruction scene: procedural brick floor stamped' "$LOG" ||
    { echo "FAIL: dedicated Wall Destruction scene was not loaded" >&2; exit 1; }
grep -q '\[LocalScene\] SDF raymarch table: .* nodes across 2 terrain layer(s)' "$LOG" ||
    { echo "FAIL: procedural brick floor octree table missing" >&2; exit 1; }
grep -q 'graphics quality preset: maximum' "$LOG" ||
    { echo "FAIL: Maximum graphics quality preset not active" >&2; exit 1; }

MP4="$OUT/brick_wall_destruction.mp4"
[ -s "$MP4" ] || { echo "FAIL: output MP4 missing: $MP4" >&2; exit 1; }
[ -s "$OUT/brick_wall_destruction.vkanim" ] ||
    { echo "FAIL: per-sequence project file missing" >&2; exit 1; }
grep -q '"wallDestruction"' "$OUT/brick_wall_destruction.vkanim" ||
    { echo "FAIL: per-sequence wallDestruction settings absent from .vkanim" >&2; exit 1; }
grep -q '"path": "assets/scenes/wall-destruction.vkscene"' "$OUT/brick_wall_destruction.vkanim" ||
    { echo "FAIL: saved .vkanim does not reference assets/scenes/wall-destruction.vkscene" >&2; exit 1; }

PROBE="$(ffprobe -v error -select_streams v:0 \
    -show_entries stream=width,height,r_frame_rate,nb_frames,duration \
    -of default=noprint_wrappers=1 "$MP4")"
echo "$PROBE"
echo "$PROBE" | grep -q "width=$WIDTH" || { echo "FAIL: MP4 width" >&2; exit 1; }
echo "$PROBE" | grep -q "height=$HEIGHT" || { echo "FAIL: MP4 height" >&2; exit 1; }
echo "$PROBE" | grep -q "r_frame_rate=30/1" || { echo "FAIL: MP4 frame rate" >&2; exit 1; }
echo "$PROBE" | grep -q "nb_frames=120" || { echo "FAIL: MP4 frame count != 120" >&2; exit 1; }
echo "$PROBE" | grep -qE "duration=4\.0+" || { echo "FAIL: MP4 duration != 4 s" >&2; exit 1; }

# Visual evidence: intact wall (frame 0) vs shattered wall (frame 110).
ffmpeg -y -loglevel error -i "$MP4" -vf 'select=eq(n\,0)' -frames:v 1 "$OUT/frame_000.png"
ffmpeg -y -loglevel error -i "$MP4" -vf 'select=eq(n\,110)' -frames:v 1 "$OUT/frame_110.png"
if cmp -s "$OUT/frame_000.png" "$OUT/frame_110.png"; then
    echo "FAIL: rendered frames 0 and 110 are identical" >&2
    exit 1
fi

echo "ok: SDF wall destruction tests passed (Maximum quality, ${WIDTH}x${HEIGHT}, 120 frames @ 30 FPS, 4.0 s, validation clean)"
