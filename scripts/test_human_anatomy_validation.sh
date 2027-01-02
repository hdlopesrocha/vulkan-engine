#!/usr/bin/env bash
# CPU contract test for the dedicated human anatomy validation scene, its
# validation camera/pose/visualization metadata, demo pose preset reachability
# and the clean one-frame-per-view Animation Studio validation project.
# No Vulkan device/window/app is used.
#
# Usage: scripts/test_human_anatomy_validation.sh
set -euo pipefail
cd "$(dirname "$0")/.."

mkdir -p logs/human-anatomy
OUT="${TMPDIR:-/tmp}/human_anatomy_validation_test"

SETTINGS_DOC_SRCS="$(find src/core/settings/document -name '*.cpp' | sort) src/world/weather/VolumetricSunlightSettings.cpp"
WEATHER_DOC_SRCS="$(find src/world/weather/document -name '*.cpp' | sort)"
WEATHER_STATE_SRCS="src/world/weather/WeatherState.cpp src/world/weather/WeatherSeason.cpp src/world/weather/WeatherPreset.cpp src/world/weather/NightSettings.cpp src/world/weather/StarSettings.cpp src/world/weather/MoonSettings.cpp src/world/weather/AuroraSettings.cpp src/world/weather/SnowSettings.cpp src/world/weather/DustSettings.cpp"
ANIMATION_SRCS="$(find src/core/animation -name '*.cpp' ! -name 'MatrixSphereRain.cpp' | sort) $(find src/core/planetary -name '*.cpp' | sort)"

g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/human_anatomy_validation_test.cpp \
    src/core/character/*.cpp \
    src/core/voice/*.cpp \
    src/world/characters/HumanAnatomyValidationProject.cpp \
    src/world/scenes/document/SceneDocumentCamera.cpp \
    src/world/scenes/document/SceneDocumentLight.cpp \
    src/world/scenes/document/SceneDocumentLayer.cpp \
    src/world/scenes/document/SceneDocument.cpp \
    src/world/scenes/document/SceneDocumentLibrary.cpp \
    src/world/scenes/document/GeoReferenceDocument.cpp \
    src/world/scenes/OpenWorldTerrainSettings.cpp \
    src/world/wildlife/WildlifeConfig.cpp \
    src/world/environment/SurfaceFormationConfig.cpp \
    src/world/worldgen/WorldGenesisConfig.cpp \
    src/world/worldgen/WorldGenerationQuality.cpp \
    src/world/worldgen/WorldGenerationConfig.cpp \
    src/world/insects/InsectEcologyConfig.cpp \
    src/world/ecology/EcologicalEvolutionConfig.cpp \
    src/world/hydrology/HydrologyEvolutionConfig.cpp \
    src/world/hydrology/HydrologyLandscapePreset.cpp \
    src/world/geotime/GeologicalTime.cpp \
    src/world/geotime/GeologicalEventType.cpp \
    src/world/geotime/GeologicalSpatialInfluence.cpp \
    src/world/geotime/GeologicalEvent.cpp \
    src/world/geotime/GeologicalTimelineConfig.cpp \
    src/world/geotime/GeologicalRockType.cpp \
    src/world/geotime/GeologicalPreset.cpp \
    src/world/ecosystem/EcosystemConfig.cpp \
    src/world/ecosystem/EcosystemPreset.cpp \
    src/world/erosion/ErosionConfig.cpp \
    src/world/climate/ClimateConfig.cpp \
    src/world/climate/ClimatePreset.cpp \
    src/world/climate/ClimateSeason.cpp \
    src/world/climate/ClimateWeatherState.cpp \
    src/world/climate/ClimateWeatherModifiers.cpp \
    src/world/hydrology/HydrologyConfig.cpp \
    src/world/hydrology/HydrologyFlowAlgorithm.cpp \
    src/world/hydrology/HydrologyDepressionMode.cpp \
    src/world/hydrology/HydrologyFlowDirection.cpp \
    src/world/hydrology/HydrologyChannelClass.cpp \
    src/world/hydrology/HydrologyLakeClass.cpp \
    src/world/hydrology/HydrologyWetnessClass.cpp \
    src/world/linear/LinearFeatureType.cpp \
    src/world/linear/LinearFeatureSurface.cpp \
    src/world/linear/LinearFeatureStyle.cpp \
    src/world/linear/LinearFeature.cpp \
    src/world/linear/LinearFeatureConfig.cpp \
    src/world/linear/LinearRouteRequest.cpp \
    src/world/vegetation/VegetationDensityConfig.cpp \
    src/world/environment/EnvironmentFieldConfig.cpp \
    src/world/environment/GeologicalFormationConfig.cpp \
    src/world/scenes/OpenWorldTerrainConfig.cpp \
    src/world/terrain/FibonacciTerrainParameters.cpp \
    src/core/settings/SdfWallDestructionSettings.cpp \
    src/core/settings/SdfMasonryWallDestructionSettings.cpp \
    src/core/settings/MatrixSphereSettings.cpp \
    $WEATHER_DOC_SRCS $WEATHER_STATE_SRCS \
    $SETTINGS_DOC_SRCS \
    $ANIMATION_SRCS \
    src/core/io/DocumentJson.cpp \
    src/core/math/geometry/BoundingBox.cpp \
    src/core/math/geometry/BoundingSphere.cpp \
    src/core/math/geometry/BoundingCube.cpp \
    src/core/math/geometry/Geometry.cpp \
    src/core/math/geometry/AbstractBoundingBox.cpp \
    src/core/math/Math.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    -lz \
    -o "$OUT"
"$OUT" | tee logs/human-anatomy/human_anatomy_validation_test.log
