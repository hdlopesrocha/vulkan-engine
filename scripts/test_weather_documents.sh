#!/usr/bin/env bash
# CPU contract test for `.vkweather` climate documents, the 19-profile library,
# validation/persistence and `.vkscene` weather references. No GPU/window.
set -euo pipefail
cd "$(dirname "$0")/.."

mkdir -p logs/vkweather
OUT="${TMPDIR:-/tmp}/weather_document_test"
SETTINGS_DOC_SRCS="$(find src/core/settings/document -name '*.cpp' | sort) src/world/weather/VolumetricSunlightSettings.cpp"
WEATHER_DOC_SRCS=$(find src/world/weather/document -name '*.cpp' | sort)
WEATHER_STATE_SRCS="src/world/weather/WeatherState.cpp src/world/weather/WeatherSeason.cpp src/world/weather/WeatherPreset.cpp src/world/weather/NightSettings.cpp src/world/weather/StarSettings.cpp src/world/weather/MoonSettings.cpp src/world/weather/AuroraSettings.cpp src/world/weather/SnowSettings.cpp src/world/weather/DustSettings.cpp"

g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    $SETTINGS_DOC_SRCS \
    tests/weather_document_test.cpp \
    src/core/io/DocumentJson.cpp \
    src/world/scenes/document/SceneDocumentCamera.cpp \
    src/world/scenes/document/SceneDocumentLight.cpp \
    src/world/scenes/document/SceneDocumentLayer.cpp \
    src/world/scenes/document/SceneDocument.cpp \
    src/world/scenes/document/SceneDocumentLibrary.cpp \
    $WEATHER_DOC_SRCS $WEATHER_STATE_SRCS \
    src/core/animation/AnimationAsset.cpp \
    src/core/animation/AnimationAssetManifest.cpp \
    src/core/animation/AnimationJson.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    -o "$OUT"
"$OUT" | tee logs/vkweather/weather_document_test.log
