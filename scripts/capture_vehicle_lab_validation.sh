#!/usr/bin/env bash
# Reproducible Maximum-quality Vehicle Lab Phase 13 validation capture from the
# real engine. One hidden-window agent-server session is driven through the
# narrow `vehicle.scenario` headless control; 1280x720 (plus narrow UI) PNGs
# are archived with per-view manifest, SHA-256, build/device/env evidence.
#
# Usage: scripts/capture_vehicle_lab_validation.sh [OUT_DIR]
# Output default: logs/vehicle-lab-phase13/captures/maximum
# Run under the shared build/GPU lock; the script re-execs itself under flock
# unless VEHICLE_LAB_CAPTURE_NO_LOCK=1 is set.
set -euo pipefail
cd "$(dirname "$0")/.."
ROOT="$(pwd)"
OUT="${1:-${VEHICLE_LAB_CAPTURE_ROOT:-$ROOT/logs/vehicle-lab-phase13/captures/maximum}}"
PORT="${VEHICLE_LAB_CAPTURE_PORT:-8111}"
SCENE="assets/scenes/vehicle-lab.vkscene"

if [[ "${VEHICLE_LAB_CAPTURE_NO_LOCK:-0}" != "1" ]]; then
    VEHICLE_LAB_CAPTURE_NO_LOCK=1 flock -w 7200 /tmp/opencode/vulkan-build-gpu.lock \
        bash "$0" "$@"
    exit $?
fi

mkdir -p "$OUT"
rm -f "$OUT"/*.png "$OUT/manifest.tsv" "$OUT/manifest.json" \
    "$OUT/server.log" "$OUT/state.json"
printf 'name\tstate\tui\tcamera\twidth\theight\tbytes\tsha256\tfile\n' \
    > "$OUT/manifest.tsv"

URL="http://127.0.0.1:${PORT}"
SERVER_LOG="$OUT/server.log"
: > "$SERVER_LOG"

cleanup() {
    if [[ -n "${SERVER_PID:-}" ]] && kill -0 "$SERVER_PID" 2>/dev/null; then
        kill "$SERVER_PID" 2>/dev/null || true
        wait "$SERVER_PID" 2>/dev/null || true
    fi
}
trap cleanup EXIT

# Prefer the persistent Xwayland display used by the other lab capture
# harnesses; the default Wayland session can block headless GLFW startup in
# non-interactive agent shells.
if [[ -S /tmp/.X11-unix/X93 && -f /tmp/opencode/t02-xauth ]]; then
    export DISPLAY=:93
    export XAUTHORITY=/tmp/opencode/t02-xauth
    unset WAYLAND_DISPLAY
fi

cd "$ROOT/bin"
# Direct hidden-window app (no --headless): --headless sets VULKAN_HIDE_UI=1,
# which would remove ImGui from the ui=1 captures. VULKAN_HIDE_WINDOW keeps the
# OS window hidden on X93 while the real ImGui UI is laid out and rendered.
env -u VULKAN_HIDE_UI VULKAN_GRAPHICS_QUALITY=maximum VULKAN_NO_AUDIO=1 \
    VULKAN_DISABLE_PROCEDURAL_SHADING=1 VULKAN_DISPLACEMENT=0 \
    VULKAN_SIM_PAUSED=1 VULKAN_TIME=Afternoon \
    VULKAN_HIDE_WINDOW=1 \
    VULKAN_WINDOW_WIDTH=1280 VULKAN_WINDOW_HEIGHT=720 \
    VULKAN_SERVE_PORT="$PORT" \
    stdbuf -oL -eL ./app --serve="$PORT" --local --scene "$SCENE" > "$SERVER_LOG" 2>&1 &
SERVER_PID=$!

ready=0
for _ in $(seq 1 900); do
    if curl -fsS --max-time 3 "$URL/state" > "$OUT/state.json" 2>/dev/null; then
        ready=1; break
    fi
    if grep -q "\[SingleInstance\] another instance" "$SERVER_LOG" 2>/dev/null; then
        echo "another Vulkan app instance owns the single-instance lock; see $SERVER_LOG" >&2
        exit 1
    fi
    if ! kill -0 "$SERVER_PID" 2>/dev/null; then
        echo "Vehicle Lab server exited before ready; see $SERVER_LOG" >&2
        tail -80 "$SERVER_LOG" >&2
        exit 1
    fi
    sleep 2
done
[[ "$ready" == "1" ]] || { echo "Vehicle Lab server not ready" >&2; tail -80 "$SERVER_LOG" >&2; exit 1; }

# Wait for initial configure + stamp + raymarch table publication.
for _ in $(seq 1 600); do
    if grep -q "\[VehicleLab\] stamped" "$SERVER_LOG" 2>/dev/null; then break; fi
    if ! kill -0 "$SERVER_PID" 2>/dev/null; then
        echo "Vehicle Lab server exited before initial stamp" >&2
        tail -80 "$SERVER_LOG" >&2
        exit 1
    fi
    sleep 2
done
grep -q "\[VehicleLab\] stamped" "$SERVER_LOG" || { echo "initial vehicle stamp timeout" >&2; tail -80 "$SERVER_LOG" >&2; exit 1; }
stamp_line=$(grep -n "\[VehicleLab\] stamped" "$SERVER_LOG" | tail -1 | cut -d: -f1)
for _ in $(seq 1 600); do
    if tail -n +"$stamp_line" "$SERVER_LOG" | grep -q "\[raymarch\] published revision"; then break; fi
    sleep 1
done
tail -n +"$stamp_line" "$SERVER_LOG" | grep -q "\[raymarch\] published revision" || {
    echo "initial raymarch publication timeout" >&2; tail -80 "$SERVER_LOG" >&2; exit 1; }
sleep 2

CURRENT_SCENARIO="default"
CURRENT_STATE_ID="default"

wait_after_change() {
    local before_line="$1"
    local spec="$2"
    local deadline=$((SECONDS + 420))
    local geometry=0
    if [[ "$spec" =~ (creatorparam|creatorparams|creatorreset|undo|redo|creator=|part=|preview=|inspection=|panel=|wheel=|steer=|reset|resetdef|vehicle=|instance=|active=|placement=|select=|adaptivedistance=) ]]; then
        geometry=1
    fi
    if [[ "$spec" =~ paint ]]; then geometry=1; fi
    while (( SECONDS < deadline )); do
        local changed=0
        local stamp_line_now=""
        if [[ "$geometry" == "1" ]]; then
            if tail -n +"$((before_line + 1))" "$SERVER_LOG" | grep -q "\[VehicleLab\] stamped"; then
                changed=1
            fi
        fi
        if tail -n +"$((before_line + 1))" "$SERVER_LOG" | grep -q "\[VehicleLab\] materials updated (no restamp)"; then
            changed=1
        fi
        if [[ "$changed" == "1" ]]; then
            if [[ "$geometry" == "1" ]] && tail -n +"$((before_line + 1))" "$SERVER_LOG" | grep -q "\[VehicleLab\] stamped"; then
                stamp_line_now=$(grep -n "\[VehicleLab\] stamped" "$SERVER_LOG" | tail -1 | cut -d: -f1)
                for _ in $(seq 1 420); do
                    if tail -n +"$stamp_line_now" "$SERVER_LOG" | grep -q "\[raymarch\] published revision"; then
                        sleep 1
                        return 0
                    fi
                    sleep 1
                done
                return 1
            fi
            sleep 1
            return 0
        fi
        if ! kill -0 "$SERVER_PID" 2>/dev/null; then return 1; fi
        sleep 1
    done
    return 1
}

apply_scenario() {
    local state_id="$1"
    local spec="$2"
    CURRENT_STATE_ID="$state_id"
    CURRENT_SCENARIO="$spec"
    if [[ -z "$spec" ]]; then
        return 0
    fi
    local before_line
    before_line=$(wc -l < "$SERVER_LOG")
    local json
    json=$(python3 - "$spec" <<'PY'
import json, sys
print(json.dumps({"cmd": "vehicle.scenario", "scenario": sys.argv[1]}))
PY
)
    python3 "$ROOT/scripts/agent_client.py" --url "$URL" cmd "$json" \
        > "$OUT/scenario_${state_id}.json"
    if grep -qi '"ok": false' "$OUT/scenario_${state_id}.json"; then
        echo "scenario failed: $state_id: $spec" >&2
        cat "$OUT/scenario_${state_id}.json" >&2
        exit 1
    fi
    if [[ "$spec" =~ (creatorparam|creatorparams|creatorreset|undo|redo|creator=|part=|preview=|inspection=|panel=|wheel=|steer=|paint|reset|resetdef|vehicle=|instance=|active=|placement=|select=|adaptivedistance=) ]]; then
        if ! wait_after_change "$before_line" "$spec"; then
            echo "stamp/material update wait failed for scenario $state_id ($spec)" >&2
            tail -120 "$SERVER_LOG" >&2
            exit 1
        fi
    else
        sleep 2
    fi
}

record_png() {
    local file="$1" name="$2" ui="$3" camera="$4"
    python3 - "$file" "$name" "$CURRENT_STATE_ID" "$ui" "$camera" \
        "$OUT/manifest.tsv" "$OUT/manifest.json" <<'PY'
import hashlib, json, os, struct, sys, time
path, name, state_id, ui, camera, tsv, manifest_path = sys.argv[1:8]
with open(path, 'rb') as f:
    data = f.read()
assert data[:8] == b'\x89PNG\r\n\x1a\n', path
w, h = struct.unpack('>II', data[16:24])
sha = hashlib.sha256(data).hexdigest()
with open(tsv, 'a', encoding='utf-8') as f:
    f.write(f"{name}\t{state_id}\t{ui}\t{camera}\t{w}\t{h}\t{len(data)}\t{sha}\t{path}\n")
entry = {
    "name": name, "state": state_id, "ui": ui == "1", "camera": camera,
    "width": w, "height": h, "bytes": len(data), "sha256": sha,
    "file": path, "captured_utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
}
manifest = {"views": []}
if os.path.exists(manifest_path):
    try:
        manifest = json.load(open(manifest_path, encoding="utf-8"))
    except Exception:
        manifest = {"views": []}
manifest.setdefault("views", []).append(entry)
json.dump(manifest, open(manifest_path, "w", encoding="utf-8"), indent=2)
PY
}

capture_pose() {
    local name="$1" pos="$2" target="$3" fov="${4:-40}" ui="${5:-0}" width="${6:-1280}" height="${7:-720}"
    local file="$OUT/${name}.png"
    local url="$URL/render?format=png&width=${width}&height=${height}&ui=${ui}&pos=${pos}&target=${target}&fov=${fov}"
    rm -f "$file"
    if ! curl -fsS --max-time 420 "$url" -o "$file"; then
        echo "capture failed: $name" >&2
        exit 1
    fi
    record_png "$file" "$name" "$ui" "pos=${pos} target=${target} fov=${fov} size=${width}x${height}"
}

capture_current() {
    local name="$1" ui="${2:-0}" width="${3:-1280}" height="${4:-720}"
    local file="$OUT/${name}.png"
    local url="$URL/render?format=png&width=${width}&height=${height}&ui=${ui}"
    rm -f "$file"
    if ! curl -fsS --max-time 420 "$url" -o "$file"; then
        echo "capture failed: $name" >&2
        exit 1
    fi
    record_png "$file" "$name" "$ui" "pos=current target=current fov=current size=${width}x${height}"
}

# ---------------------------------------------------------------------------
# 1. Showroom hero views (sedan; new neutral cyclorama studio).
# ---------------------------------------------------------------------------
apply_scenario "studio_sedan" "reset;vehicle=vehicle.sedan.standard;widgetsection=0"
capture_pose "010_hero_sedan_front_three_quarter" "4.2,1.75,5.8" "0,0.62,0" 40
capture_pose "011_sedan_rear_three_quarter" "4.2,1.75,-5.8" "0,0.62,0" 40
capture_pose "012_sedan_side_silhouette" "6.4,1.35,0" "0,0.65,0" 38
capture_pose "013_sedan_front" "0,1.15,6.8" "0,0.62,0" 40
capture_pose "014_sedan_top" "0,7.6,-1.2" "0,0.55,0.1" 42

# ---------------------------------------------------------------------------
# 2. Automotive PBR paint, clearcoat, metallic/roughness & material roles.
# ---------------------------------------------------------------------------
apply_scenario "paint_clearcoat_on" "reset;vehicle=vehicle.sedan.standard;widgetsection=3"
capture_pose "020_paint_clearcoat_on" "3.0,1.55,4.2" "0.35,0.78,0.5" 30
apply_scenario "paint_clearcoat_off" "paintpbr=0.46,0.45,0.0,0.5"
capture_pose "021_paint_clearcoat_off" "3.0,1.55,4.2" "0.35,0.78,0.5" 30
apply_scenario "paint_matte" "paintpbr=0.78,0.05,0.0,0.8;paintcolor=0.24,0.02,0.02"
capture_pose "022_paint_matte_red" "3.0,1.55,4.2" "0.35,0.78,0.5" 30
apply_scenario "paint_metallic" "paintpbr=0.38,0.85,0.95,0.04;paintcolor=0.34,0.35,0.37"
capture_pose "023_paint_metallic_silver" "3.0,1.55,4.2" "0.35,0.78,0.5" 30
apply_scenario "paint_dielectric" "paintpbr=0.38,0.0,0.95,0.04;paintcolor=0.02,0.08,0.36"
capture_pose "024_paint_dielectric_blue" "3.0,1.55,4.2" "0.35,0.78,0.5" 30
apply_scenario "paint_roles_close" "paintpbr=0.38,0.45,0.95,0.04;paintcolor=0.018,0.034,0.084"
capture_pose "025_material_roles_closeup" "1.9,1.05,2.75" "0.15,0.62,0.85" 32

# ---------------------------------------------------------------------------
# 3. Genuine transmissive glazing and visible cabin.
# ---------------------------------------------------------------------------
apply_scenario "glass_complete" "reset;vehicle=vehicle.sedan.standard;inspection=CompleteVehicle"
capture_pose "030_glass_windshield_cabin" "1.25,1.18,3.25" "-0.1,0.85,0.45" 38
capture_pose "031_glass_side_cabin" "-2.25,1.12,1.55" "-0.15,0.84,0.10" 38
capture_pose "032_glass_rear_quarter_cabin" "1.8,1.18,-2.6" "0.0,0.84,-0.1" 40

# ---------------------------------------------------------------------------
# 4. Geometry detail closeups (wheel/brake, suspension, engine, interior).
# ---------------------------------------------------------------------------
apply_scenario "complete_detail" "reset;vehicle=vehicle.sedan.standard;inspection=CompleteVehicle"
capture_pose "040_wheel_brake_closeup" "-1.95,0.58,2.25" "-0.78,0.34,1.375" 30
capture_pose "041_rear_wheel_brake_closeup" "1.95,0.56,-2.25" "0.78,0.34,-1.375" 30
apply_scenario "inspect_suspension" "inspection=Suspension"
capture_pose "042_suspension_steering_closeup" "-2.4,0.68,2.25" "-0.74,0.43,1.35" 34
capture_pose "043_suspension_rear_closeup" "2.4,0.68,-2.25" "0.74,0.43,-1.35" 34
apply_scenario "inspect_engine" "inspection=EngineBay"
capture_pose "044_engine_bay_oblique" "0.95,1.42,2.35" "0.0,0.58,1.05" 40
capture_pose "045_engine_bay_top" "0.0,2.15,1.55" "0.0,0.52,0.92" 42
apply_scenario "inspect_interior" "inspection=Interior"
capture_pose "046_interior_cabin_context" "0.45,1.15,-0.85" "-0.18,0.96,0.75" 62
capture_pose "047_interior_dashboard" "-0.05,1.14,-0.42" "-0.22,0.97,0.86" 60
capture_pose "048_interior_rear_seats" "0.55,1.10,-1.25" "-0.25,0.95,-0.35" 62

# ---------------------------------------------------------------------------
# 5. Other body styles: SUV and sports coupé in the new studio.
# ---------------------------------------------------------------------------
apply_scenario "suv_hero" "reset;vehicle=vehicle.suv.standard;inspection=CompleteVehicle;widgetsection=0"
capture_pose "050_suv_hero_front_three_quarter" "4.6,2.0,6.4" "0,0.85,0" 40
capture_pose "051_suv_rear_three_quarter" "4.6,2.0,-6.4" "0,0.85,0" 40
apply_scenario "coupe_hero" "reset;vehicle=vehicle.sportscoupe.standard;widgetsection=0"
capture_pose "052_sportscoupe_hero_front_three_quarter" "4.1,1.55,5.7" "0,0.58,0" 40
capture_pose "053_sportscoupe_side" "-6.0,1.2,0" "0,0.6,0" 38

# ---------------------------------------------------------------------------
# 6. Parametric Creator: two visibly different configurations, same camera.
# ---------------------------------------------------------------------------
PARAM_POSE="4.5,1.9,6.3"
PARAM_TARGET="0,0.68,0"
apply_scenario "param_compact" "creator=vehicle.sedan.standard;creatorparams=wheelbase:2.55,frontOverhang:0.95,rearOverhang:0.85,width:1.78,height:1.40,frontTrack:1.50,rearTrack:1.50,groundClearance:0.15,wheelRadius:0.32,tireWidth:0.22;widgetsection=7"
capture_pose "060_creator_param_compact" "$PARAM_POSE" "$PARAM_TARGET" 40
apply_scenario "param_longwide" "creator=vehicle.sedan.standard;creatorparams=wheelbase:3.25,frontOverhang:1.05,rearOverhang:1.15,width:2.00,height:1.66,frontTrack:1.76,rearTrack:1.78,groundClearance:0.24,wheelRadius:0.40,tireWidth:0.29;widgetsection=7"
capture_pose "061_creator_param_longwide" "$PARAM_POSE" "$PARAM_TARGET" 40
capture_pose "062_ui_creator_ready" "3.9,1.75,5.4" "0,0.66,0" 42 1

# ---------------------------------------------------------------------------
# 7. Component library UI, part install, isolated preview above floor.
# ---------------------------------------------------------------------------
apply_scenario "parts_installed" "reset;vehicle=vehicle.sedan.standard;part=wheel.sport18;part=brake.performance;part=seat.sport;part=grille.sport;widgetsection=8"
capture_pose "070_parts_installed_hero" "4.2,1.75,5.8" "0,0.62,0" 40
capture_pose "071_ui_component_library_filtered" "3.9,1.75,5.4" "0,0.66,0" 42 1
capture_pose "072_ui_component_library_narrow" "3.9,1.75,5.4" "0,0.66,0" 42 1 960 600
apply_scenario "part_preview" "clearpreview;reset;vehicle=vehicle.sedan.standard;preview=wheel.performance19;view=Preview;widgetsection=8"
capture_current "073_ui_component_preview" 1
apply_scenario "part_preview_unframed" "clearpreview;reset;vehicle=vehicle.sedan.standard;preview=wheel.performance19;view=Preview"
capture_current "074_preview_isolated_above_floor" 0
apply_scenario "view_preview" "view=Preview"
capture_current "075_view_preset_preview" 0

# ---------------------------------------------------------------------------
# 8. Adaptive SDF detail near/far comparison (same camera and vehicle).
# ---------------------------------------------------------------------------
apply_scenario "adaptive_near" "clearpreview;reset;vehicle=vehicle.sedan.standard;adaptivedistance=4;widgetsection=0"
capture_pose "080_adaptive_near" "4.2,1.75,5.8" "0,0.62,0" 40
apply_scenario "adaptive_far" "adaptivedistance=13"
capture_pose "081_adaptive_far" "4.2,1.75,5.8" "0,0.62,0" 40

# ---------------------------------------------------------------------------
# Final metadata and validation clean check.
# ---------------------------------------------------------------------------
if grep -nE "validation\((error|warning)|Validation Error|VUID-|VK_ERROR_DEVICE_LOST|device lost|terminate called|Segmentation fault|SIGSEGV" "$SERVER_LOG" >/dev/null; then
    echo "Validation/device error in $SERVER_LOG" >&2
    grep -nE "validation\((error|warning)|Validation Error|VUID-|VK_ERROR_DEVICE_LOST|device lost|terminate called|Segmentation fault|SIGSEGV" "$SERVER_LOG" | head -40 >&2
    exit 1
fi

python3 - "$OUT/manifest.json" "$OUT" "$ROOT" "$SERVER_LOG" "$PORT" <<'PY'
import json, os, platform, subprocess, sys, time
manifest_path, out, root, server_log, port = sys.argv[1:6]
manifest = json.load(open(manifest_path, encoding="utf-8"))
def git(*args):
    try:
        return subprocess.check_output(["git", "-C", root, *args], text=True).strip()
    except Exception:
        return ""
log_text = open(server_log, encoding="utf-8", errors="replace").read()
device_lines = [line.strip() for line in log_text.splitlines()
                if any(k in line for k in ("Physical device", "GPU", "Vulkan", "RADV", "driver", "Driver", "validation", "Validation"))]
stamp_lines = [line.strip() for line in log_text.splitlines()
               if "[VehicleLab]" in line or "[raymarch] published" in line]
manifest["metadata"] = {
    "task": "vehicle-lab-phase13",
    "captured_utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
    "git_commit": git("rev-parse", "HEAD"),
    "git_branch": git("rev-parse", "--abbrev-ref", "HEAD"),
    "build_timestamp": open(os.path.join(root, "bin", "build_timestamp.txt")).read().strip() if os.path.exists(os.path.join(root, "bin", "build_timestamp.txt")) else "",
    "quality": "maximum",
    "resolution": "1280x720",
    "scene": "assets/scenes/vehicle-lab.vkscene",
    "scene_type": "vehicle-lab",
    "server_command": "./app --serve=%s --local --scene assets/scenes/vehicle-lab.vkscene" % port,
    "server_env": {
        "VULKAN_GRAPHICS_QUALITY": "maximum",
        "VULKAN_NO_AUDIO": "1",
        "VULKAN_DISABLE_PROCEDURAL_SHADING": "1",
        "VULKAN_DISPLACEMENT": "0",
        "VULKAN_SIM_PAUSED": "1",
        "VULKAN_TIME": "Afternoon",
        "VULKAN_HIDE_WINDOW": "1",
        "VULKAN_WINDOW_WIDTH": "1280",
        "VULKAN_WINDOW_HEIGHT": "720",
    },
    "compatibility_path": "RADV flat-procedural solid-shade compatibility (VULKAN_DISABLE_PROCEDURAL_SHADING=1, VULKAN_DISPLACEMENT=0); Maximum shadows/reflections/GI/transparency active",
    "scenario_control": "WebSocket vehicle.scenario (scripts/agent_client.py)",
    "host": platform.node(),
    "kernel": platform.platform(),
    "device_log_lines": device_lines[:40],
    "server_log": server_log,
    "stamp_log_lines": stamp_lines,
    "view_count": len(manifest.get("views", [])),
    "validation_scan": "no validation errors/VUID/device-lost/SIGSEGV in server.log",
}
json.dump(manifest, open(manifest_path, "w", encoding="utf-8"), indent=2)
PY

echo "Captured $(($(wc -l < "$OUT/manifest.tsv") - 1)) Vehicle Lab Phase 13 Maximum screenshots under $OUT"
