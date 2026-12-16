#!/usr/bin/env bash
# Moon rendering, Moon Illusion, atmospheric appearance and Moonlight acceptance.
#
# CPU: runs the scene/lighting/weather Moon model tests (physical angular size,
# phase/illuminated fraction, Lambert radiometry, distance scaling, Moon Illusion
# independence, refraction/compression/transmittance, presets, lerp, serialization).
# GPU (unless MOON_SKIP_GPU=1): isolated headless captures on the TestScene
# (celestial appearance) and Realism Test scene (terrain/water/vegetation/
# shadows/clouds), validation-clean log checks, and pixel/region assertions.
#
# Usage: scripts/test_moon_system.sh
#   MOON_SKIP_GPU=1 scripts/test_moon_system.sh   (CPU only)
#   MOON_FRAMES=3 (default), MOON_TIMEOUT=600
set -euo pipefail
cd "$(dirname "$0")/.."

./scripts/test_scene_lights.sh

if [ "${MOON_SKIP_GPU:-0}" = "1" ]; then
    exit 0
fi

OUT="logs/moon"
mkdir -p "$OUT"
OUT_ABS="$(realpath "$OUT")"
APP_ABS="$(realpath bin/app)"
[ -x "$APP_ABS" ] || { echo "FAIL: bin/app missing (run 'make -j8 debug')" >&2; exit 1; }
for s in shaders/renderer/sky/SkyRenderer.frag \
         shaders/renderer/sky/SkyRendererEquirect.frag \
         shaders/includes/weather/MoonAtmosphere.glsl \
         shaders/includes/weather/CelestialSphere.glsl \
         shaders/includes/weather/Atmosphere.glsl; do
    [ -f "$s" ] || { echo "FAIL: missing shader source $s" >&2; exit 1; }
done

RUN_CWD="/tmp/opencode/moon-system-cwd"
mkdir -p "$RUN_CWD"
for entry in bin/*; do
    name="$(basename "$entry")"
    case "$name" in screenshot.png|pipeline_cache.bin|procedural_materials.bin) continue ;; esac
    ln -sfn "$(realpath "$entry")" "${RUN_CWD}/${name}"
done
[ -f "${RUN_CWD}/pipeline_cache.bin" ] || cp -f bin/pipeline_cache.bin "${RUN_CWD}/pipeline_cache.bin"

FRAMES="${MOON_FRAMES:-3}"
TIMEOUT="${MOON_TIMEOUT:-600}"

run_capture() {
    local name="$1"; shift
    local log="${OUT_ABS}/${name}.log"
    local png="${OUT_ABS}/${name}.png"
    set +e
    (cd "$RUN_CWD" && rm -f screenshot.png && \
        env VULKAN_HIDE_UI=1 VULKAN_NO_DROPLETS=1 \
            VULKAN_BENCH_EXIT_AFTER="${FRAMES}" \
            "$@" timeout "$TIMEOUT" "$APP_ABS" > "$log" 2>&1)
    local rc=$?
    set -e
    if [ "$rc" -ne 0 ]; then
        echo "FAIL: moon capture '${name}' exited ${rc}" >&2
        tail -25 "$log" >&2 || true
        exit 1
    fi
    if grep -nE 'Validation Error|VUID-|DEVICE_LOST' "$log" >/dev/null; then
        echo "FAIL: validation error in moon capture '${name}'" >&2
        grep -nE 'Validation Error|VUID-|DEVICE_LOST' "$log" | head >&2
        exit 1
    fi
    [ -s "${RUN_CWD}/screenshot.png" ] || { echo "FAIL: no screenshot for '${name}'" >&2; exit 1; }
    cp "${RUN_CWD}/screenshot.png" "$png"
}

diff_field() {
    local a="$1" b="$2" key="$3"
    python3 scripts/png_diff.py "$a" "$b" | tr ' ' '\n' | awk -F= -v k="$key" '$1==k{print $2}'
}
region_lum() {
    python3 scripts/png_region_stats.py "$1" 0.08 0.28 0.92 0.88 | tr ' ' '\n' | awk -F= '$1=="lum"{print $2}'
}
gt() { awk -v a="$1" -v b="$2" 'BEGIN{exit !(a > b)}'; }
lt() { awk -v a="$1" -v b="$2" 'BEGIN{exit !(a < b)}'; }

# ── Celestial appearance (TestScene, small deterministic world) ─────────────
SKY_BASE=(VULKAN_GENERATE_SCENE=test VULKAN_TEST_SCENE_CLEAN=1 VULKAN_NO_TREES=1
          VULKAN_ATMOSPHERE=1 VULKAN_CLOUDS=0 VULKAN_SEASON=summer
          VULKAN_WEATHER=clear VULKAN_TIME=night VULKAN_SUN=210,25
          VULKAN_CLOUD_TIME=0)

sky_case() {
    local name="$1" elev="$2"; shift 2
    run_capture "$name" "${SKY_BASE[@]}" \
        VULKAN_MOON="135,${elev}" \
        VULKAN_CAMERA="-800,320,0,315,${elev},0" "$@"
}

sky_case moon_zenith 90
sky_case moon_45 45
sky_case moon_20 20
sky_case moon_10 10
sky_case moon_3 3
sky_case moon_1 1
sky_case moon_10_noillusion 10 VULKAN_MOON_ILLUSION=0
sky_case moon_10_norefraction 10 VULKAN_MOON_REFRACTION=0
sky_case moon_10_nohalo 10 VULKAN_MOON_HALO=0
sky_case moon_10_haze 10 VULKAN_FOG_DENSITY=0.0006 VULKAN_FOG_DISTANCE=0.00005
run_capture moon_10_boundary "${SKY_BASE[@]}" VULKAN_MOON=135,10 \
    VULKAN_CAMERA=-800,320,0,315,10,0 VULKAN_DEBUG_MODE=128
run_capture moon_1_boundary "${SKY_BASE[@]}" VULKAN_MOON=135,1 \
    VULKAN_CAMERA=-800,320,0,315,1,0 VULKAN_DEBUG_MODE=128

# Stars / Milky Way must be independent of Moon Illusion (moon disabled).
run_capture stars_illusion_off "${SKY_BASE[@]}" VULKAN_MOON_OFF=1 \
    VULKAN_MOON_ILLUSION=0 VULKAN_CAMERA=-800,320,0,0,30,0
run_capture stars_illusion_on "${SKY_BASE[@]}" VULKAN_MOON_OFF=1 \
    VULKAN_MOON_ILLUSION=1 VULKAN_MOON_ILLUSION_MAX=1.6 \
    VULKAN_CAMERA=-800,320,0,0,30,0

# Moonlit clouds: same cloudy sky with Moonlight on/off.
run_capture clouds_moon "${SKY_BASE[@]}" VULKAN_CLOUDS=1 VULKAN_WEATHER=partly \
    VULKAN_SUN=135,22 VULKAN_MOON=135,22 VULKAN_CAMERA=-800,320,0,315,22,0
run_capture clouds_nomoon "${SKY_BASE[@]}" VULKAN_CLOUDS=1 VULKAN_WEATHER=partly \
    VULKAN_SUN=135,22 VULKAN_MOON=135,22 VULKAN_MOONLIGHT=0 \
    VULKAN_CAMERA=-800,320,0,315,22,0

# Simultaneous daytime Sun and Moon.
run_capture day_sun_moon VULKAN_GENERATE_SCENE=test VULKAN_TEST_SCENE_CLEAN=1 \
    VULKAN_NO_TREES=1 VULKAN_ATMOSPHERE=1 VULKAN_CLOUDS=0 \
    VULKAN_SEASON=summer VULKAN_WEATHER=clear VULKAN_TIME=afternoon \
    VULKAN_SUN=225,-35 VULKAN_MOON=135,22 VULKAN_CAMERA=-800,320,0,315,22,0

# ── Realism Test scene: Moonlight on terrain/water/vegetation/shadows ─────
REAL_BASE=(VULKAN_REALISM_TEST=1 VULKAN_NO_VEG=1 VULKAN_NO_TREES=1
           VULKAN_GRAPHICS_QUALITY=minimal VULKAN_DISPLACEMENT=0
           VULKAN_CLOUDS=0 VULKAN_ATMOSPHERE=1 VULKAN_ATMOSPHERE_RAYS=1
           VULKAN_SEASON=summer VULKAN_WEATHER=clear VULKAN_TIME=night
           VULKAN_CLOUD_TIME=0 VULKAN_REALISM_VIEW=0 VULKAN_BENCH_REPORT=1)

real_case() {
    local name="$1" sun="$2" melev="$3"; shift 3
    # Third VULKAN_SUN component 0 disables the residual night sun light so
    # each capture isolates the derived Moonlight source (the Sun direction is
    # still the live phase reference).
    run_capture "$name" "${REAL_BASE[@]}" VULKAN_SUN="${sun},0" \
        VULKAN_MOON="135,${melev}" "$@"
}

real_case moonlit_full 135,20 20
real_case moonlit_full_off 135,20 20 VULKAN_MOONLIGHT=0
real_case moonlit_gibbous 197.899,14.478 20
real_case moonlit_gibbous_off 197.899,14.478 20 VULKAN_MOONLIGHT=0
real_case moonlit_quarter 230.392,14.478 20
real_case moonlit_quarter_off 230.392,14.478 20 VULKAN_MOONLIGHT=0
real_case moonlit_crescent 265.054,14.478 20
real_case moonlit_crescent_off 265.054,14.478 20 VULKAN_MOONLIGHT=0
real_case moonlit_new 315,20 -20
real_case moonlit_new_off 315,20 -20 VULKAN_MOONLIGHT=0
real_case moonlit_shadows_on 135,20 20 VULKAN_SHADOWS=1
real_case moonlit_shadows_off 135,20 20 VULKAN_SHADOWS=1 VULKAN_MOONLIGHT_SHADOWS=0
real_case moonlit_illus_min 135,20 20 VULKAN_MOON_ILLUSION_MAX=1.0 VULKAN_REFLECTIONS=0
real_case moonlit_illus_max 135,20 20 VULKAN_MOON_ILLUSION_MAX=1.6 VULKAN_REFLECTIONS=0
real_case moonlit_grass_full 135,20 20 VULKAN_NO_VEG=0 VULKAN_GRASS=1
real_case moonlit_grass_new 315,20 -20 VULKAN_NO_VEG=0 VULKAN_GRASS=1

# ── Assertions ──────────────────────────────────────────────────────────────
# Validation and selection checks.
grep -q "Realism test scene selected" "${OUT}/moonlit_full.log"

# Moon Illusion changes only the Moon appearance and increases apparent size.
# The Moon disc is tiny on a 1280x720 frame (a few dozen pixels), so assert on
# the changed-pixel coverage and peak change rather than the whole-image mean.
ILLUS_DIFF=$(diff_field "${OUT}/moon_10.png" "${OUT}/moon_10_noillusion.png" differing)
ILLUS_MAX=$(diff_field "${OUT}/moon_10.png" "${OUT}/moon_10_noillusion.png" max)
echo "illusion diff: differing=${ILLUS_DIFF}% max=${ILLUS_MAX}"
gt "$ILLUS_DIFF" 0.0005 || { echo "FAIL: Moon Illusion pixel coverage too small" >&2; exit 1; }
gt "$ILLUS_MAX" 20 || { echo "FAIL: Moon Illusion has no visible effect" >&2; exit 1; }

# Boundary debug shows both physical (red) and apparent (green) rings. At 1 deg
# refraction separates the two rings; at 10 deg they are close and overlap.
python3 - "${OUT}/moon_1_boundary.png" "${OUT}/moon_10_boundary.png" <<'PY'
import sys
sys.path.insert(0, 'scripts')
from png_diff import read_png
for idx, path in enumerate(sys.argv[1:]):
    w, h, ch, px = read_png(path)
    red = green = yellow = 0
    for i in range(0, len(px), ch):
        r, g, b = px[i], px[i + 1], px[i + 2]
        if r > 150 and g < 140 and b < 140:
            red += 1
        if g > 150 and r < 140 and b < 160:
            green += 1
        if r > 150 and g > 150 and b < 140:
            yellow += 1
    if idx == 0:
        if red == 0 or green == 0:
            print(f"FAIL: boundary debug {path} missing rings (red={red}, green={green}, yellow={yellow})")
            sys.exit(1)
    elif green + yellow == 0:
        print(f"FAIL: boundary debug {path} missing apparent ring (green={green}, yellow={yellow})")
        sys.exit(1)
    print(f"boundary debug {path}: red={red} green={green} yellow={yellow}")
PY

# Refraction moves the low Moon; halo and haze change its appearance.
REF_DIFF=$(diff_field "${OUT}/moon_10.png" "${OUT}/moon_10_norefraction.png" differing)
REF_MAX=$(diff_field "${OUT}/moon_10.png" "${OUT}/moon_10_norefraction.png" max)
HALO_MEAN=$(diff_field "${OUT}/moon_10.png" "${OUT}/moon_10_nohalo.png" mean)
HALO_DIFF=$(diff_field "${OUT}/moon_10.png" "${OUT}/moon_10_nohalo.png" differing)
HAZE_MEAN=$(diff_field "${OUT}/moon_10.png" "${OUT}/moon_10_haze.png" mean)
echo "refraction diff=${REF_DIFF}% max=${REF_MAX} halo mean=${HALO_MEAN} differing=${HALO_DIFF}% haze mean=${HAZE_MEAN}"
gt "$REF_DIFF" 0.0005 || { echo "FAIL: atmospheric refraction pixel coverage too small" >&2; exit 1; }
gt "$REF_MAX" 20 || { echo "FAIL: atmospheric refraction has no visible effect" >&2; exit 1; }
gt "$HALO_MEAN" 0.02 || { echo "FAIL: Moon halo has no visible effect" >&2; exit 1; }
gt "$HAZE_MEAN" 0.05 || { echo "FAIL: haze does not affect lunar appearance" >&2; exit 1; }

# Moon Illusion must not distort stars or the Milky Way.
STARS_DIFF=$(diff_field "${OUT}/stars_illusion_off.png" "${OUT}/stars_illusion_on.png" differing)
echo "stars illusion diff: differing=${STARS_DIFF}%"
lt "$STARS_DIFF" 0.01 || { echo "FAIL: Moon Illusion alters the star map" >&2; exit 1; }

# Moonlit clouds differ from unlit clouds.
CLOUD_DIFF=$(diff_field "${OUT}/clouds_moon.png" "${OUT}/clouds_nomoon.png" mean)
echo "moonlit clouds diff=${CLOUD_DIFF}"
gt "$CLOUD_DIFF" 0.05 || { echo "FAIL: Moonlight has no visible effect on clouds" >&2; exit 1; }

# Nighttime phase brightness ordering on real scene geometry/materials.
# Each phase is paired with a Moonlight-disabled capture at the SAME Sun
# direction and Moon direction, so the delta isolates the derived Moonlight
# source (cancelling sky, sun-dependent specular, Moon disc/halo and shadows
# from the background).
phase_delta() {
    awk -v on="$1" -v off="$2" 'BEGIN{printf "%.4f", on - off}'
}
FULL_L=$(region_lum "${OUT}/moonlit_full.png")
FULL_OFF_L=$(region_lum "${OUT}/moonlit_full_off.png")
GIB_L=$(region_lum "${OUT}/moonlit_gibbous.png")
GIB_OFF_L=$(region_lum "${OUT}/moonlit_gibbous_off.png")
QUAR_L=$(region_lum "${OUT}/moonlit_quarter.png")
QUAR_OFF_L=$(region_lum "${OUT}/moonlit_quarter_off.png")
CRES_L=$(region_lum "${OUT}/moonlit_crescent.png")
CRES_OFF_L=$(region_lum "${OUT}/moonlit_crescent_off.png")
NEW_L=$(region_lum "${OUT}/moonlit_new.png")
NEW_OFF_L=$(region_lum "${OUT}/moonlit_new_off.png")
FULL_D=$(phase_delta "$FULL_L" "$FULL_OFF_L")
GIB_D=$(phase_delta "$GIB_L" "$GIB_OFF_L")
QUAR_D=$(phase_delta "$QUAR_L" "$QUAR_OFF_L")
CRES_D=$(phase_delta "$CRES_L" "$CRES_OFF_L")
NEW_D=$(phase_delta "$NEW_L" "$NEW_OFF_L")
echo "Moonlight delta luma: full=${FULL_D} gibbous=${GIB_D} quarter=${QUAR_D} crescent=${CRES_D} new=${NEW_D} (on/off: full=${FULL_L}/${FULL_OFF_L} gibbous=${GIB_L}/${GIB_OFF_L} quarter=${QUAR_L}/${QUAR_OFF_L} crescent=${CRES_L}/${CRES_OFF_L} new=${NEW_L}/${NEW_OFF_L})"
gt "$FULL_D" "$GIB_D" || { echo "FAIL: full Moonlight is not stronger than gibbous" >&2; exit 1; }
gt "$GIB_D" "$QUAR_D" || { echo "FAIL: gibbous Moonlight is not stronger than quarter" >&2; exit 1; }
gt "$QUAR_D" "$CRES_D" || { echo "FAIL: quarter Moonlight is not stronger than crescent" >&2; exit 1; }
gt "$CRES_D" "$NEW_D" || { echo "FAIL: crescent Moonlight is not stronger than new" >&2; exit 1; }
gt "$FULL_D" 1.0 || { echo "FAIL: full Moonlight does not brighten the scene" >&2; exit 1; }
lt "$NEW_D" 0.5 || { echo "FAIL: new Moon produces non-negligible Moonlight" >&2; exit 1; }
FULL_NEW_DIFF=$(diff_field "${OUT}/moonlit_new.png" "${OUT}/moonlit_full.png" mean)
echo "full vs new Moonlight mean diff=${FULL_NEW_DIFF}"
gt "$FULL_NEW_DIFF" 1.0 || { echo "FAIL: full/new Moonlight difference not clearly visible" >&2; exit 1; }

# Moonlight shadows change terrain shading. Shadows are explicitly enabled for
# this pair because the Minimal graphics preset defaults them off.
SHADOW_DIFF=$(diff_field "${OUT}/moonlit_shadows_on.png" "${OUT}/moonlit_shadows_off.png" mean)
SHADOW_PCT=$(diff_field "${OUT}/moonlit_shadows_on.png" "${OUT}/moonlit_shadows_off.png" differing)
echo "moonlight shadows diff: mean=${SHADOW_DIFF} differing=${SHADOW_PCT}%"
gt "$SHADOW_DIFF" 0.05 || { echo "FAIL: Moonlight shadows have no visible effect" >&2; exit 1; }
gt "$SHADOW_PCT" 0.2 || { echo "FAIL: Moonlight shadows cover too few pixels" >&2; exit 1; }

# Artistic Moon Illusion must not change Moonlight on the terrain. Reflections
# are disabled for this pair so the reflected Moon disc is absent; the tiny
# residual (<0.02 mean) is fog in-scatter sampling the Moon disc inside the sky
# probe, not a Moonlight change (the CPU runtime test verifies exact identity).
ILLUS_TERRAIN_DIFF=$(diff_field "${OUT}/moonlit_illus_min.png" "${OUT}/moonlit_illus_max.png" mean)
echo "terrain Moonlight vs illusion diff=${ILLUS_TERRAIN_DIFF}"
lt "$ILLUS_TERRAIN_DIFF" 0.05 || { echo "FAIL: Moon Illusion changes terrain Moonlight" >&2; exit 1; }

# Vegetation receives Moonlight: grass full vs new Moon differs.
GRASS_MEAN=$(diff_field "${OUT}/moonlit_grass_new.png" "${OUT}/moonlit_grass_full.png" mean)
echo "grass moonlight diff=${GRASS_MEAN}"
gt "$GRASS_MEAN" 1.0 || { echo "FAIL: vegetation does not receive Moonlight" >&2; exit 1; }

echo "ok: Moon rendering, Moon Illusion and Moonlight acceptance (CPU + headless captures under ${OUT})"
