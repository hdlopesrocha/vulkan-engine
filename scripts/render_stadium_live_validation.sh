#!/usr/bin/env bash
# Maximum-quality live-procedural day/night validation for the Football Stadium.
# Starts the headless Maximum app WITHOUT VULKAN_DISABLE_PROCEDURAL_SHADING,
# requires the renderer log to prove compile + adoption + live variant
# selection, refuses flat fallback, captures the fixed 28-camera review set and
# writes manifests with config/pipeline/timestamp/bytes/SHA-256/log evidence.
# Run under the shared build/GPU lock.
set -euo pipefail
cd "$(dirname "$0")/.."
ROOT="$(pwd)"
PORT="${VULKAN_RENDER_PORT:-8104}"
OUT_ROOT="${VULKAN_STADIUM_LIVE_OUT_ROOT:-${ROOT}/logs/stadium-live-procedural-validation/renders}"
PROBE_ROOT="${VULKAN_STADIUM_LIVE_PROBE_ROOT:-${ROOT}/logs/stadium-live-procedural-validation/live}"
mkdir -p "${OUT_ROOT}" "${PROBE_ROOT}"

run_mode() {
    local mode="$1"
    local out="${OUT_ROOT}/${mode}"
    local log="${out}/server.log"
    local metadata="${out}/capture_metadata.json"
    local probe_out="${out}/probe"
    if [ "${mode}" = "day" ]; then
        probe_out="${PROBE_ROOT}"
        local look=(VULKAN_TIME=Afternoon VULKAN_WEATHER=PartlyCloudy VULKAN_CLOUDS=1 VULKAN_SIM_PAUSED=1)
        local config='{"time":"Afternoon","weather":"PartlyCloudy","clouds":1,"simulationPaused":true,"moonlight":0}'
    else
        local look=(VULKAN_TIME=Night VULKAN_WEATHER=Clear VULKAN_MOONLIGHT=1 VULKAN_MOONLIGHT_INTENSITY=1.5 VULKAN_MOON=135,38 VULKAN_CLOUDS=1 VULKAN_SIM_PAUSED=1)
        local config='{"time":"Night","weather":"Clear","clouds":1,"simulationPaused":true,"moonlight":1,"moonlightIntensity":1.5,"moon":"135,38"}'
    fi
    mkdir -p "${out}" "${probe_out}"
    rm -f "${out}"/[0-9][0-9]_*.png "${out}/manifest.json" \
        "${out}/capture.log" "${out}/server.log" "${out}/session.json" \
        "${out}/capture_metadata.json" "${out}/probe.log"
    cat > "${metadata}" <<EOF
{
  "mode": "${mode}",
  "quality": "Maximum",
  "requested_resolution": "1280x720",
  "scene_path": "assets/scenes/football-stadium.vkscene",
  "flat_compatibility_env": "unset",
  "lighting_weather_config": ${config},
  "exposure_tone_mapping": {
    "tone_mapper": "ACES",
    "cinematic_tone_mapping": {"enabled": true, "exposure": 0.75},
    "clouds_exposure": 1.05,
    "source": "assets/scenes/football-stadium.vkscene authored values (no env override)"
  },
  "probe_json_ref": "${probe_out}/probe.json",
  "pipeline_requested": "live procedural shading (VULKAN_DISABLE_PROCEDURAL_SHADING unset)"
}
EOF
    echo "=== stadium live-procedural ${mode} validation capture (Maximum) ==="
    (
        cd "${ROOT}/bin"
        exec env -u VULKAN_DISABLE_PROCEDURAL_SHADING \
            VULKAN_GRAPHICS_QUALITY=maximum \
            VULKAN_HIDE_WINDOW=1 VULKAN_HIDE_UI=1 \
            VULKAN_WINDOW_WIDTH=1280 VULKAN_WINDOW_HEIGHT=720 \
            VULKAN_SERVE=1 VULKAN_SERVE_PORT="${PORT}" \
            "${look[@]}" \
            ./app --serve="${PORT}" --headless --local \
            --scene assets/scenes/football-stadium.vkscene
    ) >"${log}" 2>&1 &
    local pid=$!
    trap 'kill ${pid} 2>/dev/null || true; wait ${pid} 2>/dev/null || true' RETURN EXIT
    local probe_status=0
    set +e
    env -u VULKAN_DISABLE_PROCEDURAL_SHADING python3 scripts/probe_stadium_live_procedural.py \
        --url "http://127.0.0.1:${PORT}" --out "${probe_out}" \
        --server-pid "${pid}" --server-log "${log}" --compile-timeout 900 \
        >"${out}/probe.log" 2>&1
    probe_status=$?
    set -e
    if [ "${probe_status}" -ne 0 ]; then
        cat "${out}/probe.log" >&2 || true
        kill "${pid}" 2>/dev/null || true
        wait "${pid}" 2>/dev/null || true
        trap - RETURN EXIT
        echo "live procedural probe failed for ${mode}" >&2
        exit 1
    fi
    local capture_status=0
    set +e
    env -u VULKAN_DISABLE_PROCEDURAL_SHADING python3 scripts/capture_stadium_materials_views.py \
        --mode "${mode}" --url "http://127.0.0.1:${PORT}" --out "${out}" \
        --server-pid "${pid}" --renderer-log "${log}" \
        --require-live-procedural --live-wait 300 \
        --quality Maximum --metadata-json "${metadata}" \
        --lighting-config-json "${config}" --settle 5 \
        | tee "${out}/capture.log"
    capture_status=${PIPESTATUS[0]}
    set -e
    kill "${pid}" 2>/dev/null || true
    local server_status=0
    set +e
    wait "${pid}" 2>/dev/null
    server_status=$?
    set -e
    trap - RETURN EXIT
    if [ "${capture_status}" -ne 0 ]; then
        echo "live procedural capture failed for ${mode}" >&2
        exit 1
    fi
    if grep -nE "validation\((error|warning)|Validation Error|VUID-|VK_ERROR_DEVICE_LOST|device lost|terminate called|Segmentation fault|SIGSEGV" "${log}" >/dev/null; then
        echo "validation/device error in ${log}" >&2
        grep -nE "validation\((error|warning)|Validation Error|VUID-|VK_ERROR_DEVICE_LOST|device lost|terminate called|Segmentation fault|SIGSEGV" "${log}" | head -30 >&2
        exit 1
    fi
    grep -nE "OctreeRaymarchRenderer.*(procedural shading|compiling split shading|shading pipeline=|shader variant)|ProceduralMaterials\]|cache evicted|content ready|raymarch table" "${log}" | tail -80 > "${out}/key_log_lines.txt" || true
    python3 - "${mode}" "${out}" "${probe_out}" "${log}" "${server_status}" <<'PY'
import json, os, sys
mode, out, probe_out, log, server_status = sys.argv[1:6]
probe = json.load(open(os.path.join(probe_out, "probe.json"), encoding="utf-8"))
session = {
    "mode": mode,
    "server_status_after_sigterm": int(server_status),
    "probe_json": os.path.join(probe_out, "probe.json"),
    "live_procedural_png": os.path.join(probe_out, "live_procedural.png"),
    "probe_live_shading": probe.get("live_shading", False),
    "probe_live_mode": probe.get("live_mode", ""),
    "probe_adoption_line": probe.get("pipeline_adoption_line", ""),
    "probe_variant_line": probe.get("pipeline_ready_line", ""),
    "probe_compile_seconds": probe.get("compile_seconds", 0.0),
    "probe_adoption_seconds": probe.get("adoption_seconds", 0.0),
    "flat_env_unset": probe.get("flat_env_unset", False),
    "renderer_log": log,
    "validation_clean": True,
}
if not probe.get("live_shading") or probe.get("live_mode") in ("", "flat"):
    raise SystemExit("probe did not confirm live procedural shading")
manifest = json.load(open(os.path.join(out, "manifest.json"), encoding="utf-8"))
if manifest.get("session", {}).get("active_pipeline_mode") in ("", "unspecified"):
    raise SystemExit("capture manifest lacks active live pipeline mode")
if any(not v.get("sha256") or int(v.get("bytes", 0)) < 1024
       for v in manifest.get("views", [])):
    raise SystemExit("capture manifest has missing/empty views")
json.dump(session, open(os.path.join(out, "session.json"), "w",
                        encoding="utf-8"), indent=2)
open(os.path.join(out, "session.json"), "a", encoding="utf-8").write("\n")
PY
    echo "=== ${mode} live procedural validation complete ==="
}

for mode in ${VULKAN_RENDER_MODES:-day night}; do
    run_mode "${mode}"
done
