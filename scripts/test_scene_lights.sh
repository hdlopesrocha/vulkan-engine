#!/usr/bin/env bash
# CPU-only scene-lighting test: ownership, isolation, serialization, presets,
# attenuation and the GPU packing contract. No Vulkan device or window.
#
# Usage: scripts/test_scene_lights.sh
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="${TMPDIR:-/tmp}/scene_lights_test"
SETTINGS_DOC_SRCS="$(find src/core/settings/document -name '*.cpp' | sort) src/world/weather/VolumetricSunlightSettings.cpp"
g++ -std=c++20 -O2 -Wall -Wextra -I. \
    $SETTINGS_DOC_SRCS \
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
    -lz \
    src/world/trees/TreeParameters.cpp \
    -o "$OUT"
"$OUT"
