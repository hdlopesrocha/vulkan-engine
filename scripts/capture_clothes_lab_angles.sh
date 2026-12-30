#!/usr/bin/env bash
# Reproducible multi-angle Clothes Lab still capture from the real engine.
# Uses the agent server /render endpoint so the scene/pipeline is built once
# and multiple camera angles are rendered from the same live session.
# Output: logs/clothes-lab/screenshots/*.png + manifest.tsv.
set -euo pipefail
cd "$(dirname "$0")/.."
ROOT="$(pwd)"
OUT="$ROOT/logs/clothes-lab/screenshots"
PORT="${CLOTHES_CAPTURE_PORT:-8090}"
mkdir -p "$OUT"

if [[ "${1:-}" != "--locked" ]]; then
    flock -w 7200 /tmp/opencode/vulkan-build-gpu.lock bash "$0" --locked
    exit $?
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

cd "$ROOT/bin"
env VULKAN_HIDE_UI=1 VULKAN_GRAPHICS_QUALITY=maximum \
    VULKAN_DISABLE_PROCEDURAL_SHADING=1 VULKAN_NO_VIDEO=1 \
    "$ROOT/bin/server" --vulkan --port "$PORT" \
    --scene ../assets/scenes/clothes-lab-showcase.vkscene \
    > "$SERVER_LOG" 2>&1 &
SERVER_PID=$!

ready=0
for _ in $(seq 1 120); do
    if curl -fsS --max-time 3 "$URL/state" > "$OUT/state.json" 2>/dev/null; then
        ready=1
        break
    fi
    if ! kill -0 "$SERVER_PID" 2>/dev/null; then
        echo "agent server exited before ready; see $SERVER_LOG" >&2
        tail -40 "$SERVER_LOG" >&2
        exit 1
    fi
    sleep 2
done
if [[ "$ready" != "1" ]]; then
    echo "agent server did not become ready in 240 s; see $SERVER_LOG" >&2
    tail -40 "$SERVER_LOG" >&2
    exit 1
fi

printf 'name\tpos\ttarget\tfov\n' > "$OUT/manifest.tsv"
capture() {
    local name="$1"
    local pos="$2"
    local target="$3"
    local fov="$4"
    local file="$OUT/${name}.png"
    rm -f "$file"
    curl -fsS --max-time 300 \
        "$URL/render?format=png&pos=${pos}&target=${target}&fov=${fov}" \
        -o "$file"
    python3 - "$file" <<'PY'
import struct, sys
p = sys.argv[1]
with open(p, 'rb') as f:
    sig = f.read(24)
assert sig[:8] == b'\x89PNG\r\n\x1a\n', p
w, h = struct.unpack('>II', sig[16:24])
print(f'  {p}: {w}x{h}')
PY
    printf '%s\t%s\t%s\t%s\n' "$name" "$pos" "$target" "$fov" >> "$OUT/manifest.tsv"
}

echo "Rendering Clothes Lab angles from $URL"
capture "01_front"              "0,1.38,3.4"        "0,1.0,0"  42
capture "02_front_three_quarter" "2.15,1.38,2.68"    "0,1.0,0"  42
capture "03_right_side"         "3.4,1.38,0"        "0,1.0,0"  42
capture "04_back_three_quarter"  "2.4,1.38,-2.4"     "0,1.0,0"  42
capture "05_back"               "0,1.38,-3.4"       "0,1.0,0"  42
capture "06_left_side"          "-3.4,1.38,0"       "0,1.0,0"  42
capture "07_torso_closeup"      "0.95,1.42,1.35"    "0,1.12,0" 38
capture "08_footwear_closeup"   "0.85,0.62,1.15"    "0,0.24,0" 38

if grep -nE "Validation Error|VUID-|VK_ERROR_DEVICE_LOST|device lost" "$SERVER_LOG" >/dev/null; then
    echo "Validation error in $SERVER_LOG" >&2
    grep -nE "Validation Error|VUID-|VK_ERROR_DEVICE_LOST|device lost" "$SERVER_LOG" | head -20 >&2
    exit 1
fi
echo "Captured $(($(wc -l < "$OUT/manifest.tsv") - 1)) Clothes Lab screenshots under $OUT"
