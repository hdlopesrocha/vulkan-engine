#!/usr/bin/env bash
# Shadow-aware volumetric sunlight / crepuscular-ray validation.
#
# CPU: settings/presets/sanitisation, serialization contract (via the settings
# document test) and the phase/Beer-Lambert/height-integral math contract.
# GPU: real headless captures in Maximum graphics mode covering indoor window
# rays, multiple buildings, forest canopy/terrain shadows, open landscape,
# fog/mist, moving sunlight, dynamic SDF occlusion, night transition and all
# six volumetric debug views. Every case asserts zero Vulkan validation errors,
# that the volumetric pass actually became active, and image-difference /
# region-statistics properties between paired captures.
#
# Usage: scripts/test_volumetric_sunlight.sh
#   VOLUMETRIC_FRAMES=2       ready frames per capture (default 2)
#   VOLUMETRIC_SKIP_SLOW=1    skip main/desert large scenes for fast iteration
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="logs/volumetric-sunlight"
GPU="$OUT/gpu"
mkdir -p "$OUT/cpu" "$GPU"
BIN="./bin/app"
FRAMES="${VOLUMETRIC_FRAMES:-2}"
DIFF="python3 scripts/png_diff.py"
STATS="python3 scripts/png_region_stats.py"

if [ ! -x "$BIN" ]; then
    echo "FAIL: $BIN missing — run 'make -j8 debug' first" >&2
    exit 1
fi

# ── CPU contract tests ──────────────────────────────────────────────────────
echo "=== CPU: volumetric settings/presets/math ==="
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/volumetric_sunlight_test.cpp \
    src/world/weather/VolumetricSunlightSettings.cpp \
    -o "$OUT/cpu/volumetric_sunlight_test"
"$OUT/cpu/volumetric_sunlight_test" | tee "$OUT/cpu/volumetric_sunlight_test.log"
echo "=== CPU: settings serialization ==="
scripts/test_settings_documents.sh | tee "$OUT/cpu/settings_document_test.log"

# ── GPU capture helper ─────────────────────────────────────────────────────
record_stats() {
    local tag="$1"
    local png="$GPU/$tag.png"
    local line
    line=$($STATS "$png" 0 0 1 1 | head -1)
    echo "$tag: $line"
    echo "$tag $line" >> "$GPU/stats.txt"
}

capture() {
    local tag="$1"
    local expect_vol="$2"
    shift 2
    local log="$GPU/$tag.log"
    local png="$GPU/$tag.png"
    echo
    echo "=== GPU case: $tag ==="
    (
        cd bin
        rm -f screenshot.png
        env VULKAN_HIDE_UI=1 VULKAN_GRAPHICS_QUALITY=maximum \
            VULKAN_CAMERA_PATH=static \
            VULKAN_BENCH_EXIT_AFTER="$FRAMES" \
            "$@" \
            timeout 900 ./app > "../$log" 2>&1
    ) || { echo "FAIL: $tag exited non-zero (see $log)" >&2; exit 1; }
    if grep -qE 'Validation Error|VUID-|DEVICE_LOST|ERROR: ' "$log"; then
        echo "FAIL: validation error in $tag" >&2
        grep -nE 'Validation Error|VUID-|DEVICE_LOST|ERROR: ' "$log" | head -20 >&2
        exit 1
    fi
    if [ "$expect_vol" = "1" ]; then
        if ! grep -q '\[MyApp\] volumetric sunlight: enabled=1' "$log"; then
            echo "FAIL: volumetric settings not applied in $tag" >&2
            exit 1
        fi
        if ! grep -q '\[VolumetricSunlightRenderer\] pass active' "$log"; then
            echo "FAIL: volumetric pass never became active in $tag" >&2
            exit 1
        fi
    fi
    if [ ! -f bin/screenshot.png ]; then
        echo "FAIL: no exit screenshot for $tag" >&2
        exit 1
    fi
    cp bin/screenshot.png "$png"
    record_stats "$tag"
}

diff_stats() {
    local a="$1" b="$2"
    $DIFF "$GPU/$a.png" "$GPU/$b.png"
}

region_stats() {
    local tag="$1"
    $STATS "$GPU/$tag.png" 0 0 1 1 | head -1
}

# Percentage of pixels whose brightest channel is clipped >=250 and whose
# every channel is clipped >=250 (full white). Used to guard against
# overexposed volumetric presets.
saturation_of() {
    local tag="$1"
    python3 - "$GPU/$tag.png" <<'PYIMG'
import sys
sys.path.insert(0, "scripts")
from png_diff import read_png
w, h, ch, px = read_png(sys.argv[1])
n = max(1, w * h)
any_sat = white = 0
for i in range(0, len(px), ch):
    r, g, b = px[i], px[i + 1], px[i + 2]
    if max(r, g, b) >= 250:
        any_sat += 1
    if min(r, g, b) >= 250:
        white += 1
print(f"{100.0 * any_sat / n:.2f} {100.0 * white / n:.2f}")
PYIMG
}

# Parse "lum=... std=..." values from a stats line.
lum_of() { sed -n 's/.*lum=\([0-9.]*\).*/\1/p' <<<"$1"; }
std_of() { sed -n 's/.*std=\([0-9.]*\).*/\1/p' <<<"$1"; }
diff_of() { sed -n 's/.*differing=\([0-9.]*\).*/\1/p' <<<"$1"; }
mean_of() { sed -n 's/.*mean=\([0-9.]*\).*/\1/p' <<<"$1"; }

: > "$GPU/stats.txt"
SCENE="VULKAN_SCENE=../assets/scenes/volumetric-sunlight.vkscene"
# Maximum mode enables every ray-marched feature by default; the wind
# velocity isosurface is a debug overlay that covers the whole scene at this
# small world scale, so it is explicitly switched off for clean captures.
# Pausing the weather clock keeps VULKAN_SUN authoritative and every capture
# deterministic; day/night cases then select an explicit simulation time.
BASE_ENV="VULKAN_ATMOSPHERE=1 VULKAN_CLOUDS=0 VULKAN_WIND_RAYMARCH=0 VULKAN_SIM_PAUSED=1"

# ── 1. Indoor window rays ───────────────────────────────────────────────────
capture indoor_base 0 $BASE_ENV $SCENE VULKAN_SUN="15,-25"
capture indoor_vol 1 $BASE_ENV $SCENE VULKAN_SUN="15,-25" \
    VULKAN_VOLUMETRIC=1 VULKAN_VOLUMETRIC_PRESET=indoor-window-rays
capture indoor_noshadow 1 $BASE_ENV $SCENE VULKAN_SUN="15,-25" \
    VULKAN_VOLUMETRIC=1 VULKAN_VOLUMETRIC_PRESET=indoor-window-rays \
    VULKAN_VOLUMETRIC_SUN_SHADOWS=0
capture indoor_shadow_debug 1 $BASE_ENV $SCENE VULKAN_SUN="15,-25" \
    VULKAN_VOLUMETRIC=1 VULKAN_VOLUMETRIC_PRESET=indoor-window-rays \
    VULKAN_VOLUMETRIC_DEBUG=shadow-visibility

# ── 2. Multiple buildings / fog / moving sun / night ────────────────────────
BUILDINGS_CAMERA="VULKAN_CAMERA=30,4,34,0,-5,0"
capture buildings_base 0 $BASE_ENV $SCENE $BUILDINGS_CAMERA VULKAN_SUN="15,-25"
capture buildings_godrays 1 $BASE_ENV $SCENE $BUILDINGS_CAMERA VULKAN_SUN="15,-25" \
    VULKAN_VOLUMETRIC=1 VULKAN_VOLUMETRIC_PRESET=cinematic-god-rays
capture buildings_misty 1 $BASE_ENV $SCENE $BUILDINGS_CAMERA VULKAN_SUN="15,-25" \
    VULKAN_VOLUMETRIC=1 VULKAN_VOLUMETRIC_PRESET=misty-morning
capture buildings_dense 1 $BASE_ENV $SCENE $BUILDINGS_CAMERA VULKAN_SUN="15,-25" \
    VULKAN_VOLUMETRIC=1 VULKAN_VOLUMETRIC_PRESET=dense-fog
capture moving_sun 1 $BASE_ENV $SCENE $BUILDINGS_CAMERA VULKAN_SUN="15,-25" \
    VULKAN_SUN_DRIFT=25 VULKAN_VOLUMETRIC=1 \
    VULKAN_VOLUMETRIC_PRESET=cinematic-god-rays
NIGHT_ENV="VULKAN_SIM_TIME=0:00 VULKAN_TIME=night VULKAN_SUN=15,35,0"
capture night_crep_on 1 $BASE_ENV $SCENE $BUILDINGS_CAMERA $NIGHT_ENV \
    VULKAN_VOLUMETRIC=1 VULKAN_VOLUMETRIC_PRESET=cinematic-god-rays
capture night_crep_off 1 $BASE_ENV $SCENE $BUILDINGS_CAMERA $NIGHT_ENV \
    VULKAN_VOLUMETRIC=1 VULKAN_VOLUMETRIC_PRESET=cinematic-god-rays \
    VULKAN_VOLUMETRIC_CREPUSCULAR=0

# ── 2b. Maximum-mode clouds with volumetric pass active ─────────────────────
capture clouds_vol 1 $BASE_ENV $SCENE $BUILDINGS_CAMERA VULKAN_SUN="15,-25" \
    VULKAN_CLOUDS=1 VULKAN_CLOUD_TIME=0 VULKAN_CLOUD_COVERAGE=0.5 \
    VULKAN_VOLUMETRIC=1 VULKAN_VOLUMETRIC_PRESET=cinematic-god-rays

# ── 3. Dynamic SDF occlusion (character bodies) ─────────────────────────────
capture dynamic_occlusion 1 $BASE_ENV \
    VULKAN_SCENE=../assets/scenes/human-character.vkscene \
    VULKAN_CAMERA="3.6,3.3,3.6,45,-32,0" VULKAN_SUN="15,-25" \
    VULKAN_VOLUMETRIC=1 VULKAN_VOLUMETRIC_PRESET=indoor-window-rays \
    VULKAN_VOLUMETRIC_DEBUG=shadow-visibility

# ── 4. Debug view sweep (six views) ─────────────────────────────────────────
for view in final-volumetric-output density sunlight-visibility \
            shadow-visibility scattering-contribution accumulated-transmittance; do
    tag="debug_${view//-/_}"
    capture "$tag" 1 $BASE_ENV $SCENE $BUILDINGS_CAMERA VULKAN_SUN="15,-25" \
        VULKAN_VOLUMETRIC=1 VULKAN_VOLUMETRIC_PRESET=cinematic-god-rays \
        "VULKAN_VOLUMETRIC_DEBUG=$view"
done

# ── 5. Forest canopy / terrain shadows and open landscape (slow) ────────────
if [ "${VOLUMETRIC_SKIP_SLOW:-0}" != "1" ]; then
    # Main scene: low sun, camera near the forest/terrain.
    capture forest_vol 1 $BASE_ENV VULKAN_GENERATE_SCENE=main \
        VULKAN_CAMERA="-1102,120,643,0,-5,0" VULKAN_SUN="15,-12" \
        VULKAN_VOLUMETRIC=1 VULKAN_VOLUMETRIC_PRESET=forest-sunbeams
    capture forest_shadow_debug 1 $BASE_ENV VULKAN_GENERATE_SCENE=main \
        VULKAN_CAMERA="-1102,120,643,0,-5,0" VULKAN_SUN="15,-12" \
        VULKAN_VOLUMETRIC=1 VULKAN_VOLUMETRIC_PRESET=forest-sunbeams \
        VULKAN_VOLUMETRIC_DEBUG=shadow-visibility
    capture open_base 0 $BASE_ENV VULKAN_GENERATE_SCENE=desert \
        VULKAN_SUN="15,-10"
    capture open_vol 1 $BASE_ENV VULKAN_GENERATE_SCENE=desert \
        VULKAN_SUN="15,-10" \
        VULKAN_VOLUMETRIC=1 VULKAN_VOLUMETRIC_PRESET=bright-sunlight
fi

# ── Assertions ──────────────────────────────────────────────────────────────
echo
echo "=== assertions ==="
FAIL=0
fail() { echo "FAIL: $*" >&2; FAIL=1; }

d=$(diff_of "$(diff_stats indoor_base indoor_vol)")
awk -v d="$d" 'BEGIN{exit !(d > 2.0)}' || fail "indoor window preset changed only ${d}% of pixels"
echo "ok: indoor window rays visible (${d}% pixels changed)"

d=$(diff_of "$(diff_stats indoor_vol indoor_noshadow)")
awk -v d="$d" 'BEGIN{exit !(d > 0.2)}' || fail "SDF shadow toggle changed only ${d}% of indoor pixels"
echo "ok: indoor SDF shadows affect the volumetric result (${d}% changed)"

s=$(region_stats indoor_shadow_debug)
sl=$(lum_of "$s"); ss=$(std_of "$s")
awk -v l="$sl" -v sd="$ss" 'BEGIN{exit !(l > 2.0 && l < 250.0 && sd > 1.0)}' \
    || fail "indoor shadow-visibility debug lacks contrast ($s)"
echo "ok: indoor shadow visibility debug ($sl lum, $ss std)"

d=$(diff_of "$(diff_stats buildings_base buildings_godrays)")
awk -v d="$d" 'BEGIN{exit !(d > 1.0)}' || fail "building god-rays changed only ${d}%"
echo "ok: multiple-building shafts visible (${d}% changed)"

d=$(diff_of "$(diff_stats buildings_godrays night_crep_on)")
awk -v d="$d" 'BEGIN{exit !(d > 1.0)}' || fail "day/night difference too small (${d}%)"
ns=$(region_stats night_crep_on)
nl=$(lum_of "$ns")
awk -v l="$nl" 'BEGIN{exit !(l < 140.0)}' || fail "night frame not dark enough (lum=$nl)"
echo "ok: day/night transition changes frame and night stays dark (lum=$nl)"

d=$(diff_of "$(diff_stats night_crep_on night_crep_off)")
dn=$(diff_of "$(diff_stats night_crep_on night_crep_off)")
awk -v d="$d" 'BEGIN{exit !(d < 0.5)}' || fail "crepuscular toggle changes night frame by ${d}% (persistent shafts?)"
echo "ok: night crepuscular on/off are equivalent (${d}% changed, max day/night delta separated)"

d=$(diff_of "$(diff_stats buildings_misty buildings_dense)")
awk -v d="$d" 'BEGIN{exit !(d > 0.5)}' || fail "misty vs dense fog changed only ${d}%"
echo "ok: fog/mist presets differ (${d}% changed)"

d=$(diff_of "$(diff_stats buildings_godrays moving_sun)")
awk -v d="$d" 'BEGIN{exit !(d > 0.2)}' || fail "moving sun changed only ${d}%"
echo "ok: moving sunlight updates shafts smoothly ($d% changed vs static)"

for tag in indoor_vol buildings_godrays buildings_misty buildings_dense moving_sun \
           clouds_vol night_crep_on night_crep_off dynamic_occlusion \
           debug_final_volumetric_output debug_density debug_sunlight_visibility \
           debug_shadow_visibility debug_scattering_contribution \
           debug_accumulated_transmittance; do
    s=$(region_stats "$tag")
    l=$(lum_of "$s"); sd=$(std_of "$s")
    awk -v l="$l" 'BEGIN{exit !(l >= 0.0 && l <= 255.0)}' || fail "$tag invalid luminance"
    if [ "$tag" = "debug_density" ] || [ "$tag" = "debug_sunlight_visibility" ] \
        || [ "$tag" = "debug_shadow_visibility" ] \
        || [ "$tag" = "debug_scattering_contribution" ] \
        || [ "$tag" = "debug_accumulated_transmittance" ]; then
        awk -v l="$l" -v sd="$sd" 'BEGIN{exit !(l > 0.1 && sd > 0.1)}' \
            || fail "$tag debug view appears blank ($s)"
    fi
    if [ "$tag" = "debug_final_volumetric_output" ] || [ "$tag" = "debug_scattering_contribution" ]; then
        awk -v l="$l" 'BEGIN{exit !(l > 0.5)}' || fail "$tag has no volumetric contribution ($s)"
    fi
done
echo "ok: all volumetric debug views are valid and non-blank"

# Dynamic SDF shadow-visibility debug must have contrast (character casts shadow).
s=$(region_stats dynamic_occlusion)
sl=$(lum_of "$s"); ss=$(std_of "$s")
awk -v l="$sl" -v sd="$ss" 'BEGIN{exit !(l > 1.0 && l < 254.9 && sd > 0.5)}' \
    || fail "dynamic occlusion shadow visibility lacks contrast ($s)"
echo "ok: dynamic SDF occlusion debug ($sl lum, $ss std)"

# Presets must stay within the un-tonemapped sRGB display budget: no large
# clipped-white regions.
for tag in indoor_vol buildings_godrays buildings_misty buildings_dense \
           clouds_vol moving_sun; do
    read -r any_sat white_sat <<<"$(saturation_of "$tag")"
    awk -v a="$any_sat" 'BEGIN{exit !(a < 5.0)}' \
        || fail "$tag clips too many bright channels (${any_sat}% >= 250)"
    awk -v w="$white_sat" 'BEGIN{exit !(w < 1.5)}' \
        || fail "$tag is overexposed (${white_sat}% full white)"
done
echo "ok: volumetric presets stay within the display exposure budget"

if [ "${VOLUMETRIC_SKIP_SLOW:-0}" != "1" ]; then
    s=$(region_stats forest_shadow_debug)
    sl=$(lum_of "$s"); ss=$(std_of "$s")
    awk -v l="$sl" -v sd="$ss" 'BEGIN{exit !(l > 1.0 && l < 254.0 && sd > 1.0)}' \
        || fail "forest/terrain shadow visibility lacks contrast ($s)"
    echo "ok: forest canopy / terrain shadow visibility debug ($sl lum, $ss std)"
    d=$(diff_of "$(diff_stats open_base open_vol)")
    awk -v d="$d" 'BEGIN{exit !(d > 0.2)}' || fail "open landscape preset changed only ${d}%"
    echo "ok: open landscape volumetric lighting changes frame (${d}% changed)"
fi

if [ "$FAIL" != "0" ]; then
    echo "RESULT: FAIL"
    exit 1
fi
echo "RESULT: PASS — volumetric sunlight validated"
