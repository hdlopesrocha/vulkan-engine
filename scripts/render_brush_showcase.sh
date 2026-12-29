#!/usr/bin/env bash
# Reproduce the Brush Showcase cinematic end to end:
#   1. optional debug build (default: make -j8 debug; skip with BRUSH_SHOWCASE_SKIP_BUILD=1)
#   2. CPU contract test (scripts/test_brush_showcase.sh)
#   3. headless Maximum-quality 1920x1080 30 FPS render with streaming H.264/AAC
#      MP4 output (VULKAN_ANIMATION_AUTOTEST=brush_showcase)
#   4. validation of MP4 streams, full decode, audio sync, SRT/timeline,
#      narration provenance, commands, overlays and representative frames
#      (scripts/validate_brush_showcase.py)
#
# The tracked project/voice assets are never re-synthesized by this script:
# narration WAVs are generated once by scripts/generate_brush_showcase_voice.sh
# through the existing anatomical BuiltinFormantSpeechProvider.
#
# Usage:
#   scripts/render_brush_showcase.sh                 # build, test, render, validate
#   BRUSH_SHOWCASE_SKIP_BUILD=1 BRUSH_SHOWCASE_SKIP_TEST=1 BRUSH_SHOWCASE_SKIP_RENDER=1 \
#       scripts/render_brush_showcase.sh             # validate an existing export
#
# Environment:
#   VULKAN_ANIMATION_OUTPUT=<dir>   render output directory (default output/animations)
#   BRUSH_SHOWCASE_LOG=<path>       render log path
#                                   (default logs/brush-showcase/render/full_max_1080p.log)
set -euo pipefail
cd "$(dirname "$0")/.."
ROOT="$(pwd)"

if [[ "${BRUSH_SHOWCASE_SKIP_BUILD:-0}" != "1" ]]; then
    make -j8 debug
fi

if [[ "${BRUSH_SHOWCASE_SKIP_TEST:-0}" != "1" ]]; then
    scripts/test_brush_showcase.sh | tee logs/brush-showcase/cpu_test.log
fi

OUT="${VULKAN_ANIMATION_OUTPUT:-$ROOT/output/animations}"
LOG="${BRUSH_SHOWCASE_LOG:-$ROOT/logs/brush-showcase/render/full_max_1080p.log}"
mkdir -p "$ROOT/logs/brush-showcase/render" "$OUT"

if [[ "${BRUSH_SHOWCASE_SKIP_RENDER:-0}" != "1" ]]; then
    echo "=== Rendering Brush Showcase (1920x1080 30 FPS Maximum, streaming MP4) ==="
    echo "log: $LOG"
    set +e
    (
        cd "$ROOT/bin"
        env VULKAN_HIDE_UI=1 \
            VULKAN_NO_VIDEO=1 \
            VULKAN_GRAPHICS_QUALITY=maximum \
            VULKAN_ANIMATION_AUTOTEST=brush_showcase \
            VULKAN_ANIMATION_OUTPUT="$OUT" \
            "$ROOT/bin/app"
    ) >"$LOG" 2>&1
    status=$?
    set -e
    echo "exit=$status" >>"$LOG"
    if [ "$status" -ne 0 ]; then
        echo "brush showcase render failed (exit $status); see $LOG" >&2
        exit 1
    fi
    if grep -nE "Validation Error|VUID-|VK_ERROR_DEVICE_LOST|device lost|failedFrames=[1-9]|failed=[1-9]" "$LOG" >/dev/null; then
        echo "validation/device/frame error in $LOG" >&2
        grep -nE "Validation Error|VUID-|VK_ERROR_DEVICE_LOST|device lost|failedFrames=[1-9]|failed=[1-9]" "$LOG" | head -20 >&2
        exit 1
    fi
    # The app saves the canonical project in assets/animations and SRT in both
    # output and assets; mirror the tracked project into the output folder.
    cp -f "$ROOT/assets/animations/brush_showcase.vkanim" "$OUT/brush_showcase.vkanim"
    cp -f "$ROOT/assets/animations/brush_showcase.srt" "$OUT/brush_showcase.srt"
fi

python3 "$ROOT/scripts/validate_brush_showcase.py" \
    --mp4 "$OUT/brush_showcase.mp4" \
    --project "$ROOT/assets/animations/brush_showcase.vkanim" \
    --scene "$ROOT/assets/scenes/brush-showcase.vkscene" \
    --srt "$OUT/brush_showcase.srt" \
    --manifest "$ROOT/assets/animations/brush_showcase/voice/narration_manifest.json" \
    --log "$LOG" \
    --out-dir "$ROOT/logs/brush-showcase/validation"
