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
    src/world/scenes/SceneLightPresets.cpp \
    src/world/scenes/document/SceneJson.cpp \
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
    src/render/gpu/ubo/LightingUpload.cpp \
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
    src/world/weather/WeatherTimeOfDay.cpp \
    -lz \
    -o "$OUT"
"$OUT"
