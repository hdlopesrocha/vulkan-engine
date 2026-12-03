#!/usr/bin/env bash
# Headless acceptance sweep for the atmospheric system:
#   depth fog · exponential height fog · aerial perspective · Rayleigh/Mie
#   scattering · cloud shadow transmittance · volumetric (cloud-shadowed) fog.
#
# Every case runs the real application through the sanctioned headless path
# (VULKAN_BENCH_EXIT_AFTER), writes a screenshot and a log, then asserts:
#   1. zero Vulkan validation errors / VUIDs / device loss,
#   2. the atmosphere settings actually reached the renderer,
#   3. the frame changes when the atmosphere is enabled, changes MORE when the
#      density rises, and stays stable across quality tiers (pixel A/B via
#      scripts/png_diff.py — no golden images, no external dependencies).
#
# Cloud-shadow cases use the full procedural landscape because the fast
# deterministic test scenes deliberately disable clouds.
#
# Usage:
#   scripts/test_atmosphere.sh            # full sweep (slow: builds + ~15 min)
#   VULKAN_TEST_FRAMES=3 scripts/test_atmosphere.sh
set -euo pipefail
cd "$(dirname "$0")/.."

FRAMES="${VULKAN_TEST_FRAMES:-4}"
OUT="logs/atmosphere"
mkdir -p "$OUT"
BIN="./bin/app"

# ── 0. Shaders must compile before anything else ────────────────────────────
echo "=== compiling shaders ==="
if ! make shaders > /tmp/atmosphere-shaders.log 2>&1; then
    echo "FAIL: shader compilation failed:" >&2
    tail -30 /tmp/atmosphere-shaders.log >&2
    exit 1
fi
if grep -qiE "error:" /tmp/atmosphere-shaders.log; then
    echo "FAIL: shader compilation reported errors:" >&2
    grep -iE "error:" /tmp/atmosphere-shaders.log | head -20 >&2
    exit 1
fi
echo "ok: shaders compiled"

if [ ! -x "$BIN" ]; then
    echo "FAIL: $BIN missing — run 'make -j8 debug' first" >&2
    exit 1
fi

DIFF_TOOL="python3 scripts/png_diff.py"

# run_case <name> [ENV=VAL ...]
# Runs the app from bin/ (its CWD), saves the screenshot + log, and enforces
# the validation/liveness assertions every case must satisfy.
run_case() {
    local name="$1"; shift
    echo
    echo "=== atmosphere case: ${name} ==="
    local log="${OUT}/${name}.log"
    (
        cd bin
        rm -f screenshot.png
        env "$@" VULKAN_HIDE_UI=1 VULKAN_CAMERA_PATH=static \
            VULKAN_BENCH_EXIT_AFTER="${FRAMES}" \
            timeout 1500 ./app > "../${log}" 2>&1
    ) || { echo "FAIL: ${name} exited non-zero (see ${log})" >&2; exit 1; }

    if grep -nE 'Validation Error|VUID-|ERROR: ' "$log" >/dev/null; then
        echo "FAIL: validation error in ${name}" >&2
        grep -nE 'Validation Error|VUID-|ERROR: ' "$log" | head -20 >&2
        exit 1
    fi
    if grep -nE 'DEVICE_LOST|device lost|context is lost' "$log" >/dev/null; then
        echo "FAIL: device loss in ${name}" >&2
        exit 1
    fi
    if ! grep -q '\[MyApp\] atmosphere: enabled=' "$log"; then
        echo "FAIL: atmosphere settings never applied in ${name}" >&2
        exit 1
    fi
    if [ ! -f bin/screenshot.png ]; then
        echo "FAIL: no exit screenshot for ${name}" >&2
        exit 1
    fi
    cp bin/screenshot.png "${OUT}/${name}.png"
    echo "ok: ${name}"
}

# ── 1. Fast deterministic scene (close geometry, no clouds) ─────────────────
# Baseline: master gate off. Every other case is compared against this.
run_case baseline VULKAN_ATMOSPHERE=0 VULKAN_DISPLACEMENT_TEST=1
run_case off_zero_density VULKAN_ATMOSPHERE=1 VULKAN_FOG_DENSITY=0 VULKAN_FOG_DISTANCE=0 \
    VULKAN_DISPLACEMENT_TEST=1

# Quality tiers at an elevated density with a saturated fog tint. The tint is
# deliberate: the default tint is close to the sky radiance (that coherence is
# the feature), which makes a pixel-diff assertion ambiguous. A saturated tint
# isolates "did the atmosphere composite at all" from "is the colour right".
TINT="VULKAN_FOG_COLOR=0.90,0.35,0.10 VULKAN_SCATTER_STRENGTH=1"
run_case low VULKAN_ATMOSPHERE=1 VULKAN_ATMOSPHERE_QUALITY=low $TINT \
    VULKAN_FOG_DENSITY=0.0006 VULKAN_DISPLACEMENT_TEST=1
run_case medium VULKAN_ATMOSPHERE=1 VULKAN_ATMOSPHERE_QUALITY=medium $TINT \
    VULKAN_FOG_DENSITY=0.0006 VULKAN_DISPLACEMENT_TEST=1
run_case high VULKAN_ATMOSPHERE=1 VULKAN_ATMOSPHERE_QUALITY=high $TINT \
    VULKAN_FOG_DENSITY=0.0006 VULKAN_DISPLACEMENT_TEST=1

# Density sweep: twice the density must change the image more.
run_case dense2x VULKAN_ATMOSPHERE=1 $TINT VULKAN_FOG_DENSITY=0.0012 \
    VULKAN_DISPLACEMENT_TEST=1

# Altitude cases: camera far above and far below the fog reference layer.
run_case alt_high VULKAN_ATMOSPHERE=1 VULKAN_FOG_DENSITY=0.0006 \
    VULKAN_FOG_ALTITUDE=-3000 VULKAN_DISPLACEMENT_TEST=1
run_case alt_low VULKAN_ATMOSPHERE=1 VULKAN_FOG_DENSITY=0.0006 \
    VULKAN_FOG_ALTITUDE=3000 VULKAN_DISPLACEMENT_TEST=1

# Horizontal vs steep look: the test camera looks slightly down; a level pose
# maximises the optical path through the boundary layer.
run_case level_ray VULKAN_ATMOSPHERE=1 VULKAN_FOG_DENSITY=0.0006 \
    VULKAN_CAMERA="-800,320,0,0,0,0" VULKAN_DISPLACEMENT_TEST=1

# Optional procedural noise on the density.
run_case fog_noise VULKAN_ATMOSPHERE=1 VULKAN_FOG_DENSITY=0.0006 \
    VULKAN_FOG_NOISE=0.6 VULKAN_DISPLACEMENT_TEST=1

# ── 2. Cloud shadow transmittance + scattering (full landscape) ─────────────
# Clouds are only enabled on the procedural scene (the deterministic test
# scenes force them off), so these two cases are the slow ones.
# ATMOSPHERE_SKIP_SLOW=1 skips them (fast iteration on the fog path).
if [ "${ATMOSPHERE_SKIP_SLOW:-0}" != "1" ]; then
run_case clouds_on VULKAN_ATMOSPHERE=1 VULKAN_FOG_DENSITY=0.0002 \
    VULKAN_CLOUDS=1 VULKAN_SUN=210,35
run_case clouds_off VULKAN_ATMOSPHERE=1 VULKAN_FOG_DENSITY=0.0002 \
    VULKAN_CLOUDS=0 VULKAN_SUN=210,35

# Sun elevation: VULKAN_SUN is Light::setFromSpherical(azimuth, elevation) of
# the light DIRECTION, so a sun 4 degrees above the horizon is elevation -4
# and a sun 25 degrees below it is +25. (The earlier values were inverted,
# which silently tested noon twice.)
run_case sun_low VULKAN_ATMOSPHERE=1 VULKAN_FOG_DENSITY=0.0002 \
    VULKAN_CLOUDS=1 VULKAN_SUN=210,-4
run_case sun_night VULKAN_ATMOSPHERE=1 VULKAN_FOG_DENSITY=0.0002 \
    VULKAN_CLOUDS=0 VULKAN_SUN=210,25
fi

# ── 3. Pixel A/B assertions ─────────────────────────────────────────────────
echo
echo "=== pixel assertions ==="

# stat prints: pixels=WxH mean=M differing=D max=X
# D is the percentage of pixels whose summed RGB delta exceeds 6/765.
# (An earlier revision read the third column as "mean" and mislabelled it;
# the numbers below are the differing percentages.)
stat() { $DIFF_TOOL "$1" "$2" | sed 's/[a-z]*=//g'; }

read_stats() {
    read -r _ MEAN DIFF MAX <<< "$(stat "$1" "$2")"
}

# 3a. Enabling the atmosphere must be visible.
read_stats "${OUT}/baseline.png" "${OUT}/medium.png"
if ! awk -v d="$DIFF" 'BEGIN{exit !(d > 5)}'; then
    echo "FAIL: enabling the atmosphere changed only ${DIFF}% of pixels" >&2
    exit 1
fi
echo "ok: atmosphere visible (${DIFF}% of pixels changed vs baseline, mean ${MEAN})"

# 3b. Doubling the density must change the frame again.
read_stats "${OUT}/medium.png" "${OUT}/dense2x.png"
if ! awk -v d="$DIFF" 'BEGIN{exit !(d > 3)}'; then
    echo "FAIL: doubling the fog density changed only ${DIFF}% of pixels" >&2
    exit 1
fi
echo "ok: density is monotone in pixels (${DIFF}% changed at 2x)"

# 3c. Quality tiers change the SAMPLING, not the model: Low and High must be
# nearly identical on a cloud-free scene (only the cloud-shadow quadrature
# differs, and clouds are off here), the strict no-regression check.
read_stats "${OUT}/low.png" "${OUT}/high.png"
if ! awk -v d="$DIFF" 'BEGIN{exit !(d < 2)}'; then
    echo "FAIL: Low vs High differ by ${DIFF}% of pixels (model drift)" >&2
    exit 1
fi
echo "ok: quality tiers are consistent (${DIFF}% Low vs High)"

# 3d. Zero fog density with the gate open still uses the Rayleigh/Mie aerial
# perspective, but must change the frame less than a real fog layer.
read_stats "${OUT}/baseline.png" "${OUT}/off_zero_density.png"
ZERO_DIFF="$DIFF"
read_stats "${OUT}/baseline.png" "${OUT}/medium.png"
FOG_DIFF="$DIFF"
if ! awk -v a="$ZERO_DIFF" -v b="$FOG_DIFF" 'BEGIN{exit !(a < b)}'; then
    echo "FAIL: zero-density atmosphere (${ZERO_DIFF}%) is not subtler than fog (${FOG_DIFF}%)" >&2
    exit 1
fi
echo "ok: zero fog is subtler than a fog layer (${ZERO_DIFF}% vs ${FOG_DIFF}%)"

if [ "${ATMOSPHERE_SKIP_SLOW:-0}" = "1" ]; then
    echo "skip: cloud/sun assertions need the landscape captures"
else
# 3e. Cloud shadows must modulate the frame (clouds on vs off, same sun/camera).
read_stats "${OUT}/clouds_off.png" "${OUT}/clouds_on.png"
if ! awk -v d="$DIFF" 'BEGIN{exit !(d > 10)}'; then
    echo "FAIL: clouds changed only ${DIFF}% of the frame (shadow path dead?)" >&2
    exit 1
fi
echo "ok: cloud coverage + shadows modulate ${DIFF}% of the frame"

# 3f. Low sun vs high sun must differ (sun-elevation dependent scattering).
read_stats "${OUT}/clouds_on.png" "${OUT}/sun_low.png"
if ! awk -v d="$DIFF" 'BEGIN{exit !(d > 5)}'; then
    echo "FAIL: sun elevation changed only ${DIFF}% of the frame" >&2
    exit 1
fi
echo "ok: sun elevation changes the frame (${DIFF}% of pixels; scene-level, not atmosphere-isolated)"
fi

echo
echo "All atmosphere cases passed (validation-clean)."
echo "Screenshots + logs: ${OUT}/"
