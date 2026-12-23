#!/usr/bin/env bash
# Contract test for the Matrix Digital Rain Sphere cinematic.
#
#   scripts/test_matrix_sphere.sh            # CPU contract (fast, default)
#   scripts/test_matrix_sphere.sh --gpu      # CPU + Maximum-quality GPU checks
#
# Logs are written under logs/matrix-sphere/ (CPU log + Maximum-quality GPU
# preview/shadow/flare/glyph-isolation validation under logs/matrix-sphere/gpu/).
set -euo pipefail
cd "$(dirname "$0")/.."
ROOT="$(pwd)"

RUN_GPU=0
for arg in "$@"; do
    case "$arg" in
        --gpu) RUN_GPU=1 ;;
        --cpu) RUN_GPU=0 ;;
        *) echo "usage: $0 [--gpu|--cpu]" >&2; exit 2 ;;
    esac
done

mkdir -p logs/matrix-sphere
CPU_BIN="/tmp/opencode/matrix_sphere_test"
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. \
    -Ithird_party/Vulkan-Headers/include \
    tests/matrix_sphere_test.cpp \
    src/core/settings/MatrixSphereSettings.cpp \
    src/core/math/MatrixSphereMath.cpp \
    src/core/math/MatrixGlyphs.cpp \
    src/core/animation/MatrixSphereRain.cpp \
    src/core/character/CharacterBoneId.cpp \
    src/core/animation/AnimationPropertyRegistry.cpp \
    src/core/io/JsonWriter.cpp \
    src/core/io/GeoJsonValue.cpp \
    -o "$CPU_BIN"
"$CPU_BIN" | tee logs/matrix-sphere/cpu_test.log

if [ "$RUN_GPU" != "1" ]; then
    echo "Matrix Sphere CPU contract passed (use --gpu for Maximum-quality GPU validation)."
    exit 0
fi

if [ ! -x "$ROOT/bin/app" ]; then
    echo "bin/app missing; build with: make -j8 debug" >&2
    exit 1
fi

for tool in ffprobe ffmpeg; do
    if ! command -v "$tool" >/dev/null 2>&1; then
        echo "missing required tool: $tool" >&2
        exit 1
    fi
done

OUT="$ROOT/logs/matrix-sphere/gpu"
rm -rf "$OUT"
mkdir -p "$OUT"

run_preview() {
    local name="$1"; shift
    local frame="$1"; shift
    (
        cd "$ROOT/bin"
        env VULKAN_HIDE_UI=1 VULKAN_NO_VIDEO=1 \
            VULKAN_GRAPHICS_QUALITY=maximum \
            VULKAN_ANIMATION_AUTOTEST=matrix_sphere \
            VULKAN_ANIMATION_PREVIEW_FRAME="$frame" \
            VULKAN_ANIMATION_WIDTH=1280 VULKAN_ANIMATION_HEIGHT=720 \
            VULKAN_ANIMATION_OUTPUT="$OUT/$name" \
            VULKAN_ANIMATION_PROJECT_OUTPUT="$OUT/$name" \
            "$@" \
            "$ROOT/bin/app"
    ) >"$OUT/$name.log" 2>&1
    if grep -nE "Validation Error|VUID-|device lost|VK_ERROR_DEVICE_LOST" "$OUT/$name.log" >/dev/null; then
        echo "validation/device error in $OUT/$name.log" >&2
        grep -nE "Validation Error|VUID-|device lost|VK_ERROR_DEVICE_LOST" "$OUT/$name.log" | head -20 >&2
        exit 1
    fi
    if grep -nE "failed=[1-9]|failedFrames=[1-9]|error=\"[^\"]" "$OUT/$name.log" >/dev/null; then
        echo "preview frame reported a failure in $OUT/$name.log" >&2
        exit 1
    fi
}

run_preview normal 60
run_preview repeat 60
run_preview no_shadows 60 VULKAN_MATRIX_DISABLE_SHADOWS=1
run_preview no_flare 60 VULKAN_MATRIX_DISABLE_FLARE=1
run_preview no_glyphs 60 VULKAN_MATRIX_DISABLE_GLYPHS=1
run_preview no_glyphs_no_flare 60 VULKAN_MATRIX_DISABLE_GLYPHS=1 VULKAN_MATRIX_DISABLE_FLARE=1

python3 "$ROOT/scripts/matrix_sphere_validate.py" "$OUT" | tee "$OUT/validation.log"
echo "Matrix Sphere GPU validation passed (logs/captures under logs/matrix-sphere/gpu/)."
