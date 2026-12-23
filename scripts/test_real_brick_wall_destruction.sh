#!/usr/bin/env bash
# Individual-brick masonry wall destruction acceptance runner (Animation B).
#
# CPU (always): compiles/runs tests/masonry_wall_destruction_test.cpp —
# running-bond individual bricks, shared box SDF geometry, mortar/support bond
# failure, detached rigid-body motion, collisions, dust/chips, settling,
# checkpoints and deterministic state hashes. No Voronoi path is used.
#
# GPU (unless MASONRY_SKIP_GPU=1): runs the 12 s / 360-frame 30 FPS offline
# render autotest (`VULKAN_ANIMATION_AUTOTEST=real_brick_wall`) in Maximum
# graphics quality on the Real Brick Wall Destruction scene and checks
# validation-clean logs, the masonry simulation, floor octree table, .vkanim
# settings, MP4 duration/fps/frame count/resolution and visual frame change.
#
# Usage:
#   scripts/test_real_brick_wall_destruction.sh
#   MASONRY_SKIP_GPU=1 scripts/test_real_brick_wall_destruction.sh
#   MASONRY_WIDTH=1920 MASONRY_HEIGHT=1080 scripts/test_real_brick_wall_destruction.sh
set -euo pipefail
cd "$(dirname "$0")/.."

ROOT="$(pwd)"
LOG_DIR="$ROOT/logs/masonry-destruction/test"
mkdir -p "$LOG_DIR"
"$ROOT/scripts/test_masonry_wall_destruction.sh" | tee "$LOG_DIR/cpu_test.log"

if [ "${MASONRY_SKIP_GPU:-0}" = "1" ]; then
    echo "Masonry wall destruction CPU tests passed (GPU autotest skipped)."
    exit 0
fi

[ -x bin/app ] || { echo "FAIL: bin/app missing (run 'make -j8 debug')" >&2; exit 1; }
command -v ffprobe >/dev/null 2>&1 || { echo "FAIL: ffprobe required" >&2; exit 1; }
command -v ffmpeg >/dev/null 2>&1 || { echo "FAIL: ffmpeg required" >&2; exit 1; }

RUN_CWD="/tmp/opencode/masonry-destruction-test-cwd"
rm -rf "$RUN_CWD"; mkdir -p "$RUN_CWD"
for entry in bin/*; do
    name="$(basename "$entry")"
    case "$name" in
        screenshot.png|pipeline_cache.bin|procedural_materials.bin|cache) continue ;;
    esac
    ln -sfn "$(realpath "$entry")" "$RUN_CWD/$name"
done
[ -f bin/pipeline_cache.bin ] && cp -f bin/pipeline_cache.bin "$RUN_CWD/pipeline_cache.bin"

WIDTH="${MASONRY_WIDTH:-320}"
HEIGHT="${MASONRY_HEIGHT:-180}"
OUT="$LOG_DIR/render"
rm -rf "$OUT"; mkdir -p "$OUT"
LOG="$OUT/run.log"
APP_ABS="$(realpath bin/app)"
set +e
(cd "$RUN_CWD" && env VULKAN_HIDE_UI=1 VULKAN_NO_VIDEO=1 \
    VULKAN_GRAPHICS_QUALITY=maximum \
    VULKAN_ANIMATION_AUTOTEST=real_brick_wall \
    VULKAN_ANIMATION_WIDTH="$WIDTH" VULKAN_ANIMATION_HEIGHT="$HEIGHT" \
    VULKAN_ANIMATION_OUTPUT="$OUT" \
    VULKAN_ANIMATION_PROJECT_OUTPUT="$OUT" \
    timeout 1800 "$APP_ABS") > "$LOG" 2>&1
rc=$?
set -e
if [ "$rc" -ne 0 ]; then
    echo "FAIL: real brick wall autotest exited $rc (see $LOG)" >&2
    tail -30 "$LOG" >&2 || true
    exit 1
fi
if grep -nE 'Validation Error|VUID-|DEVICE_LOST|device lost' "$LOG" >/dev/null; then
    echo "FAIL: Vulkan validation/device-loss error in $LOG" >&2
    grep -nE 'Validation Error|VUID-|DEVICE_LOST|device lost' "$LOG" | head >&2
    exit 1
fi
grep -q '\[AnimationStudioTest\] complete.*encoded=360.*submitted=360.*failed=0' "$LOG" ||
    { echo "FAIL: autotest did not encode all 360 frames" >&2; tail -20 "$LOG" >&2; exit 1; }
grep -q '\[MasonryDestruction\] configured bricks=' "$LOG" ||
    { echo "FAIL: masonry destruction simulation was not configured" >&2; exit 1; }
grep -q 'scene object: procedural brick floor stamped' "$LOG" ||
    { echo "FAIL: Real Brick Wall Destruction scene was not loaded" >&2; exit 1; }
grep -q '\[LocalScene\] SDF raymarch table: .* nodes across 1 terrain layer(s)' "$LOG" ||
    { echo "FAIL: procedural brick floor octree table missing" >&2; exit 1; }
grep -q 'graphics quality preset: maximum' "$LOG" ||
    { echo "FAIL: Maximum graphics quality preset not active" >&2; exit 1; }
if grep -q '\[WallDestruction\] configured' "$LOG"; then
    echo "FAIL: Voronoi wall simulation must not run for the masonry film" >&2
    exit 1
fi

MP4="$OUT/real_brick_wall_destruction_banner.mp4"
[ -s "$MP4" ] || { echo "FAIL: output MP4 missing: $MP4" >&2; exit 1; }
[ -s "$OUT/real_brick_wall_destruction.vkanim" ] ||
    { echo "FAIL: per-sequence project file missing" >&2; exit 1; }
grep -q '"realBrickDestruction"' "$OUT/real_brick_wall_destruction.vkanim" ||
    { echo "FAIL: per-sequence realBrickDestruction settings absent from .vkanim" >&2; exit 1; }
grep -q '"path": "assets/scenes/real-brick-wall-destruction.vkscene"' "$OUT/real_brick_wall_destruction.vkanim" ||
    { echo "FAIL: saved .vkanim does not reference real-brick-wall-destruction.vkscene" >&2; exit 1; }
if grep -q '"wallDestruction"[[:space:]]*:[[:space:]]*{[^}]*"enabled"[[:space:]]*:[[:space:]]*true' "$OUT/real_brick_wall_destruction.vkanim"; then
    echo "FAIL: Voronoi wallDestruction must stay disabled in the masonry .vkanim" >&2
    exit 1
fi

PROBE="$(ffprobe -v error -select_streams v:0 \
    -show_entries stream=width,height,r_frame_rate,nb_frames,duration \
    -of default=noprint_wrappers=1 "$MP4")"
echo "$PROBE"
echo "$PROBE" | grep -q "width=$WIDTH" || { echo "FAIL: MP4 width" >&2; exit 1; }
echo "$PROBE" | grep -q "height=$HEIGHT" || { echo "FAIL: MP4 height" >&2; exit 1; }
echo "$PROBE" | grep -q "r_frame_rate=30/1" || { echo "FAIL: MP4 frame rate" >&2; exit 1; }
echo "$PROBE" | grep -q "nb_frames=360" || { echo "FAIL: MP4 frame count != 360" >&2; exit 1; }
echo "$PROBE" | grep -qE "duration=12\.0+" || { echo "FAIL: MP4 duration != 12 s" >&2; exit 1; }

ffmpeg -y -loglevel error -i "$MP4" -vf 'select=eq(n\,0)' -frames:v 1 "$OUT/frame_000.png"
ffmpeg -y -loglevel error -i "$MP4" -vf 'select=eq(n\,90)' -frames:v 1 "$OUT/frame_090.png"
ffmpeg -y -loglevel error -i "$MP4" -vf 'select=eq(n\,300)' -frames:v 1 "$OUT/frame_300.png"
if cmp -s "$OUT/frame_000.png" "$OUT/frame_090.png"; then
    echo "FAIL: rendered frames 0 and 90 are identical" >&2
    exit 1
fi
if cmp -s "$OUT/frame_000.png" "$OUT/frame_300.png"; then
    echo "FAIL: rendered frames 0 and 300 are identical" >&2
    exit 1
fi
echo "ok: real brick wall destruction tests passed (Maximum quality, ${WIDTH}x${HEIGHT}, 360 frames @ 30 FPS, 12.0 s, validation clean)"
