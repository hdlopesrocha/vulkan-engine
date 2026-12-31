#!/usr/bin/env bash
# Reproducible Maximum-quality Vehicle Lab validation capture from the real
# engine. One hidden-window agent-server session is driven through the narrow
# `vehicle.scenario` headless control, capturing 1280x720 PNGs with full
# per-view manifest and server/build/device evidence.
#
# Usage: scripts/capture_vehicle_lab_validation.sh [OUT_DIR]
# Output default: logs/vehicle-lab-validation/captures
# Run under the shared build/GPU lock; the script re-execs itself under flock
# unless VEHICLE_LAB_CAPTURE_NO_LOCK=1 is set.
set -euo pipefail
cd "$(dirname "$0")/.."
ROOT="$(pwd)"
OUT="${1:-${VEHICLE_LAB_CAPTURE_ROOT:-$ROOT/logs/vehicle-lab-validation/captures}}"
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

cd "$ROOT/bin"
env VULKAN_GRAPHICS_QUALITY=maximum VULKAN_NO_AUDIO=1 VULKAN_DISABLE_PROCEDURAL_SHADING=1 VULKAN_DISPLACEMENT=0 \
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
        cat "$SERVER_LOG" >&2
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

# Wait for the initial configure + stamp + raymarch table publication.
for _ in $(seq 1 300); do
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
for _ in $(seq 1 300); do
    if tail -n +"$stamp_line" "$SERVER_LOG" | grep -q "\[raymarch\] published revision"; then break; fi
    sleep 1
done
tail -n +"$stamp_line" "$SERVER_LOG" | grep -q "\[raymarch\] published revision" || {
    echo "initial raymarch publication timeout" >&2; tail -80 "$SERVER_LOG" >&2; exit 1; }
sleep 2

CURRENT_SCENARIO="default"
CURRENT_STATE_ID="default"

wait_after_stamp() {
    local before_line="$1"
    local deadline=$((SECONDS + 420))
    while (( SECONDS < deadline )); do
        if tail -n +"$((before_line + 1))" "$SERVER_LOG" | grep -q "\[VehicleLab\] stamped"; then
            local stamp
            stamp=$(grep -n "\[VehicleLab\] stamped" "$SERVER_LOG" | tail -1 | cut -d: -f1)
            while (( SECONDS < deadline )); do
                if tail -n +"$stamp" "$SERVER_LOG" | grep -q "\[raymarch\] published revision"; then
                    sleep 1
                    return 0
                fi
                sleep 1
            done
            return 1
        fi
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
    if [[ "$spec" =~ (vehicle=|inspection=|panel=|wheel=|steer=|paint|paintbase=|part=|preview=|creator=|reset|select=|instance=|active=|placement=) ]]; then
        if ! wait_after_stamp "$before_line"; then
            echo "stamp/raymarch wait failed for scenario $state_id ($spec)" >&2
            tail -120 "$SERVER_LOG" >&2
            exit 1
        fi
    else
        sleep 2
    fi
}

capture_current() {
    local name="$1"
    local ui="${2:-0}"
    local file="$OUT/${name}.png"
    local url="$URL/render?format=png&width=1280&height=720&ui=${ui}"
    if ! curl -fsS --max-time 300 "$url" -o "$file"; then
        echo "capture failed: $name" >&2
        exit 1
    fi
    python3 - "$file" "$name" "$CURRENT_STATE_ID" "$ui" "current" \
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
    local name="$1" pos="$2" target="$3" fov="${4:-40}" ui="${5:-0}" up="${6:-}"
    local file="$OUT/${name}.png"
    local url="$URL/render?format=png&width=1280&height=720&ui=${ui}&pos=${pos}&target=${target}&fov=${fov}"
    if [[ -n "$up" ]]; then url="${url}&up=${up}"; fi
    rm -f "$file"
    curl -fsS --max-time 300 "$url" -o "$file"
    python3 - "$file" "$name" "$CURRENT_STATE_ID" "$ui" "pos=${pos} target=${target} fov=${fov}" \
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

# ---------------------------------------------------------------------------
# 1. Complete sedan: exterior proportions, studio, wheels/brakes.
# ---------------------------------------------------------------------------
apply_scenario "complete" ""
capture_pose "001_studio_authored" "3.7,2.05,5.4" "0,0.65,0" 42
capture_pose "002_front" "0,0.95,5.6" "0,0.62,0" 40
capture_pose "003_rear" "0,0.95,-5.6" "0,0.62,0" 40
capture_pose "004_left_side" "-5.4,0.95,0" "0,0.62,0" 40
capture_pose "005_right_side" "5.4,0.95,0" "0,0.62,0" 40
capture_pose "006_front_three_quarter" "3.4,1.55,4.2" "0,0.60,0" 40
capture_pose "007_rear_three_quarter" "3.4,1.55,-4.2" "0,0.60,0" 40
capture_pose "008_top" "0.0,7.4,-2.7" "0,0.35,0.15" 40 0 ""
capture_pose "009_environment_wide" "5.6,3.1,7.6" "0,0.5,0" 50
capture_pose "010_environment_studio" "3.2,1.8,6.2" "0,0.55,0" 46
capture_pose "011_wheel_front_left" "-2.0,0.62,2.15" "-0.78,0.35,1.38" 32
capture_pose "012_wheel_rear_right" "2.0,0.58,-2.15" "0.78,0.35,-1.38" 32
capture_pose "013_wheel_arch_close" "-1.8,0.72,2.0" "-0.72,0.38,1.38" 36
capture_pose "014_brake_caliper_close" "-1.7,0.55,2.1" "-0.78,0.35,1.38" 26
capture_pose "015_underbody_low" "1.9,0.18,2.1" "0,0.30,0" 45

# ---------------------------------------------------------------------------
# 2. Vehicle library variants (built-in definitions).
# ---------------------------------------------------------------------------
apply_scenario "sedan_luxury" "vehicle=vehicle.sedan.luxury"
capture_pose "020_sedan_luxury_three_quarter" "3.4,1.55,4.2" "0,0.60,0" 40
apply_scenario "sedan_sport" "vehicle=vehicle.sedan.sport"
capture_pose "021_sedan_sport_front_three_quarter" "3.2,1.4,4.0" "0,0.58,0" 40
apply_scenario "sportscoupe_standard" "vehicle=vehicle.sportscoupe.standard"
capture_pose "022_sportscoupe_standard_three_quarter" "3.2,1.35,3.9" "0,0.55,0" 40
apply_scenario "sportscoupe_performance" "vehicle=vehicle.sportscoupe.performance"
capture_pose "023_sportscoupe_performance_three_quarter" "3.2,1.35,3.9" "0,0.55,0" 40
apply_scenario "suv_standard" "vehicle=vehicle.suv.standard"
capture_pose "024_suv_standard_three_quarter" "3.5,1.7,4.4" "0,0.72,0" 40
apply_scenario "suv_offroad" "vehicle=vehicle.suv.offroad"
capture_pose "025_suv_offroad_three_quarter" "3.5,1.7,4.4" "0,0.72,0" 40
apply_scenario "suv_offroad_side" "vehicle=vehicle.suv.offroad"
capture_pose "026_suv_offroad_side" "-5.2,1.25,0" "0,0.72,0" 40

# ---------------------------------------------------------------------------
# 3. Inspection modes.
# ---------------------------------------------------------------------------
apply_scenario "complete_again" "vehicle=vehicle.sedan.standard"
apply_scenario "inspect_exterior" "inspection=Exterior"
capture_pose "030_inspection_exterior" "3.6,1.5,4.4" "0,0.60,0" 40
apply_scenario "inspect_chassis" "inspection=Chassis"
capture_pose "031_inspection_chassis_side" "3.0,1.15,3.8" "0,0.42,0" 42
capture_pose "032_inspection_chassis_low" "-2.8,0.75,3.2" "0,0.32,0" 44
apply_scenario "inspect_wheels_brakes" "inspection=WheelsBrakes"
capture_pose "033_inspection_wheels_brakes" "-2.4,0.72,2.4" "-0.72,0.35,1.38" 38
apply_scenario "inspect_suspension" "inspection=Suspension"
capture_pose "034_inspection_suspension" "-2.8,0.75,2.4" "-0.72,0.42,1.38" 38
capture_pose "035_inspection_suspension_rear" "2.8,0.75,-2.4" "0.72,0.42,-1.38" 38
apply_scenario "inspect_steering" "inspection=Steering;steer=25"
capture_pose "036_inspection_steering_quarter" "0.8,1.1,4.8" "0,0.5,0" 40
capture_pose "037_inspection_steering_wheel" "-2.5,0.75,2.5" "-0.72,0.42,1.38" 36
apply_scenario "inspect_drivetrain" "inspection=Drivetrain"
capture_pose "038_inspection_drivetrain_rear" "2.8,1.0,-3.6" "0,0.35,0" 44
capture_pose "039_inspection_drivetrain_low" "1.8,0.3,2.0" "0,0.30,0" 45
apply_scenario "inspect_transmission" "inspection=Transmission"
capture_pose "040_inspection_transmission" "2.4,0.8,2.6" "0,0.38,0" 42
apply_scenario "inspect_engine_bay" "inspection=EngineBay"
capture_pose "041_inspection_engine_bay" "0.85,1.5,2.4" "0,0.55,1.0" 42
capture_pose "042_inspection_engine_bay_top" "0.0,2.25,1.75" "0,0.52,0.9" 42
apply_scenario "inspect_exhaust" "inspection=Exhaust"
capture_pose "043_inspection_exhaust" "1.4,0.5,-3.6" "0,0.25,-1.0" 40
apply_scenario "inspect_interior" "inspection=Interior"
capture_pose "044_inspection_interior_dashboard" "-0.10,1.16,-0.55" "-0.18,0.98,0.85" 62
capture_pose "045_inspection_interior_seats" "0.0,1.15,-0.95" "0.0,0.95,0.25" 62
capture_pose "046_inspection_interior_seat_close" "0.35,1.12,-0.10" "-0.36,0.95,0.02" 60
capture_pose "047_inspection_interior_roof" "0.0,0.98,-0.9" "0.0,1.35,0.10" 72
capture_pose "048_inspection_interior_door" "0.35,1.02,0.22" "-0.86,0.84,0.25" 64
apply_scenario "inspect_isolate" "select=wheel.fl.corner;inspection=IsolateSelected"
capture_pose "049_inspection_isolate_wheel" "-2.2,0.7,2.3" "-0.72,0.35,1.38" 34

# ---------------------------------------------------------------------------
# 4. Interactions, parts, preview, creator.
# ---------------------------------------------------------------------------
apply_scenario "complete_reset" "reset"
apply_scenario "interaction_panels" "panel=driver-door=1,bonnet=1,boot=1"
capture_pose "050_panels_front_three_quarter" "3.6,1.8,4.4" "0,0.62,0" 42
capture_pose "051_panels_rear_three_quarter" "3.6,1.8,-4.4" "0,0.62,0" 42
capture_pose "052_panels_left_side" "-5.0,1.4,0.2" "0,0.65,0" 42
apply_scenario "interaction_steer_wheel" "reset;panel=driver-door=0;steer=25;wheel=60"
capture_pose "053_steering_wheels" "3.2,1.3,4.2" "0,0.55,0" 40
capture_pose "054_steering_wheel_close" "-2.5,0.75,2.5" "-0.72,0.42,1.38" 36
apply_scenario "parts_installed" "reset;part=wheel.sport18;part=brake.performance;part=seat.sport;part=grille.sport"
capture_pose "055_parts_front_three_quarter" "3.3,1.45,4.2" "0,0.58,0" 40
capture_pose "056_parts_grille_close" "0,0.72,2.85" "0,0.62,2.25" 38
capture_pose "057_parts_wheel_close" "-2.0,0.62,2.15" "-0.78,0.35,1.38" 32
apply_scenario "parts_interior" "inspection=Interior"
capture_pose "058_parts_seat_interior" "0.35,1.12,-0.10" "-0.36,0.95,0.02" 60
apply_scenario "part_preview" "clearpreview;reset;preview=wheel.performance19"
capture_pose "059_part_preview_pair" "4.4,2.0,5.8" "1.3,0.5,0" 46
capture_pose "060_part_preview_close" "4.4,1.0,2.6" "3.2,0.35,0" 38
apply_scenario "creator_custom" "clearpreview;reset;creator=vehicle.sedan.standard;paint=120,0.65,0.45;part=wheel.sport18"
capture_pose "061_creator_custom_front" "3.3,1.45,4.2" "0,0.58,0" 40
capture_pose "062_creator_custom_rear" "3.3,1.45,-4.2" "0,0.58,0" 40

# ---------------------------------------------------------------------------
# 5. View presets (applyVehicleLabView path; capture current camera).
# ---------------------------------------------------------------------------
apply_scenario "view_front_three_quarter" "reset;vehicle=vehicle.sedan.standard;view=FrontThreeQuarter"
capture_current "063_view_preset_front_three_quarter"
apply_scenario "view_interior" "inspection=Interior;view=Interior"
capture_current "064_view_preset_interior"
apply_scenario "view_engine_bay" "inspection=EngineBay;view=EngineBay"
capture_current "065_view_preset_engine_bay"
apply_scenario "view_underside" "inspection=Chassis;view=Underside"
capture_current "066_view_preset_underside"

# ---------------------------------------------------------------------------
# 6. UI sections (library/creator/component library/inspection/interaction).
# ---------------------------------------------------------------------------
apply_scenario "ui_overview" "reset;vehicle=vehicle.sedan.standard;widgetsection=0"
capture_pose "070_ui_overview" "3.7,2.05,5.4" "0,0.65,0" 42 1
apply_scenario "ui_inspection" "inspection=EngineBay;view=EngineBay;widgetsection=4"
capture_pose "071_ui_inspection_modes" "3.7,2.05,5.4" "0,0.65,0" 42 1
apply_scenario "ui_interaction" "reset;panel=driver-door=1;widgetsection=5"
capture_pose "072_ui_interaction" "3.7,2.05,5.4" "0,0.65,0" 42 1
apply_scenario "ui_library" "reset;widgetsection=6"
capture_pose "073_ui_vehicle_library" "3.7,2.05,5.4" "0,0.65,0" 42 1
apply_scenario "ui_creator" "creator=vehicle.sedan.standard;paint=120,0.65,0.45;widgetsection=7"
capture_pose "074_ui_vehicle_creator" "3.7,2.05,5.4" "0,0.65,0" 42 1
apply_scenario "ui_component_library" "reset;part=wheel.performance19;widgetsection=8"
capture_pose "075_ui_component_library" "3.7,2.05,5.4" "0,0.65,0" 42 1
apply_scenario "ui_component_preview" "preview=wheel.performance19;widgetsection=8"
capture_pose "076_ui_component_preview" "5.4,2.4,7.4" "0.7,0.55,0" 46 1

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
manifest["metadata"] = {
    "task": "vehicle-lab-runtime-validation-closure",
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
    "scenario_control": "WebSocket vehicle.scenario (scripts/agent_client.py)",
    "host": platform.node(),
    "kernel": platform.platform(),
    "device_log_lines": device_lines[:40],
    "server_log": server_log,
    "view_count": len(manifest.get("views", [])),
}
json.dump(manifest, open(manifest_path, "w", encoding="utf-8"), indent=2)
PY

echo "Captured $(($(wc -l < "$OUT/manifest.tsv") - 1)) Vehicle Lab Maximum screenshots under $OUT"
