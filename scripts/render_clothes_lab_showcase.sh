#!/usr/bin/env bash
# Reproduce the final Clothes Lab showcase cinematic with the real engine.
# Canonical deliverable: exactly 4.0 s (120 frames, 30 FPS, 1280x720 H.264).
# Optional secondary edit: 8.0 s extended (240 frames) via --extended.
#
# Usage:
#   scripts/render_clothes_lab_showcase.sh [canonical|extended]
#   CLOTHES_SHOWCASE_SKIP_BUILD=1 CLOTHES_SHOWCASE_SKIP_TEST=1 \
#   CLOTHES_SHOWCASE_SKIP_RENDER=1 scripts/render_clothes_lab_showcase.sh
#
# All build/GPU commands take the exclusive shared build/GPU lock unless
# CLOTHES_LAB_LOCK_HELD=1 is set by a parent already holding it. Logs, frames
# and captured video go under logs/clothes-lab/final-showcase/. No frames,
# validation results or video are fabricated when rendering is not run.
set -euo pipefail
cd "$(dirname "$0")/.."
ROOT="$(pwd)"
MODE="canonical"
if [[ "${1:-canonical}" == "extended" || "${1:-canonical}" == "--extended" ]]; then
    MODE="extended"
fi
BASE="${CLOTHES_SHOWCASE_OUT_ROOT:-$ROOT/logs/clothes-lab/final-showcase}"
OUT="$BASE/render"
FRAMES="$BASE/frames"
mkdir -p "$BASE" "$OUT" "$FRAMES"

run_locked() {
    if [[ "${CLOTHES_LAB_LOCK_HELD:-0}" == "1" ]]; then
        bash -c "$1"
    else
        flock -w 7200 /tmp/opencode/vulkan-build-gpu.lock bash -c "$1"
    fi
}

if [[ "${CLOTHES_SHOWCASE_SKIP_BUILD:-0}" != "1" ]]; then
    echo "=== Building debug app under shared build/GPU lock ==="
    run_locked "cd '$ROOT' && make -j8 debug > /dev/null"
fi
if [[ "${CLOTHES_SHOWCASE_SKIP_CPU_TESTS:-0}" != "1" ]]; then
    echo "=== CPU contracts ==="
    scripts/test_clothes_lab.sh phase10 | tee "$BASE/cpu_showcase_controller_test.log"
    scripts/test_clothes_lab_showcase.sh | tee "$BASE/cpu_showcase_project_test.log"
fi

if [[ "${CLOTHES_SHOWCASE_SKIP_RENDER:-0}" == "1" ]]; then
    echo "Render skipped (CLOTHES_SHOWCASE_SKIP_RENDER=1); no video claimed."
    exit 0
fi
if [[ ! -x "$ROOT/bin/app" ]]; then
    echo "bin/app missing; build first under the shared lock." >&2
    exit 1
fi

MODE_ENV="clothes_lab_showcase"
EXPECTED_VIDEO="clothes_lab_showcase_4s.mp4"
EXPECTED_FRAMES=120
EXPECTED_DURATION=4.0
EXPECTED_PROJECT="clothes_lab_showcase_4s.vkanim"
if [[ "$MODE" == "extended" ]]; then
    MODE_ENV="clothes_lab_showcase_extended"
    EXPECTED_VIDEO="clothes_lab_showcase_8s.mp4"
    EXPECTED_FRAMES=240
    EXPECTED_DURATION=8.0
    EXPECTED_PROJECT="clothes_lab_showcase_8s.vkanim"
fi
RUN_LOG="$OUT/run.log"
echo "=== Rendering Clothes Lab showcase ($MODE: $EXPECTED_FRAMES frames, $EXPECTED_DURATION s) under shared lock ==="
rm -f "$OUT/$EXPECTED_VIDEO"
set +e
run_locked "cd '$ROOT/bin' && timeout 1800s env DISPLAY='${DISPLAY:-:0}' VULKAN_HIDE_UI=1 VULKAN_NO_VIDEO=1 VULKAN_GRAPHICS_QUALITY=maximum VULKAN_ANIMATION_AUTOTEST='$MODE_ENV' VULKAN_ANIMATION_WIDTH=1280 VULKAN_ANIMATION_HEIGHT=720 VULKAN_ANIMATION_OUTPUT='$OUT' '$ROOT/bin/app'" > "$RUN_LOG" 2>&1
STATUS=$?
set -e
echo "exit=$STATUS" >> "$RUN_LOG"
if [[ $STATUS -ne 0 ]]; then
    echo "Clothes Lab showcase render failed (exit $STATUS); see $RUN_LOG" >&2
    tail -40 "$RUN_LOG" >&2
    exit 1
fi
if grep -nE "Validation Error|VUID-|VK_ERROR_DEVICE_LOST|device lost|failedFrames=[1-9]|failed=[1-9]" "$RUN_LOG" >/dev/null; then
    echo "Validation/device/frame error in $RUN_LOG" >&2
    grep -nE "Validation Error|VUID-|VK_ERROR_DEVICE_LOST|device lost|failedFrames=[1-9]|failed=[1-9]" "$RUN_LOG" | head -20 >&2
    exit 1
fi
VIDEO="$OUT/$EXPECTED_VIDEO"
if [[ ! -s "$VIDEO" ]]; then
    echo "Expected video missing or empty: $VIDEO" >&2
    ls -la "$OUT" >&2
    exit 1
fi
CODEC=$(ffprobe -v error -select_streams v:0 -show_entries stream=codec_name -of default=nw=1:nk=1 "$VIDEO")
WIDTH=$(ffprobe -v error -select_streams v:0 -show_entries stream=width -of default=nw=1:nk=1 "$VIDEO")
HEIGHT=$(ffprobe -v error -select_streams v:0 -show_entries stream=height -of default=nw=1:nk=1 "$VIDEO")
FPS=$(ffprobe -v error -select_streams v:0 -show_entries stream=r_frame_rate -of default=nw=1:nk=1 "$VIDEO")
FRAMES_ACTUAL=$(ffprobe -v error -count_frames -select_streams v:0 -show_entries stream=nb_read_frames -of default=nw=1:nk=1 "$VIDEO")
DURATION=$(ffprobe -v error -show_entries format=duration -of default=nw=1:nk=1 "$VIDEO")
echo "video: codec=$CODEC ${WIDTH}x${HEIGHT} fps=$FPS frames=$FRAMES_ACTUAL duration=$DURATION s"
if [[ "$CODEC" != "h264" || "$WIDTH" != "1280" || "$HEIGHT" != "720" ||
      "$FPS" != "30/1" || "$FRAMES_ACTUAL" != "$EXPECTED_FRAMES" ]]; then
    echo "Unexpected video properties for $VIDEO" >&2
    exit 1
fi
awk -v d="$DURATION" -v e="$EXPECTED_DURATION" \
    'BEGIN { exit !(d >= e - 0.05 && d <= e + 0.05) }' || {
    echo "Unexpected duration $DURATION (expected $EXPECTED_DURATION)" >&2
    exit 1
}
for FRAME in 0 15 30 45 60 75 90 105 119; do
    if [[ $FRAME -ge $EXPECTED_FRAMES ]]; then continue; fi
    NAME=$(printf "frame_%03d.png" "$FRAME")
    ffmpeg -v error -y -i "$VIDEO" -vf "select=eq(n\\,${FRAME})" -frames:v 1 "$FRAMES/$NAME"
    if [[ ! -s "$FRAMES/$NAME" ]]; then
        echo "Failed to extract $NAME from $VIDEO" >&2
        exit 1
    fi
done
cp -f "$ROOT/assets/animations/$EXPECTED_PROJECT" "$OUT/$EXPECTED_PROJECT" 2>/dev/null || true
{
    echo "format=clothes-lab-showcase-capture-v1"
    echo "mode=$MODE"
    echo "scene=assets/scenes/clothes-lab-showcase.vkscene"
    echo "video=$VIDEO"
    echo "project=assets/animations/$EXPECTED_PROJECT"
    echo "codec=$CODEC"
    echo "resolution=${WIDTH}x${HEIGHT}"
    echo "fps=$FPS"
    echo "frames=$FRAMES_ACTUAL"
    echo "durationSeconds=$DURATION"
    echo "graphicsQuality=maximum"
    echo "rendered=true"
} > "$BASE/capture_manifest.txt"
echo "Captured $VIDEO and $FRAMES_ACTUAL still frame(s) under $FRAMES (sample frames extracted: 0..119 step 15)"
