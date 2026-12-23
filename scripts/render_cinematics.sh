#!/usr/bin/env bash
# Final 4 s / 30 FPS / 1280x720 Maximum-quality cinematic renders and
# acceptance checks for:
#   - brick_text         -> logs/brick-text-cinematic/render + (v0.5.1 sign, banner overlay) output/animations/brick_text_v051_banner.mp4 + assets/animations/brick_text_v051.vkanim
#   - procedural_biomes  -> logs/procedural-biomes/render      + output/animations/procedural_biomes_banner.mp4 + assets/animations/procedural_biomes.vkanim
#   - matrix_sphere      -> logs/matrix-sphere/render          + output/animations/matrix_sphere_banner.mp4 + output/animations/matrix_sphere.vkanim + assets/animations/matrix_sphere.vkanim
#   - main               -> logs/main-grass-forest/render      + output/animations/main_grass_forest_4s_banner.mp4 + output/animations/main_grass_forest_4s.vkanim + assets/animations/main_grass_forest_4s.vkanim
#
# Every export renders with the bottom-left green-keyed branding banner and
# writes new *_banner.mp4 files; existing output/animations/*.mp4 files stay
# untouched. Optional positional targets select one or more cinematics independently
# (e.g. `scripts/render_cinematics.sh matrix_sphere`); with no arguments all
# four targets are rendered. Existing outputs of unselected targets are left
# untouched.
#
# The app is run headlessly with Maximum graphics quality and its output is
# logged under each task's logs/<task>/render/run.log. After rendering the
# script verifies the MP4 stream (H.264, 1280x720, 30 FPS, 120 frames, 4.0 s)
# and scans the log for Vulkan validation errors / device loss. For the Matrix
# and Main cinematics it also extracts inspection frames 0/30/60/90/119 under
# logs/matrix-sphere/frames/ and logs/main-grass-forest/frames/.
#
# Environment:
#   CINEMATIC_SKIP_BUILD=1        use the existing bin/app (default: make -j8 debug)
#   CINEMATIC_RUN_CWD=<dir>       working directory for bin/app (default: <repo>/bin)
set -euo pipefail
cd "$(dirname "$0")/.."
ROOT="$(pwd)"
RUN_CWD="${CINEMATIC_RUN_CWD:-$ROOT/bin}"

if [[ "${CINEMATIC_SKIP_BUILD:-0}" != "1" ]]; then
    make -j8 debug
fi

if command -v xdpyinfo >/dev/null 2>&1 && ! xdpyinfo >/dev/null 2>&1; then
    for auth in /run/user/"$(id -u)"/.mutter-Xwaylandauth.*; do
        if [ -f "$auth" ] && XAUTHORITY="$auth" xdpyinfo >/dev/null 2>&1; then
            export XAUTHORITY="$auth"
            export DISPLAY="${DISPLAY:-:0}"
            break
        fi
    done
fi

require_tools() {
    for tool in ffprobe ffmpeg grep mkdir cp; do
        if ! command -v "$tool" >/dev/null 2>&1; then
            echo "missing required tool: $tool" >&2
            exit 1
        fi
    done
}
require_tools

render_one() {
    local mode="$1"
    local task="$2"
    local video="$3"
    local project="$4"
    local out="$ROOT/logs/$task/render"
    local log="$out/run.log"

    echo "=== Rendering $mode (1280x720 Maximum, 4 s) ==="
    rm -rf "$out"
    mkdir -p "$out"

    set +e
    (
        cd "$RUN_CWD"
        env VULKAN_HIDE_UI=1 \
            VULKAN_NO_VIDEO=1 \
            VULKAN_GRAPHICS_QUALITY=maximum \
            VULKAN_ANIMATION_AUTOTEST="$mode" \
            VULKAN_ANIMATION_WIDTH=1280 \
            VULKAN_ANIMATION_HEIGHT=720 \
            VULKAN_ANIMATION_OUTPUT="$out" \
            "$ROOT/bin/app"
    ) >"$log" 2>&1
    local status=$?
    set -e
    echo "exit=$status" >>"$log"
    if [ "$status" -ne 0 ]; then
        echo "render failed for $mode (exit $status); see $log" >&2
        exit 1
    fi

    if grep -nE "Validation Error|VUID-|device lost|VK_ERROR_DEVICE_LOST" "$log" >/dev/null; then
        echo "validation/device error in $log" >&2
        grep -nE "Validation Error|VUID-|device lost|VK_ERROR_DEVICE_LOST" "$log" | head -20 >&2
        exit 1
    fi

    local mp4="$out/$video"
    local project_path="$ROOT/assets/animations/$project"
    mkdir -p "$ROOT/assets/animations"
    if [ ! -s "$project_path" ] && [ -s "$out/$project" ]; then
        cp -f "$out/$project" "$project_path"
    fi
    if [ ! -s "$mp4" ] || [ ! -s "$project_path" ]; then
        echo "missing render outputs in $out or $project_path" >&2
        ls -la "$out" >&2
        exit 1
    fi

    local codec width height fps frames duration
    codec=$(ffprobe -v error -select_streams v:0 -show_entries stream=codec_name -of default=nw=1:nk=1 "$mp4")
    width=$(ffprobe -v error -select_streams v:0 -show_entries stream=width -of default=nw=1:nk=1 "$mp4")
    height=$(ffprobe -v error -select_streams v:0 -show_entries stream=height -of default=nw=1:nk=1 "$mp4")
    fps=$(ffprobe -v error -select_streams v:0 -show_entries stream=r_frame_rate -of default=nw=1:nk=1 "$mp4")
    frames=$(ffprobe -v error -select_streams v:0 -count_frames -show_entries stream=nb_read_frames -of default=nw=1:nk=1 "$mp4")
    duration=$(ffprobe -v error -show_entries format=duration -of default=nw=1:nk=1 "$mp4")
    echo "$mode: codec=$codec ${width}x${height} fps=$fps frames=$frames duration=$duration s"
    if [ "$codec" != "h264" ] || [ "$width" != "1280" ] || [ "$height" != "720" ] ||
       [ "$fps" != "30/1" ] || [ "$frames" != "120" ]; then
        echo "unexpected video stream properties for $mp4" >&2
        exit 1
    fi
    awk -v d="$duration" 'BEGIN { exit !(d >= 3.95 && d <= 4.05) }' || {
        echo "unexpected duration $duration for $mp4" >&2
        exit 1
    }
    if grep -nE "failedFrames=[1-9]|failed=[1-9]|error=\"[^\"]" "$log" >/dev/null; then
        echo "offline render reported failed frames in $log" >&2
        exit 1
    fi

    mkdir -p "$ROOT/output/animations"
    cp -f "$mp4" "$ROOT/output/animations/$video"
    cp -f "$project_path" "$ROOT/output/animations/$project"
    echo "exported output/animations/$video, output/animations/$project and assets/animations/$project"

    if [ "$mode" = "matrix_sphere" ] || [ "$mode" = "main" ]; then
        local frames_task="matrix-sphere"
        if [ "$mode" = "main" ]; then frames_task="main-grass-forest"; fi
        local frames_dir="$ROOT/logs/$frames_task/frames"
        mkdir -p "$frames_dir"
        for frame in 0 30 60 90 119; do
            local frame_path
            frame_path=$(printf "%s/frame_%03d.png" "$frames_dir" "$frame")
            ffmpeg -v error -y -i "$mp4" -vf "select=eq(n\,${frame})" -frames:v 1 "$frame_path"
            if [ ! -s "$frame_path" ]; then
                echo "failed to extract inspection frame $frame" >&2
                exit 1
            fi
        done
        echo "saved inspection frames 0/30/60/90/119 under logs/$frames_task/frames/"
    fi
}

if [ "$#" -eq 0 ]; then
    set -- brick_text procedural_biomes matrix_sphere main
fi

rendered=0
for target in "$@"; do
    case "$target" in
        brick_text)
            render_one brick_text brick-text-cinematic brick_text_v051_banner.mp4 brick_text_v051.vkanim
            ;;
        procedural_biomes)
            render_one procedural_biomes procedural-biomes procedural_biomes_banner.mp4 procedural_biomes.vkanim
            ;;
        matrix_sphere)
            render_one matrix_sphere matrix-sphere matrix_sphere_banner.mp4 matrix_sphere.vkanim
            ;;
        main)
            render_one main main-grass-forest main_grass_forest_4s_banner.mp4 main_grass_forest_4s.vkanim
            ;;
        *)
            echo "unknown cinematic target: $target (expected brick_text, procedural_biomes, matrix_sphere, main)" >&2
            exit 2
            ;;
    esac
    rendered=$((rendered + 1))
done

echo "Cinematic renders verified: $rendered target(s) x H.264 1280x720 30 FPS 120 frames 4.0 s, validation clean."
