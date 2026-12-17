#!/usr/bin/env bash
# Switchable aurora pattern regression test.
#
# Captures the night TestScene with aurora off and each selectable AuroraType
# (IFS Fractal, Ridged Noise, Plasma Curtain, Plasma Vortex, Vertical
# Volumetric). Guards that:
#   * an enabled aurora actually renders at night (A/B differs from off),
#   * every selected type produces its own visible pattern (pairwise A/B),
#   * VULKAN_AURORA_TYPE reaches the live block and logs the selected type,
#   * all captures are validation-clean.
#
# Isolated CWD avoids racing another app instance's screenshot.png and
# pipeline_cache.bin; the app's fixed /tmp single-instance lock still
# serializes concurrent runs.
#
# Usage: scripts/test_sky_aurora.sh
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="logs/aurora"
mkdir -p "$OUT"
OUT_ABS="$(realpath "$OUT")"
FRAMES="${VULKAN_TEST_FRAMES:-3}"
BIN="./bin/app"

fail() {
    echo "FAIL: $*" >&2
    exit 1
}

if [ ! -x "$BIN" ]; then
    fail "$BIN missing - run 'make -j8 debug' first"
fi
if ! make shaders > /tmp/aurora-shaders.log 2>&1; then
    fail "shader compilation failed (see /tmp/aurora-shaders.log)"
fi
echo "ok: shaders compiled"
APP_ABS="$(realpath "$BIN")"

RUN_CWD="/tmp/opencode/vulkan-aurora-test-cwd"
rm -rf "$RUN_CWD"
mkdir -p "$RUN_CWD"
for entry in bin/*; do
    name="$(basename "$entry")"
    case "$name" in
        screenshot.png|pipeline_cache.bin) continue ;;
    esac
    ln -sfn "$(realpath "$entry")" "${RUN_CWD}/${name}"
done
if [ -f bin/pipeline_cache.bin ]; then
    cp -f bin/pipeline_cache.bin "${RUN_CWD}/pipeline_cache.bin"
fi
XDG_DIR="${RUN_CWD}/xdg-runtime"
mkdir -p "$XDG_DIR"
chmod 700 "$XDG_DIR"

# Shared night-sky capture settings: test scene, clean sky-only frame,
# deterministic frozen clock, fixed camera framing the aurora band.
capture() {
    local name="$1"
    local expected_type="$2"
    shift 2
    local log="${OUT_ABS}/${name}.log"
    (
        cd "$RUN_CWD"
        rm -f screenshot.png
        env VULKAN_HIDE_UI=1 VULKAN_HIDE_WINDOW=1 VULKAN_REMOTE=off \
            VULKAN_GENERATE_SCENE=test VULKAN_TEST_SCENE_CLEAN=1 \
            VULKAN_NO_TREES=1 VULKAN_ATMOSPHERE=1 VULKAN_CLOUDS=0 \
            VULKAN_CLOUD_TIME=0 VULKAN_SKY_MAP=0 VULKAN_MOON_OFF=1 \
            VULKAN_SUN=210,25 VULKAN_CAMERA="-800,320,0,0,30,0" \
            VULKAN_SEASON=winter VULKAN_TIME=night \
            VULKAN_BENCH_EXIT_AFTER="${FRAMES}" \
            XDG_RUNTIME_DIR="$XDG_DIR" \
            "$@" timeout 600 "$APP_ABS" > "$log" 2>&1
    ) || fail "${name} exited non-zero"

    if grep -nE 'Validation Error|VUID-|DEVICE_LOST|device lost' "$log" >/dev/null; then
        grep -nE 'Validation Error|VUID-|DEVICE_LOST|device lost' "$log" | head >&2
        fail "validation error / device loss in ${name}"
    fi
    if [ ! -s "${RUN_CWD}/screenshot.png" ]; then
        fail "${name} produced no screenshot"
    fi
    if [ -n "$expected_type" ] && ! grep -q "auroraType=${expected_type} " "$log"; then
        fail "${name}: log did not report auroraType=${expected_type}"
        grep -E '\[Weather\]' "$log" | tail -2 >&2 || true
    fi
    cp "${RUN_CWD}/screenshot.png" "${OUT}/${name}.png"
    echo "ok: ${name} (${expected_type:-off})"
}

capture off      "IFS Fractal" VULKAN_AURORA=0 VULKAN_AURORA_TYPE=ifs
capture ifs      "IFS Fractal" VULKAN_AURORA=1 VULKAN_AURORA_TYPE=ifs
capture ridged   "Ridged Noise" VULKAN_AURORA=1 VULKAN_AURORA_TYPE=ridged
capture plasma   "Plasma Curtain" VULKAN_AURORA=1 VULKAN_AURORA_TYPE=plasma
capture vortex   "Plasma Vortex" VULKAN_AURORA=1 VULKAN_AURORA_TYPE=vortex
capture vertical "Vertical Volumetric" VULKAN_AURORA=1 VULKAN_AURORA_TYPE=vertical

diff_stats() {
    python3 scripts/png_diff.py "$1" "$2" |
        sed -E 's/.*mean=([0-9.]+).*differing=([0-9.]+).*/\1 \2/'
}

check_diff() {
    local a="$1" b="$2" min_mean="$3" min_pct="$4" what="$5"
    local mean pct
    read -r mean pct < <(diff_stats "$a" "$b")
    echo "  ${what}: mean=${mean} differing=${pct}%"
    if ! awk -v d="$mean" -v p="$pct" -v dm="$min_mean" -v dp="$min_pct" \
        'BEGIN { exit !(d >= dm && p >= dp) }'; then
        fail "${what}: image difference too small (mean ${mean} < ${min_mean} or differing ${pct}% < ${min_pct}%)"
    fi
}

echo "A/B vs aurora off:"
for name in ifs ridged plasma vortex vertical; do
    check_diff "${OUT}/off.png" "${OUT}/${name}.png" 0.25 1.0 "${name} vs off"
done

echo "Pairwise type separation:"
check_diff "${OUT}/ifs.png" "${OUT}/ridged.png" 0.20 0.5 "ifs vs ridged"
check_diff "${OUT}/ridged.png" "${OUT}/plasma.png" 0.20 0.5 "ridged vs plasma"
check_diff "${OUT}/plasma.png" "${OUT}/vortex.png" 0.20 0.5 "plasma vs vortex"
check_diff "${OUT}/vortex.png" "${OUT}/vertical.png" 0.20 0.5 "vortex vs vertical"
check_diff "${OUT}/ifs.png" "${OUT}/vertical.png" 0.20 0.5 "ifs vs vertical"

echo "ok: aurora patterns render, switch and stay validation-clean (${OUT}/)"
