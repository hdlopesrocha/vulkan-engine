#!/usr/bin/env bash
# Thunderstorm / GPU rain / dynamic surface-water acceptance.
#
# CPU: tests/weather_water_test.cpp (condition table/parsing/smooth transitions,
# deterministic lightning + thunder delay, WeatherSystem v7 serialization, GPU
# record layout, slope retention + donor-limited mass-conserving flux reference,
# shader/source/SPIR-V/test-scene contract checks).
#
# GPU (unless WEATHER_WATER_SKIP_GPU=1): headless Maximum-quality captures under
# logs/surface-water-weather/gpu/ covering dry, light/heavy rain, thunderstorm,
# severe thunderstorm, puddle growth/evaporation time series, debug wetness/
# puddle view (114), lightning flash, multi-material response and validation
# cleanliness.
#
# Usage: scripts/test_weather_water.sh
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="logs/surface-water-weather"
GPU="$OUT/gpu"
mkdir -p "$OUT/cpu" "$GPU"
BIN="./bin/app"
FRAMES="${WEATHER_WATER_FRAMES:-8}"
DIFF="python3 scripts/png_diff.py"
STATS="python3 scripts/png_region_stats.py"

echo "=== CPU: weather water contract ==="
SETTINGS_DOC_SRCS="$(find src/core/settings/document -name '*.cpp' | sort) src/world/weather/VolumetricSunlightSettings.cpp"
WEATHER_DOC_SRCS=$(find src/world/weather/document -name '*.cpp' | sort)
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    $SETTINGS_DOC_SRCS \
    tests/weather_water_test.cpp \
    src/world/lighting/Light.cpp \
    src/world/lighting/DirectionalLight.cpp \
    src/world/lighting/PointLight.cpp \
    src/world/lighting/LightCollection.cpp \
    src/core/math/Math.cpp \
    src/core/math/geometry/AbstractBoundingBox.cpp \
    src/core/math/geometry/BoundingBox.cpp \
    src/core/math/geometry/BoundingCube.cpp \
    src/core/math/geometry/BoundingSphere.cpp \
    src/core/math/geometry/Transformation.cpp \
    src/world/trees/TreeLightEmitter.cpp \
    src/world/scenes/SceneEnvironment.cpp \
    src/core/io/DocumentJson.cpp \
    src/world/scenes/document/SceneDocumentCamera.cpp \
    src/world/scenes/document/SceneDocumentLight.cpp \
    src/world/scenes/document/SceneDocumentLayer.cpp \
    src/world/scenes/document/SceneDocument.cpp \
    src/world/scenes/document/SceneDocumentLibrary.cpp \
    src/core/animation/AnimationAsset.cpp \
    src/core/animation/AnimationAssetManifest.cpp \
    src/core/animation/AnimationJson.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    src/world/weather/AtmosphericSdfSettings.cpp \
    src/world/weather/AuroraSettings.cpp \
    src/world/weather/DustSettings.cpp \
    src/world/weather/MoonSettings.cpp \
    src/world/weather/MoonRuntime.cpp \
    src/world/weather/MoonPreset.cpp \
    src/world/weather/NightSettings.cpp \
    src/world/weather/SnowSettings.cpp \
    src/world/weather/StarSettings.cpp \
    src/world/weather/WeatherPreset.cpp \
    src/world/weather/WeatherSeason.cpp \
    src/world/weather/WeatherState.cpp \
    src/world/weather/WeatherSystem.cpp \
    src/world/weather/AtmosphereScaleMode.cpp \
    src/world/weather/CloudDynamicsSettings.cpp \
    src/world/weather/CloudMorphologyProfile.cpp \
    src/world/weather/CloudMorphologySettings.cpp \
    src/world/weather/WeatherEvolution.cpp \
    src/world/weather/WeatherEvolutionMode.cpp \
    src/world/weather/WeatherEvolutionSettings.cpp \
    src/world/weather/WeatherEvolutionStage.cpp \
    src/world/weather/WeatherLabModel.cpp \
    src/world/weather/WeatherRegion.cpp \
    src/world/weather/WeatherRegionType.cpp \
    src/world/weather/WeatherScenario.cpp \
    src/world/weather/WaterProfiles.cpp \
    src/world/weather/PrecipitationKind.cpp \
    src/world/weather/PrecipitationSettings.cpp \
    src/world/weather/SurfaceWaterSettings.cpp \
    src/world/weather/WeatherTimeOfDay.cpp \
    src/world/weather/WeatherSimulation.cpp \
    src/world/weather/SolarCalculator.cpp \
    $WEATHER_DOC_SRCS \
    -lz \
    -o "$OUT/cpu/weather_water_test"
"$OUT/cpu/weather_water_test" | tee "$OUT/cpu/weather_water_test.log"

if [ "${WEATHER_WATER_SKIP_GPU:-0}" = "1" ]; then
    exit 0
fi

if [ ! -x "$BIN" ]; then
    echo "FAIL: $BIN missing — run 'make -j8 debug' first" >&2
    exit 1
fi

SCENE="VULKAN_SCENE=../assets/scenes/surface-water-weather.vkscene"
COMMON_ENV=(VULKAN_HIDE_UI=1 VULKAN_GRAPHICS_QUALITY=maximum
            VULKAN_CAMERA_PATH=static VULKAN_NO_VEG=1 VULKAN_NO_DROPLETS=1
            VULKAN_NO_TREES=1 VULKAN_NO_PLANTS=1 VULKAN_NO_VIDEO=1)

capture() {
    local tag="$1"
    shift
    local log="$GPU/$tag.log"
    local png="$GPU/$tag.png"
    echo
    echo "=== GPU case: $tag ==="
    (
        cd bin
        rm -f screenshot.png
        env "${COMMON_ENV[@]}" VULKAN_BENCH_EXIT_AFTER="$FRAMES" "$@" \
            timeout 900 ./app > "../$log" 2>&1
    ) || { echo "FAIL: $tag exited non-zero (see $log)" >&2; exit 1; }
    if grep -qE 'Validation Error|VUID-|DEVICE_LOST|ERROR: ' "$log"; then
        echo "FAIL: validation error in $tag" >&2
        grep -nE 'Validation Error|VUID-|DEVICE_LOST|ERROR: ' "$log" | head -20 >&2
        exit 1
    fi
    if [ ! -f bin/screenshot.png ]; then
        echo "FAIL: no exit screenshot for $tag" >&2
        exit 1
    fi
    cp bin/screenshot.png "$png"
    echo "$tag: $($STATS "$png" 0 0 1 1 | head -1)"
}

# Dry baseline and rainy conditions. Boosted accumulation / low puddle
# threshold make shallow puddles clearly visible within a short capture.
capture dry "$SCENE" VULKAN_PRECIP=NoRain VULKAN_SURFACE_WATER=0
capture no_rain "$SCENE" VULKAN_PRECIP=NoRain VULKAN_SURFACE_WATER=1
capture light_rain "$SCENE" VULKAN_SURFACE_WATER=1 \
    VULKAN_PRECIP=LightRain VULKAN_RAIN=0.55 \
    VULKAN_WATER_ACCUM=6 VULKAN_WATER_PUDDLE=0.002
capture heavy_rain "$SCENE" VULKAN_SURFACE_WATER=1 \
    VULKAN_PRECIP=HeavyRain VULKAN_RAIN=1.7 \
    VULKAN_WATER_ACCUM=6 VULKAN_WATER_PUDDLE=0.002
capture thunderstorm "$SCENE" VULKAN_SURFACE_WATER=1 \
    VULKAN_PRECIP=Thunderstorm VULKAN_RAIN=2.0 \
    VULKAN_WATER_ACCUM=6 VULKAN_WATER_PUDDLE=0.002 \
    VULKAN_LIGHTNING_INTENSITY=2.0 VULKAN_LIGHTNING_FREQ=2.0
capture severe "$SCENE" VULKAN_SURFACE_WATER=1 \
    VULKAN_PRECIP=SevereThunderstorm VULKAN_RAIN=3.4 \
    VULKAN_WATER_ACCUM=6 VULKAN_WATER_PUDDLE=0.002 \
    VULKAN_LIGHTNING_INTENSITY=2.5 VULKAN_LIGHTNING_FREQ=3.0

# Debug view 114: R = wetness, G = standing puddle coverage, B = ripple.
capture dry_water_dbg "$SCENE" VULKAN_PRECIP=NoRain VULKAN_SURFACE_WATER=1 \
    VULKAN_DEBUG_MODE=114
capture wet_water_dbg "$SCENE" VULKAN_PRECIP=Thunderstorm VULKAN_RAIN=2.0 \
    VULKAN_WATER_ACCUM=8 VULKAN_WATER_PUDDLE=0.001 VULKAN_DEBUG_MODE=114

# Time series at fixed intervals: growth under rain, then evaporation/shrink
# after rain stops (high evaporation, low accumulation).
for period in 3 8 14; do
    capture puddle_growth_${period} "$SCENE" VULKAN_PRECIP=HeavyRain \
        VULKAN_RAIN=1.7 VULKAN_WATER_ACCUM=8 VULKAN_WATER_PUDDLE=0.001 \
        VULKAN_WATER_EVAP=0.003 VULKAN_BENCH_EXIT_AFTER=$period
done
capture puddle_evaporate "$SCENE" VULKAN_PRECIP=LightRain \
    VULKAN_RAIN=0.3 VULKAN_WATER_ACCUM=2 VULKAN_WATER_PUDDLE=0.001 \
    VULKAN_WATER_EVAP=0.15 VULKAN_WATER_DRAINAGE=0.1 \
    VULKAN_BENCH_EXIT_AFTER=12

# Lightning capture (high frequency/intensity, storm condition; long strike
# duration keeps the bolt visible in the exit frame).
capture lightning_flash "$SCENE" VULKAN_PRECIP=SevereThunderstorm \
    VULKAN_RAIN=3.4 VULKAN_LIGHTNING_FREQ=5.0 \
    VULKAN_LIGHTNING_INTENSITY=3.5 VULKAN_LIGHTNING_DURATION=2.0 \
    VULKAN_LIGHTNING_AZIMUTH=180 VULKAN_LIGHTNING_ELEVATION=24 \
    VULKAN_BOLT_WIDTH=2.0 VULKAN_WATER_ACCUM=6 \
    VULKAN_WATER_PUDDLE=0.002 VULKAN_BENCH_EXIT_AFTER=14 \
    VULKAN_CAMERA=0,34,78,0,4,0

# Multi-resolution simulation cells + material response.
capture cells_2m "$SCENE" VULKAN_PRECIP=HeavyRain VULKAN_RAIN=1.7 \
    VULKAN_WATER_CELL=2.0 VULKAN_WATER_ACCUM=8 VULKAN_WATER_PUDDLE=0.001 \
    VULKAN_DEBUG_MODE=114
capture material_response "$SCENE" VULKAN_PRECIP=HeavyRain VULKAN_RAIN=1.7 \
    VULKAN_WATER_ACCUM=8 VULKAN_WATER_PUDDLE=0.002 \
    VULKAN_WATER_WETNESS=2.0

# Assertions.
echo
echo "=== assertions ==="
FAIL=0
fail() { echo "FAIL: $*" >&2; FAIL=1; }

diff_of() { $DIFF "$GPU/$1.png" "$GPU/$2.png"; }
d=$(diff_of dry thunderstorm | sed -n 's/.*differing=\([0-9.]*\).*/\1/p')
awk -v d="$d" 'BEGIN{exit !(d > 2.0)}' || fail "thunderstorm changed too few pixels vs dry (${d}%)"
echo "ok: thunderstorm differs from dry (${d}% pixels)"

d=$(diff_of dry_water_dbg wet_water_dbg | sed -n 's/.*differing=\([0-9.]*\).*/\1/p')
awk -v d="$d" 'BEGIN{exit !(d > 2.0)}' || fail "surface-water debug view did not change under rain (${d}%)"
echo "ok: surface-water debug view changes under rain (${d}% pixels)"

d=$(diff_of puddle_growth_3 puddle_growth_14 | sed -n 's/.*differing=\([0-9.]*\).*/\1/p')
awk -v d="$d" 'BEGIN{exit !(d > 0.05)}' || fail "puddle growth time series barely changed (${d}%)"
echo "ok: puddle growth time series changes (${d}% pixels)"

d=$(diff_of no_rain puddle_evaporate | sed -n 's/.*differing=\([0-9.]*\).*/\1/p')
awk -v d="$d" 'BEGIN{exit !(d > 0.05)}' || fail "evaporation series indistinguishable from dry (${d}%)"
echo "ok: evaporation series differs from dry (${d}% pixels)"

if [ "$FAIL" = "1" ]; then
    echo "weather water test: FAILED" >&2
    exit 1
fi
echo "weather water test: all checks passed"
