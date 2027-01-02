#!/usr/bin/env bash
# Reproducible Vehicle Lab Phase 14 Maximum-quality capture for the seven
# profile-driven automotive body architectures, lineup, Creator parameter
# configurations and genuine Phase 13 before captures.
#
# Runs under the shared build/GPU lock unless VEHICLE_LAB_PHASE14_NO_LOCK=1.
# Output default: logs/vehicle-lab-phase14/captures/maximum
set -euo pipefail
cd "$(dirname "$0")/.."
ROOT="$(pwd)"
OUT="${1:-$ROOT/logs/vehicle-lab-phase14/captures/maximum}"
PORT="${VEHICLE_LAB_CAPTURE_PORT:-8131}"
SCENE="assets/scenes/vehicle-lab.vkscene"

if [[ "${VEHICLE_LAB_PHASE14_NO_LOCK:-0}" != "1" ]]; then
    VEHICLE_LAB_PHASE14_NO_LOCK=1 flock -w 7200 /tmp/opencode/vulkan-build-gpu.lock \
        bash "$0" "$@"
    exit $?
fi

mkdir -p "$OUT" "$ROOT/logs/vehicle-lab-phase14/before"
rm -f "$OUT"/*.png "$OUT/manifest.tsv" "$OUT/manifest.json" \
    "$OUT/server.log" "$OUT/state.json"
printf 'name\tstate\tui\tcamera\twidth\theight\tbytes\tsha256\tfile\n' \
    > "$OUT/manifest.tsv"

# Genuine Phase 13 baseline captures (same native Maximum studio) copied into
# the evidence folder for before/after comparison; hashes are re-recorded.
BEFORE="$ROOT/logs/vehicle-lab-phase14/before"
rm -f "$BEFORE"/*.png "$BEFORE/manifest.tsv"
printf 'name\tsource\twidth\theight\tbytes\tsha256\tfile\n' > "$BEFORE/manifest.tsv"
P13_CAPTURES="${VEHICLE_LAB_PHASE13_CAPTURE_DIR:-}"
if [[ -z "$P13_CAPTURES" ]]; then
  for candidate in "$ROOT/logs/vehicle-lab-phase13/captures/maximum" \
                   "/home/hdlrocha/vulkan-engine/logs/vehicle-lab-phase13/captures/maximum"; do
    if [[ -d "$candidate" ]]; then P13_CAPTURES="$candidate"; break; fi
  done
fi
if [[ -n "$P13_CAPTURES" && -d "$P13_CAPTURES" ]]; then
  for pair in \
    "010_hero_sedan_front_three_quarter.png:before_sedan_front_three_quarter.png" \
    "012_sedan_side_silhouette.png:before_sedan_side.png" \
    "011_sedan_rear_three_quarter.png:before_sedan_rear_three_quarter.png" \
    "050_suv_hero_front_three_quarter.png:before_suv_front_three_quarter.png" \
    "053_sportscoupe_side.png:before_sportscoupe_side.png"; do
    src="${pair%%:*}"; dst="${pair#*:}"
    cp "$P13_CAPTURES/$src" "$BEFORE/$dst"
    python3 - "$BEFORE/$dst" "$dst" "$src" "$BEFORE/manifest.tsv" <<'PY'
import hashlib, os, struct, sys
path, name, source, tsv = sys.argv[1:5]
data = open(path, 'rb').read()
w, h = struct.unpack('>II', data[16:24])
with open(tsv, 'a', encoding='utf-8') as f:
    f.write(f"{name}\tlogs/vehicle-lab-phase13/captures/maximum/{source}\t{w}\t{h}\t{len(data)}\t{hashlib.sha256(data).hexdigest()}\t{path}\n")
PY
  done
fi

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

if [[ -S /tmp/.X11-unix/X93 && -f /tmp/opencode/t02-xauth ]]; then
    export DISPLAY=:93
    export XAUTHORITY=/tmp/opencode/t02-xauth
    unset WAYLAND_DISPLAY
fi

cd "$ROOT/bin"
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

# Wait for initial configure + stamp + raymarch publication.
for _ in $(seq 1 900); do
    if grep -q "\[VehicleLab\] stamped" "$SERVER_LOG" 2>/dev/null; then break; fi
    if ! kill -0 "$SERVER_PID" 2>/dev/null; then
        echo "Vehicle Lab server exited before initial stamp" >&2
        tail -80 "$SERVER_LOG" >&2
        exit 1
    fi
    sleep 2
done
grep -q "\[VehicleLab\] stamped" "$SERVER_LOG" || { echo "initial stamp timeout" >&2; tail -80 "$SERVER_LOG" >&2; exit 1; }
stamp_line=$(grep -n "\[VehicleLab\] stamped" "$SERVER_LOG" | tail -1 | cut -d: -f1)
for _ in $(seq 1 900); do
    if tail -n +"$stamp_line" "$SERVER_LOG" | grep -q "\[raymarch\] published revision"; then break; fi
    sleep 1
done
tail -n +"$stamp_line" "$SERVER_LOG" | grep -q "\[raymarch\] published revision" || {
    echo "initial raymarch publication timeout" >&2; tail -80 "$SERVER_LOG" >&2; exit 1; }
sleep 2

send_scenario() {
    local spec="$1"
    local json
    json=$(python3 - "$spec" <<'PY'
import json, sys
print(json.dumps({"cmd": "vehicle.scenario", "scenario": sys.argv[1]}))
PY
)
    local before
    before=$(wc -l < "$SERVER_LOG")
    python3 "$ROOT/scripts/agent_client.py" --url "$URL" cmd "$json" \
        > "$OUT/scenario_${CURRENT_STATE}.json"
    if grep -qi '"ok": false' "$OUT/scenario_${CURRENT_STATE}.json"; then
        echo "scenario failed: $CURRENT_STATE: $spec" >&2
        cat "$OUT/scenario_${CURRENT_STATE}.json" >&2
        exit 1
    fi
    # Wait for either material-only or a new stamped revision + publication.
    local geometry=0
    if [[ "$spec" =~ (reset|vehicle=|instance=|placement=|creator=|creatorparam|creatorparams|creatorreset|undo|redo|part=|inspection=|panel=|wheel=|steer=) ]]; then
        geometry=1
    fi
    local deadline=$((SECONDS + 900))
    if [[ "$geometry" == "1" ]]; then
        local saw_change=0
        while (( SECONDS < deadline )); do
            local chunk
            chunk=$(tail -n +$((before + 1)) "$SERVER_LOG")
            if echo "$chunk" | grep -q "\[VehicleLab\] materials updated"; then
                sleep 1; return 0
            fi
            if echo "$chunk" | grep -q "\[VehicleLab\] stamped"; then
                saw_change=1; break
            fi
            if ! kill -0 "$SERVER_PID" 2>/dev/null; then
                echo "server exited during scenario $CURRENT_STATE" >&2; exit 1
            fi
            sleep 1
        done
        if [[ "$saw_change" == "1" ]]; then
            # Wait for any additional coalesced stamps to settle and the final
            # raymarch revision to publish.
            local quiet=0
            while (( SECONDS < deadline )); do
                local sl
                sl=$(grep -n "\[VehicleLab\] stamped" "$SERVER_LOG" | tail -1 | cut -d: -f1)
                if tail -n +"$sl" "$SERVER_LOG" | grep -q "\[raymarch\] published revision"; then
                    sleep 3
                    local last
                    last=$(grep -n "\[VehicleLab\] stamped" "$SERVER_LOG" | tail -1 | cut -d: -f1)
                    if [[ "$last" == "$sl" ]]; then sleep 1; return 0; fi
                fi
                if ! kill -0 "$SERVER_PID" 2>/dev/null; then
                    echo "server exited while publishing $CURRENT_STATE" >&2; exit 1
                fi
                sleep 1
            done
            echo "stamp/raymarch wait timeout for $CURRENT_STATE" >&2
            tail -80 "$SERVER_LOG" >&2
            exit 1
        fi
        # Some reset/vehicle combinations are material-only (same definition).
        return 0
    else
        sleep 2
    fi
}

record_png() {
    local file="$1" name="$2" camera="$3"
    python3 - "$file" "$name" "$CURRENT_STATE" "$camera" \
        "$OUT/manifest.tsv" "$OUT/manifest.json" <<'PY'
import hashlib, json, os, struct, sys, time
path, name, state_id, camera, tsv, manifest_path = sys.argv[1:7]
data = open(path, 'rb').read()
assert data[:8] == b'\x89PNG\r\n\x1a\n', path
w, h = struct.unpack('>II', data[16:24])
sha = hashlib.sha256(data).hexdigest()
with open(tsv, 'a', encoding='utf-8') as f:
    f.write(f"{name}\t{state_id}\t0\t{camera}\t{w}\t{h}\t{len(data)}\t{sha}\t{path}\n")
manifest = {"views": []}
if os.path.exists(manifest_path):
    try: manifest = json.load(open(manifest_path, encoding='utf-8'))
    except Exception: manifest = {"views": []}
manifest.setdefault("views", []).append({
    "name": name, "state": state_id, "camera": camera,
    "width": w, "height": h, "bytes": len(data), "sha256": sha,
    "file": path, "captured_utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
})
json.dump(manifest, open(manifest_path, "w", encoding="utf-8"), indent=2)
PY
}

capture_pose() {
    local name="$1" pos="$2" target="$3" fov="$4"
    local file="$OUT/${name}.png"
    local url="$URL/render?format=png&width=1280&height=720&ui=0&pos=${pos}&target=${target}&fov=${fov}"
    rm -f "$file"
    if ! curl -fsS --max-time 420 "$url" -o "$file"; then
        echo "capture failed: $name" >&2
        exit 1
    fi
    record_png "$file" "$name" "pos=${pos} target=${target} fov=${fov}"
}

cat_json() {
python3 - "$ROOT/assets/models/vehicles/builtin/$1.vkvehicle" <<'PY'
import json, math, sys
d = json.load(open(sys.argv[1]))
C = d["configuration"]["dimensions"]
L = float(C["length"]); W = float(C["width"]); H = float(C["height"])
ty = H * 0.40
# Automotive studio cameras: low eye height keeps silhouette/wheel arches
# readable; side fills ~85% of frame, 3/4 uses 0.72L lateral / 0.98L front.
print(f"side={L*1.12:.2f},{H*0.72:.2f},0.00")
print(f"front=0.00,{H*0.72:.2f},{L*0.94:.2f}")
print(f"rear=0.00,{H*0.72:.2f},{-L*0.94:.2f}")
print(f"front34={L*0.72:.2f},{H*0.95:.2f},{L*0.98:.2f}")
print(f"rear34={L*0.72:.2f},{H*0.95:.2f},{-L*0.98:.2f}")
print(f"target=0,{ty:.2f},0")
PY
}

capture_category() {
    local key="$1" vid="$2"
    CURRENT_STATE="$key"
    send_scenario "reset;vehicle=$vid;inspection=CompleteVehicle"
    local line
    while IFS= read -r line; do
        [[ -z "$line" ]] && continue
        local k="${line%%=*}" v="${line#*=}"
        if [[ "$k" == "target" ]]; then TARGET="$v"; fi
        if [[ "$k" == "side" ]]; then SIDE="$v"; fi
        if [[ "$k" == "front" ]]; then FRONT="$v"; fi
        if [[ "$k" == "rear" ]]; then REAR="$v"; fi
        if [[ "$k" == "front34" ]]; then FRONT34="$v"; fi
        if [[ "$k" == "rear34" ]]; then REAR34="$v"; fi
    done < <(cat_json "$(echo "${vid#vehicle.}" | tr '.' '-')")
    local fov=36
    capture_pose "${key}_01_front" "$FRONT" "$TARGET" 34
    capture_pose "${key}_02_rear" "$REAR" "$TARGET" $fov
    capture_pose "${key}_03_side" "$SIDE" "$TARGET" $fov
    capture_pose "${key}_04_front_three_quarter" "$FRONT34" "$TARGET" $fov
    capture_pose "${key}_05_rear_three_quarter" "$REAR34" "$TARGET" $fov
}

# Genuine Maximum captures for all seven categories.
capture_category "hatchback" "vehicle.hatchback.standard"
capture_category "sedan" "vehicle.sedan.standard"
capture_category "sportscoupe" "vehicle.sportscoupe.standard"
capture_category "stationwagon" "vehicle.stationwagon.standard"
capture_category "suv" "vehicle.suv.standard"
capture_category "pickup" "vehicle.pickup.standard"
capture_category "supercar" "vehicle.supercar.standard"

# Creator category-specific parameter configurations (same camera, sedan base).
CURRENT_STATE="creator_sporty_setup"
send_scenario "reset;vehicle=vehicle.sedan.standard;creator=vehicle.sedan.standard"
CURRENT_STATE="creator_sporty"
send_scenario "creatorparams=wheelbase:2.85,frontOverhang:0.90,rearOverhang:0.92,width:1.90,height:1.36,hoodLength:1.46,cabinPosition:-0.14,roofCurvature:0.055,frontSlope:44,rearSlope:39,fenderShape:0.95,rearBodyArchitecture:0.28,wheelDiameter:0.76,tireWidth:0.26"
capture_pose "creator_sporty_front_three_quarter" "3.4,1.35,4.7" "0,0.55,0" 36
capture_pose "creator_sporty_side" "5.2,1.05,0" "0,0.56,0" 36
CURRENT_STATE="creator_executive_setup"
send_scenario "reset;vehicle=vehicle.sedan.standard;creator=vehicle.sedan.standard"
CURRENT_STATE="creator_executive"
send_scenario "creatorparams=wheelbase:2.95,frontOverhang:0.92,rearOverhang:0.98,width:1.84,height:1.54,hoodLength:1.24,cabinPosition:0.12,roofCurvature:0.065,frontSlope:36,rearSlope:31,fenderShape:0.30,rearBodyArchitecture:0.90,wheelDiameter:0.64,tireWidth:0.225"
capture_pose "creator_executive_front_three_quarter" "3.6,1.45,5.0" "0,0.62,0" 36
capture_pose "creator_executive_side" "5.6,1.15,0" "0,0.64,0" 36

# Lineup of all seven categories together (single row on the studio floor).
CURRENT_STATE="lineup"
send_scenario "resetdef;reset;vehicle=vehicle.sedan.standard;placement=-4.5,0,0,0;instance=vehicle.hatchback.standard@-6.75,0,0,0;instance=vehicle.sportscoupe.standard@-2.25,0,0,0;instance=vehicle.stationwagon.standard@0,0,0,0;instance=vehicle.suv.standard@2.25,0,0,0;instance=vehicle.pickup.standard@4.5,0,0,0;instance=vehicle.supercar.standard@6.75,0,0,0;inspection=CompleteVehicle"
capture_pose "lineup_all_categories" "0.0,5.2,12.5" "0.0,0.78,0.0" 50
capture_pose "lineup_all_categories_rear" "0.0,5.2,-12.5" "0.0,0.78,0.0" 50

# Validation scan and metadata.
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
device_lines = [l.strip() for l in log_text.splitlines()
                if any(k in l for k in ("Physical device", "GPU", "Vulkan", "RADV", "driver", "Driver", "validation", "Validation"))]
stamp_lines = [l.strip() for l in log_text.splitlines()
               if "[VehicleLab]" in l or "[raymarch] published" in l]
manifest["metadata"] = {
    "task": "vehicle-lab-phase14",
    "captured_utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
    "git_commit": git("rev-parse", "HEAD"),
    "git_branch": git("rev-parse", "--abbrev-ref", "HEAD"),
    "build_timestamp": open(os.path.join(root, "bin", "build_timestamp.txt")).read().strip()
        if os.path.exists(os.path.join(root, "bin", "build_timestamp.txt")) else "",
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
    "compatibility_path": "RADV Maximum flat-procedural solid-shade compatibility (VULKAN_DISABLE_PROCEDURAL_SHADING=1, VULKAN_DISPLACEMENT=0); Maximum quality shadows/reflections/GI/transparent SDF continuation active; full live procedural compile remains blocked on RADV Mesa 25.2.8 as documented in Phase 13",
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

echo "Captured $(($(wc -l < "$OUT/manifest.tsv") - 1)) Phase 14 Maximum screenshots under $OUT"
