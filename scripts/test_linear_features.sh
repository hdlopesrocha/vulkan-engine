#!/usr/bin/env bash
# Build and run the standalone CPU acceptance suite for Phase 4 terrain-aware
# roads, paths and reusable linear landscape features.
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="${TMPDIR:-/tmp}/linear_feature_test"
LOG_DIR="logs/terrain-aware-linear-features/tests"
mkdir -p "$LOG_DIR"

g++ -std=c++23 -O2 -Wall -Wextra -ffunction-sections -fdata-sections \
    -Wl,--gc-sections -I. -Ithird_party \
    tests/linear_feature_test.cpp \
    $(find src/core/memory -name '*.cpp' | sort) \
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
    src/world/linear/RoadModifiedTerrainSurface.cpp \
    src/world/linear/RoadPaintBrush.cpp \
    src/world/terrain/TerrainColumnGrid.cpp \
    src/world/vegetation/VegetationLayer.cpp \
    src/world/vegetation/VegetationProfile.cpp \
    src/world/vegetation/VegetationDensityConfig.cpp \
    src/world/vegetation/VegetationProfileCatalog.cpp \
    src/world/vegetation/VegetationDensityField.cpp \
    src/world/environment/EnvironmentalField.cpp \
    src/world/climate/ClimateConfig.cpp \
    src/world/climate/ClimatePreset.cpp \
    src/world/climate/ClimateSeason.cpp \
    src/world/climate/ClimateWeatherState.cpp \
    src/world/climate/ClimateWeatherModifiers.cpp \
    src/world/climate/ClimateField.cpp \
    src/world/hydrology/HydrologyField.cpp \
    src/world/hydrology/HydrologyConfig.cpp \
    src/world/hydrology/HydrologyFlowAlgorithm.cpp \
    src/world/hydrology/HydrologyDepressionMode.cpp \
    src/world/hydrology/HydrologyFlowDirection.cpp \
    src/world/hydrology/HydrologyChannelClass.cpp \
    src/world/hydrology/HydrologyLakeClass.cpp \
    src/world/hydrology/HydrologyWetnessClass.cpp \
    src/world/environment/EnvironmentFieldConfig.cpp \
    src/world/environment/GeologicalFormationConfig.cpp \
    src/world/environment/GeologicalFormation.cpp \
    src/world/environment/GeologicalFormationClass.cpp \
    src/world/environment/GeologicalClass.cpp \
    src/world/environment/SoilClass.cpp \
    src/world/scenes/OpenWorldTerrainConfig.cpp \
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
    src/world/environment/SurfaceFormationField.cpp \
    src/world/ecosystem/EcosystemConfig.cpp \
    src/world/ecosystem/EcosystemPreset.cpp \
    src/world/ecosystem/EcosystemSpeciesProfile.cpp \
    src/world/ecosystem/EcosystemSpeciesCatalog.cpp \
    src/world/ecosystem/EcosystemField.cpp \
    src/world/erosion/ErosionConfig.cpp \
    src/world/erosion/ErosionField.cpp \
    src/world/terrain/OpenWorldSurface.cpp \
    src/world/terrain/FibonacciTerrainParameters.cpp \
    src/world/terrain/FibonacciTerrainCurve.cpp \
    src/world/terrain/FibonacciCurveNetwork.cpp \
    src/world/terrain/FibonacciTerrainSurface.cpp \
    src/core/io/DocumentJson.cpp \
    src/core/io/JsonWriter.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/math/Perlin2D.cpp \
    src/core/math/BrushPainter.cpp \
    src/core/math/Math.cpp \
    src/core/math/geometry/Transformation.cpp \
    src/core/math/geometry/BoundingSphere.cpp \
    src/core/math/geometry/BoundingCube.cpp \
    src/core/math/geometry/BoundingBox.cpp \
    src/core/math/geometry/AbstractBoundingBox.cpp \
    src/core/math/geometry/Geometry.cpp \
    src/geometry/sdf/core/SDF.cpp \
    src/geometry/octree/OctreeNode.cpp \
    src/geometry/octree/OctreeNodePayload.cpp \
    src/geometry/octree/OctreeNodePayloadPool.cpp \
    -pthread -lstb -lz \
    -o "$OUT"

"$OUT" 2>&1 | tee "$LOG_DIR/linear_feature_test.log"
