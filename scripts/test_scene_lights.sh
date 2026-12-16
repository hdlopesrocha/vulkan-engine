#!/usr/bin/env bash
# CPU-only scene-lighting test: ownership, isolation, serialization, presets,
# attenuation and the GPU packing contract. No Vulkan device or window.
#
# Usage: scripts/test_scene_lights.sh
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="${TMPDIR:-/tmp}/scene_lights_test"
g++ -std=c++20 -O2 -Wall -Wextra -I. \
    tests/lighting_collection_test.cpp \
    lighting/Light.cpp \
    lighting/DirectionalLight.cpp \
    lighting/PointLight.cpp \
    lighting/LightCollection.cpp \
    math/Math.cpp \
    math/geometry/AbstractBoundingBox.cpp \
    math/geometry/BoundingBox.cpp \
    math/geometry/BoundingCube.cpp \
    math/geometry/BoundingSphere.cpp \
    math/geometry/Transformation.cpp \
    models/tree/TreeLightEmitter.cpp \
    scenes/SceneEnvironment.cpp \
    scenes/SceneLightPresets.cpp \
    vulkan/ubo/LightingUpload.cpp \
    weather/AtmosphericSdfSettings.cpp \
    weather/AuroraSettings.cpp \
    weather/DustSettings.cpp \
    weather/MoonSettings.cpp \
    weather/MoonRuntime.cpp \
    weather/MoonPreset.cpp \
    weather/NightSettings.cpp \
    weather/SnowSettings.cpp \
    weather/StarSettings.cpp \
    weather/WeatherPreset.cpp \
    weather/WeatherSeason.cpp \
    weather/WeatherState.cpp \
    weather/WeatherSystem.cpp \
    weather/WeatherTimeOfDay.cpp \
    -lz \
    -o "$OUT"
"$OUT"
