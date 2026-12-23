#!/usr/bin/env bash
# Final Maximum-quality banner cinematic renders and acceptance checks.
#
# Every export renders with the bottom-left green-keyed branding banner
# (assets/branding/developed-by-banner.mp4, 480 px tall, proportional width)
# and writes new output/animations/*_banner.mp4 files; existing
# output/animations/*.mp4 files stay untouched.
#
# Targets (optional positional arguments; default: the four 4 s cinematics):
#   brick_text               4 s  1280x720  brick_text_v051_banner.mp4
#   procedural_biomes        4 s  1280x720  procedural_biomes_banner.mp4
#   matrix_sphere            4 s  1280x720  matrix_sphere_banner.mp4
#   main                     4 s  1280x720  main_grass_forest_4s_banner.mp4
#   human_walk               4 s  1280x720  human_walk_4s_banner.mp4
#   human_walk_in_place      4 s  1280x720  human_walk_in_place_4s_banner.mp4
#   football_stadium_spring  8 s 1920x1080  football_stadium_spring_flyby_banner.mp4
#   football_stadium_night   8 s 1920x1080  football_stadium_night_flyby_banner.mp4
#   wall_destruction         4 s 1920x1080  brick_wall_destruction_banner.mp4
#   real_brick_wall         12 s 1920x1080  real_brick_wall_destruction_banner.mp4
#   madeira_river            8 s 1920x1080  madeira_river_cinematic_banner.mp4
#   all                      all of the above
#
# The app runs headlessly with VULKAN_GRAPHICS_QUALITY=maximum and its output
# is logged under each task's logs/<task>/render/run.log. After rendering the
# script verifies the MP4 stream (H.264, resolution, 30 FPS, frame count,
# duration) and scans the log for Vulkan validation errors / device loss.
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
    local width="$5"
    local height="$6"
    local frames="$7"
    local expected_duration="$8"
    local out="$ROOT/logs/$task/render"
    local log="$out/run.log"

    echo "=== Rendering $mode (${width}x${height} Maximum, $frames frames) ==="
    rm -rf "$out"
    mkdir -p "$out"

    set +e
    (
        cd "$RUN_CWD"
        env VULKAN_HIDE_UI=1 \
            VULKAN_NO_VIDEO=1 \
            VULKAN_GRAPHICS_QUALITY=maximum \
            VULKAN_ANIMATION_AUTOTEST="$mode" \
            VULKAN_ANIMATION_WIDTH="$width" \
            VULKAN_ANIMATION_HEIGHT="$height" \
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

    local codec stream_width stream_height fps stream_frames duration
    codec=$(ffprobe -v error -select_streams v:0 -show_entries stream=codec_name -of default=nw=1:nk=1 "$mp4")
    stream_width=$(ffprobe -v error -select_streams v:0 -show_entries stream=width -of default=nw=1:nk=1 "$mp4")
    stream_height=$(ffprobe -v error -select_streams v:0 -show_entries stream=height -of default=nw=1:nk=1 "$mp4")
    fps=$(ffprobe -v error -select_streams v:0 -show_entries stream=r_frame_rate -of default=nw=1:nk=1 "$mp4")
    stream_frames=$(ffprobe -v error -select_streams v:0 -count_frames -show_entries stream=nb_read_frames -of default=nw=1:nk=1 "$mp4")
    duration=$(ffprobe -v error -show_entries format=duration -of default=nw=1:nk=1 "$mp4")
    echo "$mode: codec=$codec ${stream_width}x${stream_height} fps=$fps frames=$stream_frames duration=$duration s"
    if [ "$codec" != "h264" ] || [ "$stream_width" != "$width" ] ||
       [ "$stream_height" != "$height" ] || [ "$fps" != "30/1" ] ||
       [ "$stream_frames" != "$frames" ]; then
        echo "unexpected video stream properties for $mp4" >&2
        exit 1
    fi
    awk -v d="$duration" -v e="$expected_duration" \
        'BEGIN { exit !(d >= e - 0.05 && d <= e + 0.05) }' || {
        echo "unexpected duration $duration for $mp4 (expected $expected_duration)" >&2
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
            render_one brick_text brick-text-cinematic brick_text_v051_banner.mp4 brick_text_v051.vkanim 1280 720 120 4
            ;;
        procedural_biomes)
            render_one procedural_biomes procedural-biomes procedural_biomes_banner.mp4 procedural_biomes.vkanim 1280 720 120 4
            ;;
        matrix_sphere)
            render_one matrix_sphere matrix-sphere matrix_sphere_banner.mp4 matrix_sphere.vkanim 1280 720 120 4
            ;;
        main)
            render_one main main-grass-forest main_grass_forest_4s_banner.mp4 main_grass_forest_4s.vkanim 1280 720 120 4
            ;;
        human_walk)
            render_one human_walk human-anatomy/walk-banner human_walk_4s_banner.mp4 human_walk_4s.vkanim 1280 720 120 4
            ;;
        human_walk_in_place)
            render_one human_walk_in_place human-anatomy/walk-in-place-banner human_walk_in_place_4s_banner.mp4 human_walk_in_place_4s.vkanim 1280 720 120 4
            ;;
        football_stadium_spring)
            render_one football_stadium football-stadium/spring-banner football_stadium_spring_flyby_banner.mp4 football_stadium_spring_flyby.vkanim 1920 1080 240 8
            ;;
        football_stadium_night)
            render_one football_stadium_night football-stadium/night-banner football_stadium_night_flyby_banner.mp4 football_stadium_night_flyby.vkanim 1920 1080 240 8
            ;;
        wall_destruction)
            render_one wall_destruction brick-destruction/voronoi-banner brick_wall_destruction_banner.mp4 brick_wall_destruction.vkanim 1920 1080 120 4
            ;;
        real_brick_wall)
            render_one real_brick_wall brick-destruction/real-banner real_brick_wall_destruction_banner.mp4 real_brick_wall_destruction.vkanim 1920 1080 360 12
            ;;
        madeira_river)
            render_one madeira_river madeira-cinematic/river-banner madeira_river_cinematic_banner.mp4 madeira_river_cinematic.vkanim 1920 1080 240 8
            ;;
        all)
            set -- brick_text procedural_biomes matrix_sphere main human_walk \
                human_walk_in_place football_stadium_spring \
                football_stadium_night wall_destruction real_brick_wall \
                madeira_river
            "$0" "$@"
            exit 0
            ;;
        *)
            echo "unknown cinematic target: $target" >&2
            exit 2
            ;;
    esac
    rendered=$((rendered + 1))
done

echo "Cinematic renders verified: $rendered target(s) with H.264 30 FPS exact frames and validation-clean logs."
