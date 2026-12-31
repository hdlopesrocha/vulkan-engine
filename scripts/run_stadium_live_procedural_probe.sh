#!/usr/bin/env bash
# Diagnostic live-procedural probe for the Football Stadium correction task.
# Runs the Maximum headless app WITHOUT VULKAN_DISABLE_PROCEDURAL_SHADING and
# records the exact RADV cold-compile/runtime outcome under
# logs/stadium-material-correction/live/. Run under the shared build/GPU lock.
set -uo pipefail
cd "$(dirname "$0")/.."
ROOT="$(pwd)"
PORT="${VULKAN_RENDER_PORT:-8102}"
OUT="${VULKAN_STADIUM_PROBE_OUT:-${ROOT}/logs/stadium-material-correction/live}"
mkdir -p "${OUT}"
rm -f "${OUT}/probe.json" "${OUT}/live_probe.png" "${OUT}/result.txt"
(
    cd "${ROOT}/bin"
    exec env -u VULKAN_DISABLE_PROCEDURAL_SHADING \
        VULKAN_GRAPHICS_QUALITY=maximum \
        VULKAN_HIDE_WINDOW=1 VULKAN_HIDE_UI=1 \
        VULKAN_WINDOW_WIDTH=1280 VULKAN_WINDOW_HEIGHT=720 \
        VULKAN_SERVE=1 VULKAN_SERVE_PORT="${PORT}" \
        VULKAN_TIME=Afternoon VULKAN_WEATHER=PartlyCloudy \
        VULKAN_CLOUDS=1 VULKAN_SIM_PAUSED=1 \
        ./app --serve="${PORT}" --headless --local \
        --scene assets/scenes/football-stadium.vkscene
) >"${OUT}/server.log" 2>&1 &
pid=$!
python3 scripts/probe_stadium_live_procedural.py \
    --url "http://127.0.0.1:${PORT}" --out "${OUT}" --server-pid "${pid}" \
    --server-log "${OUT}/server.log" --compile-timeout 900 \
    >"${OUT}/probe.log" 2>&1
probe_status=$?
# Let an asynchronous pipeline-compile crash surface before deciding.
sleep 5
if kill -0 "${pid}" 2>/dev/null; then
    kill "${pid}" 2>/dev/null || true
    wait "${pid}" 2>/dev/null
    server_status=$?
    server_state="terminated-after-probe"
else
    wait "${pid}" 2>/dev/null
    server_status=$?
    server_state="exited-during-probe"
fi
{
    echo "probe_status=${probe_status}"
    echo "server_status=${server_status}"
    echo "server_state=${server_state}"
    echo "flat_compatibility_env=unset"
    echo "scene=assets/scenes/football-stadium.vkscene"
    echo "quality=maximum"
    echo "resolution=1280x720"
    echo "port=${PORT}"
    echo "command=VULKAN_GRAPHICS_QUALITY=maximum VULKAN_SERVE=1 VULKAN_TIME=Afternoon VULKAN_WEATHER=PartlyCloudy VULKAN_CLOUDS=1 VULKAN_SIM_PAUSED=1 ./app --serve=${PORT} --headless --local --scene assets/scenes/football-stadium.vkscene"
} > "${OUT}/result.txt"
cat "${OUT}/result.txt"
exit 0
