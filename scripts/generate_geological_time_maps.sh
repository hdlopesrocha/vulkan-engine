#!/usr/bin/env bash
# Build and run the Phase 12 geological time diagnostic maps and cross-sections.
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="${TMPDIR:-/tmp}/geological_time_debug_maps"
LOG_DIR="logs/geological-time-machine/geological-maps"
mkdir -p "$LOG_DIR"

g++ -std=c++23 -O2 -Wall -Wextra -pthread -I. -Ithird_party \
    tests/geological_time_debug_maps.cpp \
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
    src/world/ecosystem/EcosystemConfig.cpp \
    src/world/ecosystem/EcosystemPreset.cpp \
    src/world/ecosystem/EcosystemSpeciesProfile.cpp \
    src/world/ecosystem/EcosystemSpeciesCatalog.cpp \
    src/world/ecosystem/EcosystemField.cpp \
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
    src/world/terrain/GeologicalTerrainSurface.cpp \
    src/world/erosion/ErodedTerrainSurface.cpp \
    src/world/linear/RoadModifiedTerrainSurface.cpp \
    src/world/worldgen/WorldGenerationStage.cpp \
    src/world/worldgen/WorldGenerationSeed.cpp \
    src/world/worldgen/WorldGenerationDependencyGraph.cpp \
    src/world/worldgen/WorldGenerationChunkGrid.cpp \
    src/world/worldgen/WorldGenerationManifest.cpp \
    src/world/worldgen/WorldIdentity.cpp \
    src/world/worldgen/WorldGenerationData.cpp \
    src/world/worldgen/WorldChunkSampler.cpp \
    src/world/worldgen/WorldGenerationCache.cpp \
    src/world/worldgen/WorldGenerationCoordinator.cpp \
    src/world/worldgen/WorldGenesisConfig.cpp \
    src/world/worldgen/WorldGenerationQuality.cpp \
    src/world/worldgen/WorldGenerationConfig.cpp \
    src/world/ecology/EcologicalEvolutionConfig.cpp \
    src/world/ecology/EcologicalWorld.cpp \
    src/world/wildlife/WildlifeConfig.cpp \
    src/world/wildlife/WildlifeSpeciesProfile.cpp \
    src/world/wildlife/WildlifeSpeciesCatalog.cpp \
    src/world/wildlife/WildlifeSpatialGrid.cpp \
    src/world/wildlife/WildlifeWorld.cpp \
    src/world/wildlife/WildlifeRenderSnapshot.cpp \
    src/world/wildlife/WildlifeDebugMap.cpp \
    src/world/insects/InsectEcologyConfig.cpp \
    src/world/insects/InvertebrateSpeciesProfile.cpp \
    src/world/insects/InvertebrateSpeciesCatalog.cpp \
    src/world/insects/InsectEcologyWorld.cpp \
    src/world/insects/InsectRenderSnapshot.cpp \
    src/world/insects/InsectDebugMap.cpp \
    src/world/ecology/EcologicalRenderSnapshot.cpp \
    src/world/hydrology/HydrologyEvolutionConfig.cpp \
    src/world/hydrology/HydrologyLandscapePreset.cpp \
    src/world/hydrology/HydrologyEvolutionField.cpp \
    src/world/hydrology/HydrologyEvolutionSimulator.cpp \
    src/world/hydrology/HydrologyEvolvedTerrainSurface.cpp \
    src/world/hydrology/HydrologyEvolutionDebugMap.cpp \
    src/world/environment/SurfaceFormationConfig.cpp \
    src/world/environment/SurfaceFormationField.cpp \
    src/world/erosion/ErosionConfig.cpp \
    src/world/erosion/ErosionField.cpp \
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
    src/world/geotime/GeologicalTime.cpp \
    src/world/geotime/GeologicalEventType.cpp \
    src/world/geotime/GeologicalSpatialInfluence.cpp \
    src/world/geotime/GeologicalEvent.cpp \
    src/world/geotime/GeologicalTimelineConfig.cpp \
    src/world/geotime/GeologicalPreset.cpp \
    src/world/geotime/GeologicalFold.cpp \
    src/world/geotime/GeologicalFault.cpp \
    src/world/geotime/GeologicalEventRecord.cpp \
    src/world/geotime/GeologicalState.cpp \
    src/world/geotime/GeologicalStateComparison.cpp \
    src/world/geotime/GeologicalEvolvedTerrainSurface.cpp \
    src/world/geotime/GeologicalCrossSection.cpp \
    src/world/geotime/GeologicalDebugMap.cpp \
    src/world/geotime/GeologicalTimeMachine.cpp \
    src/world/geotime/GeologicalRockType.cpp \
    src/world/geotime/GeologicalRockCatalog.cpp \
    src/world/geotime/GeologicalWeatheringModel.cpp \
    src/core/memory/MemoryCategory.cpp \
    src/core/memory/MemorySubsystem.cpp \
    src/core/memory/MemoryRegionId.cpp \
    src/core/memory/MemoryPressureLevel.cpp \
    src/core/memory/MemoryAllocationOutcome.cpp \
    src/core/memory/MemoryRequestPriority.cpp \
    src/core/memory/HostMemoryInfo.cpp \
    src/core/memory/MemoryBudgetConfig.cpp \
    src/core/memory/MemoryAccounting.cpp \
    src/core/memory/MemoryReservation.cpp \
    src/core/memory/GpuResourceKind.cpp \
    src/core/memory/GpuMemoryAccounting.cpp \
    src/core/memory/MemoryRegionResidency.cpp \
    src/core/memory/MemoryBudgetController.cpp \
    src/core/memory/MemoryDiagnostics.cpp \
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
    -lstb -lz \
    -o "$OUT"

BASE="logs/geological-time-machine/geological-maps"
mkdir -p "$BASE"
for preset in ancient-mountain-range glacial-alpine-landscape volcanic-region coastal-landscape; do
    "$OUT" --preset "$preset" --output "$BASE/$preset" --size 384 "$@"
done 2>&1 | tee "$BASE/generate.log"
if command -v ffmpeg >/dev/null 2>&1; then
    for preset in ancient-mountain-range glacial-alpine-landscape volcanic-region coastal-landscape; do
        for map in elevation tectonic_uplift tectonic_subsidence folding faulting erosion_depth deposition_thickness sediment_thickness weathering strata_age surface_material glacier_extent glacier_thickness coastal_erosion coastal_deposition volcanic_deposit sea_level_shoreline resistance cross_section; do
            if [ -f "$BASE/$preset/$map.ppm" ]; then
                ffmpeg -y -v error -i "$BASE/$preset/$map.ppm" "$BASE/$preset/$map.png"
            fi
        done
    done
fi
