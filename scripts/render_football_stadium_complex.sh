#!/usr/bin/env bash
# Fixed-camera day/night review capture for the complete football stadium scene.
# Must be run from the repository root. Call under the shared build/GPU lock:
#   flock -w 7200 /tmp/opencode/vulkan-build-gpu.lock scripts/render_football_stadium_complex.sh
# Starts one Maximum-quality headless agent server per lighting mode, captures
# every authored fixed camera through GET /render, saves PNGs + manifest under
# logs/football-stadium-complex/renders/<mode>/, and stops only the app it owns.
set -euo pipefail
cd "$(dirname "$0")/.."
ROOT="$(pwd)"
PORT="${VULKAN_RENDER_PORT:-8099}"
OUT_ROOT="${ROOT}/logs/football-stadium-complex/renders"
mkdir -p "${OUT_ROOT}"

run_mode() {
    local mode="$1"
    local out="${OUT_ROOT}/${mode}"
    local log="${out}/server.log"
    mkdir -p "${out}"
    if [ "${mode}" = "day" ]; then
        local look=(VULKAN_TIME=Afternoon VULKAN_WEATHER=PartlyCloudy VULKAN_CLOUDS=1 VULKAN_SIM_PAUSED=1)
    else
        local look=(VULKAN_TIME=Night VULKAN_WEATHER=Clear VULKAN_MOONLIGHT=1 VULKAN_MOONLIGHT_INTENSITY=1.5 VULKAN_MOON=135,38 VULKAN_CLOUDS=1 VULKAN_SIM_PAUSED=1)
    fi
    echo "=== football-stadium ${mode} review capture (Maximum) ==="
    (
        cd "${ROOT}/bin"
        exec env \
            VULKAN_GRAPHICS_QUALITY=maximum \
            VULKAN_DISABLE_PROCEDURAL_SHADING=1 \
            VULKAN_HIDE_WINDOW=1 VULKAN_HIDE_UI=1 \
            VULKAN_WINDOW_WIDTH=1280 VULKAN_WINDOW_HEIGHT=720 \
            VULKAN_SERVE=1 VULKAN_SERVE_PORT="${PORT}" \
            "${look[@]}" \
            ./app --serve="${PORT}" --headless --local \
            --scene assets/scenes/football-stadium.vkscene
    ) >"${log}" 2>&1 &
    local pid=$!
    trap 'kill "${pid}" 2>/dev/null || true; wait "${pid}" 2>/dev/null || true' RETURN EXIT
    local capture_ok=1
    if ! python3 scripts/capture_football_stadium_views.py \
        --mode "${mode}" --url "http://127.0.0.1:${PORT}" --out "${out}" \
        --server-pid "${pid}" \
        | tee "${out}/capture.log"; then
        capture_ok=0
    fi
    kill "${pid}" 2>/dev/null || true
    wait "${pid}" 2>/dev/null || true
    trap - RETURN EXIT
    if [ "${capture_ok}" -ne 1 ]; then
        echo "capture failed for ${mode}" >&2
        exit 1
    fi
    if grep -nE "validation\((error|warning)|Validation Error|VUID-|VK_ERROR_DEVICE_LOST|device lost|terminate called" "${log}" >/dev/null; then
        echo "validation/device error in ${log}" >&2
        grep -nE "validation\((error|warning)|Validation Error|VUID-|VK_ERROR_DEVICE_LOST|device lost|terminate called" "${log}" | head -20 >&2
        exit 1
    fi
}

for mode in ${VULKAN_RENDER_MODES:-day night}; do
    run_mode "${mode}"
done
