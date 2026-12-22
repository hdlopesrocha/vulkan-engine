#!/usr/bin/env bash
# CPU contract test for deterministic climate simulation, seasonal/daily
# meteorology, astronomy/daylight, climate-aware auroras, runtime day duration,
# scene isolation and binary .scene compatibility. No GPU/window.
set -euo pipefail
cd "$(dirname "$0")/.."

mkdir -p logs/weather-simulation
OUT="${TMPDIR:-/tmp}/climate_simulation_test"
SETTINGS_DOC_SRCS="$(find src/core/settings/document -name '*.cpp' | sort) src/world/weather/VolumetricSunlightSettings.cpp"
WEATHER_DOC_SRCS=$(find src/world/weather/document -name '*.cpp' | sort)
WEATHER_SRCS=$(find src/world/weather -maxdepth 1 -name '*.cpp' | sort)
LIGHTING_SRCS=$(find src/world/lighting -maxdepth 1 -name '*.cpp' | sort)
MATH_SRCS="src/core/math/Math.cpp"
GEOM_SRCS="src/core/math/geometry/AbstractBoundingBox.cpp src/core/math/geometry/BoundingBox.cpp src/core/math/geometry/BoundingCube.cpp src/core/math/geometry/BoundingSphere.cpp src/core/math/geometry/Transformation.cpp"

g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    $SETTINGS_DOC_SRCS \
    tests/climate_simulation_test.cpp \
    src/world/scenes/SceneEnvironment.cpp \
    src/core/io/DocumentJson.cpp \
    src/world/scenes/document/SceneDocumentCamera.cpp \
    src/world/scenes/document/SceneDocumentLight.cpp \
    src/world/scenes/document/SceneDocumentLayer.cpp \
    src/world/scenes/document/SceneDocument.cpp \
    src/world/scenes/document/SceneDocumentLibrary.cpp \
    $WEATHER_DOC_SRCS $WEATHER_SRCS $LIGHTING_SRCS $MATH_SRCS $GEOM_SRCS \
    src/core/animation/AnimationAsset.cpp \
    src/core/animation/AnimationAssetManifest.cpp \
    src/core/animation/AnimationJson.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    -lstb -lz \
    -o "$OUT"
"$OUT" | tee logs/weather-simulation/climate_simulation_test.log
