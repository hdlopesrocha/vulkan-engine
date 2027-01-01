#!/usr/bin/env bash
# Build/run the Phase 6 erosion debug-map fixture for both Open World terrain generators (14 maps + summary).
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="${TMPDIR:-/tmp}/erosion_debug_maps"
LOG_DIR="logs/landscape-evolution-erosion/debug-maps"
mkdir -p "$LOG_DIR" "$LOG_DIR/compiler"

g++ -std=c++23 -O2 -Wall -Wextra -I. -Ithird_party \
    tests/erosion_debug_maps.cpp \
    src/world/hydrology/HydrologyField.cpp \
    src/world/hydrology/HydrologyConfig.cpp \
    src/world/hydrology/HydrologyFlowAlgorithm.cpp \
    src/world/hydrology/HydrologyDepressionMode.cpp \
    src/world/hydrology/HydrologyFlowDirection.cpp \
    src/world/hydrology/HydrologyChannelClass.cpp \
    src/world/hydrology/HydrologyLakeClass.cpp \
    src/world/hydrology/HydrologyWetnessClass.cpp \
    src/world/hydrology/HydrologyRoadInteraction.cpp \
    src/world/environment/EnvironmentalField.cpp \
    src/world/climate/ClimateConfig.cpp \
    src/world/climate/ClimatePreset.cpp \
    src/world/climate/ClimateSeason.cpp \
    src/world/climate/ClimateWeatherState.cpp \
    src/world/climate/ClimateWeatherModifiers.cpp \
    src/world/climate/ClimateField.cpp \
    src/world/environment/EnvironmentFieldConfig.cpp \
    src/world/environment/GeologicalFormationConfig.cpp \
    src/world/environment/GeologicalFormation.cpp \
    src/world/environment/GeologicalFormationClass.cpp \
    src/world/environment/GeologicalClass.cpp \
    src/world/environment/SoilClass.cpp \
    src/world/terrain/TerrainColumnGrid.cpp \
    src/world/terrain/OpenWorldSurface.cpp \
    src/world/terrain/FibonacciTerrainParameters.cpp \
    src/world/terrain/FibonacciTerrainCurve.cpp \
    src/world/terrain/FibonacciCurveNetwork.cpp \
    src/world/terrain/FibonacciTerrainSurface.cpp \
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
    src/world/vegetation/VegetationLayer.cpp \
    src/world/vegetation/VegetationProfile.cpp \
    src/world/vegetation/VegetationDensityConfig.cpp \
    src/world/vegetation/VegetationProfileCatalog.cpp \
    src/world/vegetation/VegetationDensityField.cpp \
    src/core/io/DocumentJson.cpp \
    src/core/io/JsonWriter.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/math/Perlin2D.cpp \
    src/geometry/sdf/core/SDF.cpp \
    src/geometry/sdf/operations/IntersectedDistanceFunction.cpp \
    src/geometry/sdf/primitives/BoxDistanceFunction.cpp \
    src/core/math/geometry/Transformation.cpp \
    src/core/math/geometry/BoundingSphere.cpp \
    src/core/math/geometry/BoundingCube.cpp \
    src/core/math/geometry/BoundingBox.cpp \
    src/core/math/geometry/AbstractBoundingBox.cpp \
    src/core/math/geometry/Geometry.cpp \
    src/core/math/Math.cpp \
    src/world/erosion/ErosionField.cpp \
    src/world/erosion/ErodedTerrainSurface.cpp \
    -lstb -lz \
    -o "$OUT"

BASE="logs/landscape-evolution-erosion/debug-maps"
{
    "$OUT" --algorithm classic --output "$BASE/classic" "$@"
    "$OUT" --algorithm fibonacci --output "$BASE/fibonacci" "$@"
} 2>&1 | tee "$BASE/generate.log"
if command -v ffmpeg >/dev/null 2>&1; then
    for algorithm in classic fibonacci; do
        for map in original_elevation evolved_elevation erosion_depth deposition_height hydraulic_influence thermal_influence sediment_transport sediment_accumulation geological_resistance exposed_layers river_incision alluvial_deposits terrain_change resolution_region; do
            if [ -f "$BASE/$algorithm/$map.ppm" ]; then
                ffmpeg -y -v error -i "$BASE/$algorithm/$map.ppm" "$BASE/$algorithm/$map.png"
            fi
        done
    done
fi
