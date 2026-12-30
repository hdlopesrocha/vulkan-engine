#!/usr/bin/env bash
# Headless Maximum-quality steady-state benchmark for the complete football
# stadium complex (day and night looks). Run under the shared build/GPU lock:
#   flock -w 7200 /tmp/opencode/vulkan-build-gpu.lock scripts/bench_football_stadium_complex.sh
set -euo pipefail
cd "$(dirname "$0")/.."
ROOT="$(pwd)"
OUT="${ROOT}/logs/football-stadium-complex/bench"
FRAMES="${FRAMES:-30}"
mkdir -p "${OUT}"

run_case() {
    local name="$1"; shift
    local log="${OUT}/${name}.log"
    echo "=== football-stadium benchmark ${name} (Maximum ${FRAMES} frames) ==="
    (
        cd "${ROOT}/bin"
        rm -f screenshot.png
        exec env \
            VULKAN_GRAPHICS_QUALITY=maximum \
            VULKAN_DISABLE_PROCEDURAL_SHADING=1 \
            VULKAN_HIDE_UI=1 VULKAN_HIDE_WINDOW=1 \
            VULKAN_WINDOW_WIDTH=1280 VULKAN_WINDOW_HEIGHT=720 \
            VULKAN_CAMERA="128,78,116,47.816,-23.189,0" \
            VULKAN_BENCH_REPORT=1 \
            VULKAN_BENCH_EXIT_AFTER="${FRAMES}" \
            "$@" \
            ./app --scene assets/scenes/football-stadium.vkscene --headless --local
    ) >"${log}" 2>&1
    if grep -nE "validation\((error|warning)|Validation Error|VUID-|VK_ERROR_DEVICE_LOST|device lost|terminate called" "${log}" >/dev/null; then
        echo "validation/device error in ${log}" >&2
        grep -nE "validation\((error|warning)|Validation Error|VUID-|VK_ERROR_DEVICE_LOST|device lost|terminate called" "${log}" | head -20 >&2
        exit 1
    fi
    if [ -f "${ROOT}/bin/screenshot.png" ]; then
        mv -f "${ROOT}/bin/screenshot.png" "${OUT}/${name}.png"
    fi
    grep -E '^\[Bench\]' "${log}" | tail -1
}

run_case day VULKAN_TIME=Afternoon VULKAN_WEATHER=PartlyCloudy VULKAN_CLOUDS=1 VULKAN_SIM_PAUSED=1
run_case night VULKAN_TIME=Night VULKAN_WEATHER=Clear VULKAN_MOONLIGHT=1 VULKAN_MOONLIGHT_INTENSITY=1.5 VULKAN_MOON=135,38 VULKAN_CLOUDS=1 VULKAN_SIM_PAUSED=1
