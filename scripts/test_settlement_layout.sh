#!/usr/bin/env bash
# CPU contract test for TASK A4 settlement site, plot and street-front
# orchestration (area/block/frontage/terrain/plots/sites/root grouping).
# Vulkan-free. Usage: scripts/test_settlement_layout.sh
set -euo pipefail
cd "$(dirname "$0")/.."

mkdir -p logs/historical-city-task05/tests
OUT="${TMPDIR:-/tmp}/settlement_layout_test"
SETTINGS_DOC_SRCS="$(find src/core/settings/document -name '*.cpp' | sort) src/world/weather/VolumetricSunlightSettings.cpp"
SDF_SRCS=$(find src/geometry/sdf -name '*.cpp' | sort)
OCTREE_SRCS=$(find src/geometry/octree -maxdepth 1 -name '*.cpp' | sort)
TERRAIN_SRCS=$(find src/geometry/octree/terrain -maxdepth 1 -name '*.cpp' | sort)
MATH_SRCS=$(find src/core/math -maxdepth 1 -name '*.cpp' | sort)
GEOM_SRCS=$(find src/core/math/geometry -maxdepth 1 -name '*.cpp' | sort)

g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    $SETTINGS_DOC_SRCS \
    $(find src/core/memory -name '*.cpp' | sort) \
    $(find src/world/history -name '*.cpp' | sort) \
    $(find src/world/civilizations -name '*.cpp' ! -name '*LabScene.cpp' | sort) \
    tests/settlement_layout_test.cpp \
    src/world/linear/LinearFeatureType.cpp \
    src/world/linear/LinearFeatureSurface.cpp \
    src/world/linear/LinearFeatureStyle.cpp \
    src/world/linear/LinearFeature.cpp \
    src/world/linear/LinearFeatureConfig.cpp \
    src/world/linear/LinearRouteRequest.cpp \
    src/world/linear/LinearFeatureCurve.cpp \
    src/world/linear/LinearFeatureVerticalProfile.cpp \
    src/world/linear/LinearRoutePlanner.cpp \
    src/world/linear/LinearFeatureNetwork.cpp \
    src/world/linear/LinearFeatureMaterialResolver.cpp \
    src/world/linear/RoadPaintBrush.cpp \
    src/world/environment/EnvironmentalField.cpp \
    src/world/climate/ClimateField.cpp \
    src/world/environment/GeologicalFormation.cpp \
    src/world/environment/GeologicalFormationClass.cpp \
    src/world/environment/GeologicalClass.cpp \
    src/world/environment/SoilClass.cpp \
    src/world/hydrology/HydrologyField.cpp \
    src/core/math/Perlin2D.cpp \
    src/core/math/BrushPainter.cpp \
    src/geometry/sdf/core/SDF.cpp \
    src/world/landmarks/document/ModelDocument.cpp \
    src/world/landmarks/document/ModelDocumentLibrary.cpp \
    src/core/io/DocumentJson.cpp \
    src/core/math/geometry/BoundingBox.cpp \
    src/core/math/geometry/BoundingSphere.cpp \
    src/core/math/geometry/BoundingCube.cpp \
    src/core/math/geometry/Geometry.cpp \
    src/core/math/geometry/AbstractBoundingBox.cpp \
    src/core/math/Math.cpp \
    src/world/scenes/document/SceneDocumentCamera.cpp \
    src/world/scenes/document/SceneDocumentLight.cpp \
    src/world/scenes/document/SceneDocumentLayer.cpp \
    src/world/scenes/document/SceneDocument.cpp \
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
    src/world/vegetation/VegetationDensityConfig.cpp \
    src/world/environment/EnvironmentFieldConfig.cpp \
    src/world/environment/GeologicalFormationConfig.cpp \
    src/world/scenes/OpenWorldTerrainConfig.cpp \
    src/world/terrain/FibonacciTerrainParameters.cpp \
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
    src/geometry/brushes/brush/SimpleBrush.cpp \
    src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.cpp \
    $SDF_SRCS $OCTREE_SRCS $TERRAIN_SRCS $MATH_SRCS $GEOM_SRCS \
    src/core/animation/AnimationAsset.cpp \
    src/core/animation/AnimationAssetManifest.cpp \
    src/core/animation/AnimationJson.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    src/core/io/FileReader.cpp \
    -Wl,--allow-multiple-definition \
    -lstb -lz -lpthread \
    -o "$OUT"

"$OUT" | tee logs/historical-city-task05/tests/settlement_layout_test.log
