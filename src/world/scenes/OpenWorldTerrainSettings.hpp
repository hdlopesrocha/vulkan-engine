#pragma once

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/environment/EnvironmentFieldConfig.hpp"
#include "src/world/terrain/FibonacciTerrainParameters.hpp"
#include "src/world/terrain/OpenWorldSurface.hpp"
#include "src/world/terrain/OpenWorldTerrainAlgorithm.hpp"
#include "src/world/hydrology/HydrologyConfig.hpp"
#include "src/world/climate/ClimateConfig.hpp"
#include "src/world/ecosystem/EcosystemConfig.hpp"
#include "src/world/ecology/EcologicalEvolutionConfig.hpp"
#include "src/world/wildlife/WildlifeConfig.hpp"
#include "src/world/insects/InsectEcologyConfig.hpp"
#include "src/world/environment/SurfaceFormationConfig.hpp"
#include "src/world/worldgen/WorldGenesisConfig.hpp"
#include "src/world/geotime/GeologicalTimelineConfig.hpp"
#include "src/world/hydrology/HydrologyEvolutionConfig.hpp"
#include "src/world/erosion/ErosionConfig.hpp"
#include "src/world/linear/LinearFeatureConfig.hpp"
#include "src/world/vegetation/VegetationDensityConfig.hpp"

struct WorldGenerationConfig;

// Per-Open-World-scene terrain selection and independent parameter blocks.
// The default constructor initializes ClassicFbm from
// OpenWorldTerrainConfig::terrainParameters() and FibonacciCurves from
// OpenWorldTerrainConfig::fibonacciParameters(), so Classic fBM remains the
// default and existing Open World terrain is unchanged. Editing one algorithm
// block or the environment field block never modifies the others.
struct OpenWorldTerrainSettings {
    OpenWorldTerrainAlgorithm algorithm = OpenWorldTerrainAlgorithm::ClassicFbm;
    OpenWorldSurface::Parameters classicFbm;
    FibonacciTerrainParameters fibonacci;
    EnvironmentFieldConfig environment;
    // Optional Phase 3 environmental vegetation density distribution. Disabled
    // by default so existing material-driven vegetation behavior is unchanged.
    VegetationDensityConfig vegetationDensity;
    // Optional Phase 4 terrain-aware roads/paths linear features. Disabled by
    // default so existing terrain/SDF/vegetation behavior is unchanged.
    LinearFeatureConfig linearFeatures;
    // Optional Phase 5 terrain-aware hydrology (watersheds, rivers, lakes,
    // wetlands). Disabled by default so existing water/SDF/vegetation behavior
    // is unchanged.
    HydrologyConfig hydrology;
    // Optional Phase 8 deterministic spatial climate/weather/seasonal system.
    // Disabled by default so existing Open World behavior is unchanged.
    ClimateConfig climate;
    // Optional Phase 6 deterministic landscape evolution / erosion model.
    // Disabled by default so the original terrain behavior is preserved.
    ErosionConfig erosion;
    // Optional Phase 10 deterministic ecosystem / emergent biome model.
    // Disabled by default so existing vegetation/rendering behavior is exact.
    EcosystemConfig ecosystem;
    // Optional Phase 14 persistent long-term ecological evolution. Disabled by
    // default for exact legacy behavior.
    EcologicalEvolutionConfig ecologicalEvolution;
    // Optional Phase 15 persistent wildlife and animal ecosystem simulation.
    // Disabled by default for exact legacy behavior.
    WildlifeConfig wildlife;
    // Optional Phase 16 persistent insect/pollinator/soil/fungal ecology.
    // Disabled by default for exact legacy behavior.
    InsectEcologyConfig insectEcology;
    // Optional Phase 11 world-generation orchestration and surface formation.
    // Both default disabled so existing scenes keep exact legacy behavior.
    WorldGenesisConfig worldGenesis;
    SurfaceFormationConfig surfaceFormation;
    // Optional Phase 12 geological time machine timeline/history. Disabled by
    // default for exact legacy terrain parity.
    GeologicalTimelineConfig geologicalTime;
    // Optional Phase 13 dynamic hydrological landscape evolution. Disabled by
    // default for exact legacy parity.
    HydrologyEvolutionConfig hydrologicalEvolution;

    OpenWorldTerrainSettings();

    // Clamps/repairs non-finite or out-of-range values in all blocks without
    // altering valid defaults. FibonacciCurves is validated independently.
    void sanitize();

    // `.vkscene` terrainConfiguration JSON codec. Read applies any present
    // fields over the current defaults, then sanitizes; Write emits both
    // independent algorithm blocks and the optional environment field block
    // deterministically.
    void readConfiguration(const geojson::Value& node);
    geojson::Value writeConfiguration() const;

    // Builds the complete value snapshot consumed by the Phase 11 coordinator.
    WorldGenerationConfig toWorldGenerationConfig() const;
};

struct WorldGenerationConfig;
