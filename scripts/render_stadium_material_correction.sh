#!/usr/bin/env bash
# Maximum-quality day/night review capture for the Football Stadium material
# assignment/rendering correction task. Run under the shared build/GPU lock.
# Captures use the documented RADV compatibility flat-shading path
# (VULKAN_DISABLE_PROCEDURAL_SHADING=1); live procedural attempts are logged
# separately under logs/stadium-material-correction/live/.
set -euo pipefail
cd "$(dirname "$0")/.."
ROOT="$(pwd)"
PORT="${VULKAN_RENDER_PORT:-8101}"
OUT_ROOT="${VULKAN_STADIUM_OUT_ROOT:-${ROOT}/logs/stadium-material-correction/renders}"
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
    echo "=== stadium material correction ${mode} review capture (Maximum, flat compatibility) ==="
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
    trap 'kill ${pid} 2>/dev/null || true; wait ${pid} 2>/dev/null || true' RETURN EXIT
    local capture_ok=1
    if ! python3 scripts/capture_stadium_materials_views.py \
        --mode "${mode}" --url "http://127.0.0.1:${PORT}" --out "${out}" \
        --server-pid "${pid}" | tee "${out}/capture.log"; then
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
        grep -nE "validation\((error|warning)|Validation Error|VUID-|VK_ERROR_DEVICE_LOST|device lost|terminate called" "${log}" | head -30 >&2
        exit 1
    fi
    grep -nE "ProceduralMaterials\]|cache evicted|content ready|raymarch table|shader variant" "${log}" | tail -80 > "${out}/key_log_lines.txt" || true
}

for mode in ${VULKAN_RENDER_MODES:-day night}; do
    run_mode "${mode}"
done
