#!/usr/bin/env bash
# CPU contract test for the scene-program expression engine and JSON program
# runner (src/core/expr + src/world/scenes/program). No Vulkan device/window.
#
# Usage: scripts/test_scene_program.sh
set -euo pipefail
cd "$(dirname "$0")/.."

mkdir -p logs/scene-program
CORE_MEMORY_SRCS=$(find src/core/memory -name '*.cpp' | sort)
OUT="${TMPDIR:-/tmp}/scene_program_test"
SETTINGS_DOC_SRCS="$(find src/core/settings/document -name '*.cpp' | sort) src/world/weather/VolumetricSunlightSettings.cpp"
mkdir -p "$(dirname "$OUT")"

EXPR_SRCS=$(find src/core/expr -name '*.cpp' | sort)
PROGRAM_SRCS=$(find src/world/scenes/program -name '*.cpp' | sort)
SDF_SRCS=$(find src/geometry/sdf -name '*.cpp' | sort)
OCTREE_SRCS=$(find src/geometry/octree -maxdepth 1 -name '*.cpp' | sort)
TERRAIN_SRCS=$(find src/geometry/octree/terrain -maxdepth 1 -name '*.cpp' | sort)
MATH_SRCS=$(find src/core/math -maxdepth 1 -name '*.cpp' | sort)
GEOM_SRCS=$(find src/core/math/geometry -maxdepth 1 -name '*.cpp' | sort)

g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    $SETTINGS_DOC_SRCS \
    -Ithird_party/freetype/include/freetype2 \
    -Ithird_party/harfbuzz/include/harfbuzz \
    tests/scene_program_test.cpp \
    src/world/landmarks/document/ModelDocument.cpp \
    src/world/landmarks/document/ModelDocumentLibrary.cpp \
    $PROGRAM_SRCS $EXPR_SRCS \
    src/core/io/DocumentJson.cpp \
    src/world/scenes/document/SceneDocumentCamera.cpp \
    src/world/scenes/document/SceneDocumentLight.cpp \
    src/world/scenes/document/SceneDocumentLayer.cpp \
    src/world/scenes/document/SceneDocument.cpp \
    src/world/weather/document/ClimateHemisphere.cpp \
    src/world/weather/document/DailyCyclePhase.cpp \
    src/world/weather/document/DailyCycleSample.cpp \
    src/world/weather/document/MonthlyClimateSample.cpp \
    src/world/weather/document/WeatherAstronomyConfig.cpp \
    src/world/weather/document/WeatherAuroraConfig.cpp \
    src/world/weather/document/WeatherDistribution.cpp \
    src/world/weather/document/WeatherDocument.cpp \
    src/world/weather/document/WeatherDocumentLibrary.cpp \
    src/world/weather/document/WeatherDocumentMetadata.cpp \
    src/world/weather/document/WeatherEventDefinition.cpp \
    src/world/weather/document/WeatherEventType.cpp \
    src/world/weather/document/WeatherProfileReference.cpp \
    src/world/weather/document/WeatherSeasonPhaseType.cpp \
    src/world/weather/document/WeatherSeasonalPhase.cpp \
    src/world/weather/document/WeatherSimulationConfig.cpp \
    src/world/weather/document/WeatherSimulationProfile.cpp \
    src/world/weather/document/WeatherStateJson.cpp \
    src/world/weather/WeatherState.cpp \
    src/world/weather/WeatherSeason.cpp \
    src/world/weather/WeatherPreset.cpp \
    src/world/weather/NightSettings.cpp \
    src/world/weather/StarSettings.cpp \
    src/world/weather/MoonSettings.cpp \
    src/world/weather/AuroraSettings.cpp \
    src/world/weather/SnowSettings.cpp \
    src/world/weather/DustSettings.cpp \
    src/world/layers/SdfModelImpostor.cpp \
    src/geometry/text/FontFace.cpp \
    src/geometry/text/GlyphAtlas.cpp \
    src/geometry/text/GlyphCache.cpp \
    src/geometry/text/GlyphCurve.cpp \
    src/geometry/text/GlyphDistanceFunction.cpp \
    src/geometry/text/GlyphOutline.cpp \
    src/geometry/text/GlyphProfile2D.cpp \
    src/geometry/text/GlyphSdf.cpp \
    src/geometry/text/TextDistanceFunction.cpp \
    src/geometry/text/TextObject.cpp \
    src/geometry/brushes/brush/SimpleBrush.cpp \
    src/geometry/brushes/brush/ContourRainbowBrushPainter.cpp \
    src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.cpp \
    $SDF_SRCS $OCTREE_SRCS $TERRAIN_SRCS $MATH_SRCS $GEOM_SRCS \
    $CORE_MEMORY_SRCS \
    src/core/animation/AnimationAsset.cpp \
    src/core/animation/AnimationAssetManifest.cpp \
    src/core/animation/AnimationJson.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    src/core/io/FileReader.cpp \
    -Wl,--allow-multiple-definition \
    -l:libfreetype.so.6 -l:libharfbuzz.so.0 -lstb -lz -lpthread \
    -o "$OUT"

"$OUT" | tee logs/scene-program/scene_program_test.log
