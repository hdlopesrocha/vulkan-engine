#pragma once

#include "src/core/io/GeoJsonValue.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/world/climate/ClimateConfig.hpp"
#include "src/world/ecosystem/EcosystemConfig.hpp"
#include "src/world/ecology/EcologicalEvolutionConfig.hpp"
#include "src/world/wildlife/WildlifeConfig.hpp"
#include "src/world/insects/InsectEcologyConfig.hpp"
#include "src/world/environment/EnvironmentFieldConfig.hpp"
#include "src/world/environment/SurfaceFormationConfig.hpp"
#include "src/world/erosion/ErosionConfig.hpp"
#include "src/world/geotime/GeologicalTimelineConfig.hpp"
#include "src/world/hydrology/HydrologyEvolutionConfig.hpp"
#include "src/world/hydrology/HydrologyConfig.hpp"
#include "src/world/linear/LinearFeatureConfig.hpp"
#include "src/world/terrain/FibonacciTerrainParameters.hpp"
#include "src/world/terrain/OpenWorldSurface.hpp"
#include "src/world/terrain/OpenWorldTerrainAlgorithm.hpp"
#include "src/world/vegetation/VegetationDensityConfig.hpp"
#include "src/world/worldgen/WorldGenesisConfig.hpp"

// Complete value snapshot consumed by the Phase 11 world generation
// coordinator. OpenWorldTerrainSettings converts its existing per-tab blocks
// into this snapshot; standalone tests and tools can construct it directly.
struct WorldGenerationConfig {
    WorldGenesisConfig genesis;
    OpenWorldTerrainAlgorithm algorithm = OpenWorldTerrainAlgorithm::ClassicFbm;
    OpenWorldSurface::Parameters classicFbm;
    FibonacciTerrainParameters fibonacci;
    EnvironmentFieldConfig environment;
    VegetationDensityConfig vegetationDensity;
    LinearFeatureConfig linearFeatures;
    HydrologyConfig hydrology;
    ClimateConfig climate;
    ErosionConfig erosion;
    GeologicalTimelineConfig geologicalTime;
    HydrologyEvolutionConfig hydrologicalEvolution;
    SurfaceFormationConfig surfaceFormation;
    EcosystemConfig ecosystem;
    EcologicalEvolutionConfig ecologicalEvolution;
    WildlifeConfig wildlife;
    InsectEcologyConfig insectEcology;
    BoundingBox bounds;
    float waterLevelMeters = 0.0f;
    float terrainTileSize = 16.0f;

    void sanitize();
    geojson::Value toJson() const;
};
