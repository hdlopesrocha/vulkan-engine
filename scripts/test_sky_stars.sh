#!/usr/bin/env bash
# Night-sky star field regression test.
#
# Guards the bug fixed in this change: both sky shaders used to derive the star
# mask from a position that was not the view direction (the far-plane world
# position in SkyRenderer.frag, sin(dir.xz) in the equirect probe). The star
# pattern was therefore screen/world pinned: rotating the camera re-rolled every
# pixel (shimmer) and grazing rays at the horizon stretched it into long streaks,
# while the equirect pattern collapsed toward the poles.
#
# The field is now a lattice in direction space (includes/weather/Stars.glsl), so a
# correct frame has:
#   * a stable star COUNT across camera yaws (uniform density on the sphere),
#   * short horizontal runs (round dots, nothing smeared),
#   * a plausible lit fraction of the frame at night,
#   * no validation errors.
#
# This exercises the PROCEDURAL fallback (VULKAN_SKY_MAP=0). The real all-sky
# photograph and the moon have their own test: scripts/test_sky_celestial.sh.
#
# Usage: scripts/test_sky_stars.sh
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="logs/stars"
mkdir -p "$OUT"
FRAMES="${VULKAN_TEST_FRAMES:-3}"
BIN="./bin/app"

if [ ! -x "$BIN" ]; then
    echo "FAIL: $BIN missing — run 'make -j8 debug' first" >&2
    exit 1
fi

if ! make shaders > /tmp/stars-shaders.log 2>&1; then
    echo "FAIL: shader compilation failed" >&2
    tail -20 /tmp/stars-shaders.log >&2
    exit 1
fi
echo "ok: shaders compiled"

# VULKAN_SUN is Light::setFromSpherical(azimuth, elevation) of the light
# DIRECTION, so elevation +25 puts the sun 25 degrees BELOW the horizon.
capture() {
    local yaw="$1"
    local name="night_yaw${yaw}"
    (
        cd bin
        rm -f screenshot.png
        env VULKAN_HIDE_UI=1 VULKAN_REMOTE=off VULKAN_GENERATE_SCENE=test \
            VULKAN_TEST_SCENE_CLEAN=1 VULKAN_NO_TREES=1 \
            VULKAN_SKY_MAP=0 VULKAN_ATMOSPHERE=1 \
            VULKAN_SUN=210,25 VULKAN_CAMERA="-800,320,0,${yaw},30,0" \
            VULKAN_BENCH_EXIT_AFTER="${FRAMES}" \
            timeout 600 ./app > "../${OUT}/${name}.log" 2>&1
    ) || { echo "FAIL: ${name} exited non-zero" >&2; exit 1; }

    if grep -nE 'Validation Error|VUID-|DEVICE_LOST' "${OUT}/${name}.log" >/dev/null; then
        echo "FAIL: validation error / device loss in ${name}" >&2
        grep -nE 'Validation Error|VUID-|DEVICE_LOST' "${OUT}/${name}.log" | head >&2
        exit 1
    fi
    cp bin/screenshot.png "${OUT}/${name}.png"
    echo "ok: ${name}"
}

capture 0
capture 20

stats() { python3 scripts/png_stars.py "$1"; }

read -r S0_LIT S0_PCT S0_RUN <<< "$(stats "${OUT}/night_yaw0.png" | sed 's/[a-z]*=//g')"
read -r S1_LIT S1_PCT S1_RUN <<< "$(stats "${OUT}/night_yaw20.png" | sed 's/[a-z]*=//g')"
echo "yaw0: lit=${S0_LIT} pct=${S0_PCT} maxrun=${S0_RUN}"
echo "yaw20: lit=${S1_LIT} pct=${S1_PCT} maxrun=${S1_RUN}"

# 1. The night sky must actually contain stars (not an empty black frame).
if ! awk -v p="$S0_PCT" 'BEGIN{exit !(p > 0.02 && p < 1.0)}'; then
    echo "FAIL: star coverage ${S0_PCT}% outside the expected 0.02..1.0% band" >&2
    exit 1
fi

# 2. No streaks: a round dot spans a few pixels. The old position-hash bug
#    produced runs of tens to hundreds of pixels at grazing angles.
if ! [ "${S0_RUN}" -le 8 ] || ! [ "${S1_RUN}" -le 8 ]; then
    echo "FAIL: horizontal run of lit pixels ${S0_RUN}/${S1_RUN}px > 8 (streaking)" >&2
    exit 1
fi

# 3. Density is uniform on the sphere, so a 20 degree yaw must not change the
#    star count much. A screen-pinned pattern changes it arbitrarily.
if ! awk -v a="$S0_LIT" -v b="$S1_LIT" \
    'BEGIN{m=(a<b?b:a); n=(a<b?a:b); exit !(n > 0.75*m)}'; then
    echo "FAIL: star count unstable across yaw (${S0_LIT} vs ${S1_LIT})" >&2
    exit 1
fi
echo "ok: star field is direction-anchored, round and yaw-stable"

echo
echo "Star field test passed. Captures: ${OUT}/"
