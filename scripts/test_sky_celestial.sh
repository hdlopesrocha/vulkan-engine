#!/usr/bin/env bash
# Real night sky (equirectangular Milky Way photograph) + moon regression test.
#
# Guards the celestial-sphere feature:
#   * the all-sky photo (assets/textures/sky/milkyway.jpg) is loaded and sampled in
#     direction space — a night frame must show far more lit pixels than the
#     procedural fallback, and a missing asset must not break the binding,
#   * the moon is visible in DAYLIGHT (a bright disc against the blue sky),
#   * the moon is neutral white high above the horizon but strongly reddened
#     and dimmed when it sits at 2°, which is the atmospheric-colour contract.
#
# Usage: scripts/test_sky_celestial.sh
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="logs/celestial"
mkdir -p "$OUT"
FRAMES="${VULKAN_TEST_FRAMES:-3}"
BIN="./bin/app"

fail() {
    echo "FAIL: $*" >&2
    exit 1
}

if [ ! -x "$BIN" ]; then
    fail "$BIN missing — run 'make -j8 debug' first"
fi

if ! make shaders > /tmp/celestial-shaders.log 2>&1; then
    fail "shader compilation failed (see /tmp/celestial-shaders.log)"
fi
echo "ok: shaders compiled"

# Self-contained headless capture: local TestScene (no remote server needed),
# no src/world/vegetation/clouds/droplets, atmosphere on so the moon colour path is live.
capture() {
    local name="$1"
    shift
    (
        cd bin
        rm -f screenshot.png
        env VULKAN_HIDE_UI=1 VULKAN_REMOTE=off VULKAN_GENERATE_SCENE=test \
            VULKAN_TEST_SCENE_CLEAN=1 VULKAN_NO_TREES=1 VULKAN_ATMOSPHERE=1 \
            VULKAN_BENCH_EXIT_AFTER="${FRAMES}" \
            "$@" timeout 600 ./app > "../${OUT}/${name}.log" 2>&1
    ) || fail "${name} exited non-zero"

    if grep -nE 'Validation Error|VUID-|DEVICE_LOST' "${OUT}/${name}.log" >/dev/null; then
        grep -nE 'Validation Error|VUID-|DEVICE_LOST' "${OUT}/${name}.log" | head >&2
        fail "validation error / device loss in ${name}"
    fi
    cp bin/screenshot.png "${OUT}/${name}.png"
    echo "ok: ${name}"
}

# Direction convention: camera forward at yaw=azimuth+180, pitch=elevation, so
# a moon authored at (135°, 22°) is centred by yaw=315°, pitch=22°.
NIGHT_SUN="VULKAN_SUN=210,25"
NIGHT_SKY_CAMERA="VULKAN_CAMERA=-800,320,0,0,30,0"

# Disable the Moon for the star-map A/B so the new Moonlight/halo/lunar
# scattering does not add background luminance to either side; this isolates
# the Milky Way photograph versus the procedural star fallback.
capture night_map   $NIGHT_SUN $NIGHT_SKY_CAMERA VULKAN_MOON_OFF=1
capture night_proc  $NIGHT_SUN $NIGHT_SKY_CAMERA VULKAN_SKY_MAP=0 VULKAN_MOON_OFF=1
capture day_moon    VULKAN_MOON=135,22 VULKAN_CAMERA=-800,320,0,315,22,0
capture day_nomoon  VULKAN_MOON=135,22 VULKAN_MOON_OFF=1 VULKAN_CAMERA=-800,320,0,315,22,0
capture night_moon_high $NIGHT_SUN VULKAN_MOON=135,22 VULKAN_CAMERA=-800,320,0,315,22,0
capture night_moon_low  $NIGHT_SUN VULKAN_MOON=135,2  VULKAN_CAMERA=-800,320,0,315,2,0
# Moon-off baselines at the same camera: the night dome is now visible, so
# the moon colour must be measured on the moon-minus-sky difference instead
# of the blended pixel.
capture night_nomoon_high $NIGHT_SUN VULKAN_MOON=135,22 VULKAN_MOON_OFF=1 VULKAN_CAMERA=-800,320,0,315,22,0
capture night_nomoon_low  $NIGHT_SUN VULKAN_MOON=135,2  VULKAN_MOON_OFF=1 VULKAN_CAMERA=-800,320,0,315,2,0

# 1. The real all-sky photograph must actually be the source of the night sky.
if ! grep -q 'star map 6000x3000' "${OUT}/night_map.log"; then
    fail "assets/textures/sky/milkyway.jpg was not loaded (see ${OUT}/night_map.log)"
fi

# 1b. The isolated TestScene must not adopt the app-global forest: its nine
# tree roots turn the 2-root/~900-node table into 11 roots/~220k nodes and can
# trip the GPU watchdog (logs after the forest publishes take tens of seconds).
if ! grep -q 'SDF raymarch table: .* across 2 terrain layer' "${OUT}/night_map.log"; then
    fail "TestScene built more than its 2 terrain layers (global forest adopted)"
fi

stats_lit() {
    python3 scripts/png_celestial.py stats "$1" | tr ' ' '\n' | awk -F= '$1=="lit"{print $2}'
}
stats_pct() {
    python3 scripts/png_celestial.py stats "$1" | tr ' ' '\n' | awk -F= '$1=="pct"{print $2}'
}
moon_field() {
    python3 scripts/png_celestial.py moon "$1" 40 | tr ' ' '\n' | awk -F= -v k="$2" '$1==k{print $2}'
}
moon_diff_field() {
    python3 scripts/png_celestial.py diff "$1" "$2" 40 | tr ' ' '\n' | awk -F= -v k="$3" '$1==k{print $2}'
}

MAP_LIT=$(stats_lit "${OUT}/night_map.png")
PROC_LIT=$(stats_lit "${OUT}/night_proc.png")
MAP_PCT=$(stats_pct "${OUT}/night_map.png")
echo "night map:  lit=${MAP_LIT} pct=${MAP_PCT}%"
echo "night proc: lit=${PROC_LIT}"

awk -v p="${MAP_PCT}" 'BEGIN{exit !(p > 0.5)}' \
    || fail "Milky Way capture covers only ${MAP_PCT}% of the frame (expected > 0.5%)"
awk -v a="${MAP_LIT}" -v b="${PROC_LIT}" 'BEGIN{exit !(a > 3 * b)}' \
    || fail "star-map frame has ${MAP_LIT} lit px vs ${PROC_LIT} procedural — photo not active"

# 2. The moon must be visible in the daytime sky.
DAY_PEAK=$(moon_field "${OUT}/day_moon.png" peak)
NOMOON_PEAK=$(moon_field "${OUT}/day_nomoon.png" peak)
DAY_R=$(moon_field "${OUT}/day_moon.png" peakR)
DAY_G=$(moon_field "${OUT}/day_moon.png" peakG)
DAY_B=$(moon_field "${OUT}/day_moon.png" peakB)
echo "day moon: peak=${DAY_PEAK} (no moon ${NOMOON_PEAK}) rgb=${DAY_R},${DAY_G},${DAY_B}"

awk -v a="${DAY_PEAK}" -v b="${NOMOON_PEAK}" 'BEGIN{exit !(a > b * 1.15 && a > 190)}' \
    || fail "day moon not visible (peak ${DAY_PEAK} vs sky ${NOMOON_PEAK})"
awk -v r="${DAY_R}" -v g="${DAY_G}" -v b="${DAY_B}" \
    'BEGIN{exit !(r/g > 0.85 && r/g < 1.2 && b/g > 0.85 && b/g < 1.3)}' \
    || fail "day moon colour is not neutral (rgb ${DAY_R},${DAY_G},${DAY_B})"

# 3. Atmospheric colour: overhead the moon is only slightly warm; at 2° the
#    blue channel is almost completely extinguished and the disc is dimmer.
HIGH_PEAK=$(moon_diff_field "${OUT}/night_moon_high.png" "${OUT}/night_nomoon_high.png" peak)
HIGH_R=$(moon_diff_field "${OUT}/night_moon_high.png" "${OUT}/night_nomoon_high.png" peakR)
HIGH_B=$(moon_diff_field "${OUT}/night_moon_high.png" "${OUT}/night_nomoon_high.png" peakB)
LOW_PEAK=$(moon_diff_field "${OUT}/night_moon_low.png" "${OUT}/night_nomoon_low.png" peak)
LOW_R=$(moon_diff_field "${OUT}/night_moon_low.png" "${OUT}/night_nomoon_low.png" peakR)
LOW_B=$(moon_diff_field "${OUT}/night_moon_low.png" "${OUT}/night_nomoon_low.png" peakB)
HIGH_RB=$(awk -v r="${HIGH_R}" -v b="${HIGH_B}" 'BEGIN{print r/(b<1?1:b)}')
LOW_RB=$(awk -v r="${LOW_R}" -v b="${LOW_B}" 'BEGIN{print r/(b<1?1:b)}')
echo "moon 22°: peak=${HIGH_PEAK} r/b=${HIGH_RB}"
echo "moon  2°: peak=${LOW_PEAK} r/b=${LOW_RB}"

awk -v x="${HIGH_RB}" 'BEGIN{exit !(x > 1.05 && x < 2.0)}' \
    || fail "high moon is not mildly warm (r/b ${HIGH_RB})"
awk -v x="${LOW_RB}" 'BEGIN{exit !(x > 2.5)}' \
    || fail "horizon moon is not reddened (r/b ${LOW_RB})"
awk -v lo="${LOW_RB}" -v hi="${HIGH_RB}" 'BEGIN{exit !(lo > hi * 1.5)}' \
    || fail "horizon reddening is not stronger than at elevation (${LOW_RB} vs ${HIGH_RB})"
awk -v lo="${LOW_PEAK}" -v hi="${HIGH_PEAK}" 'BEGIN{exit !(lo < hi * 0.7)}' \
    || fail "horizon moon is not dimmed (${LOW_PEAK} vs ${HIGH_PEAK})"

echo
echo "Celestial sky test passed. Captures: ${OUT}/"
