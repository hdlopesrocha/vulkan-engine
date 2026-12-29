#pragma once

#include <cstddef>
#include <memory>

#include "src/core/math/HeightFunction.hpp"
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include "src/world/climate/ClimateField.hpp"
#include "src/world/ecosystem/EcosystemField.hpp"
#include "src/world/ecology/EcologicalWorld.hpp"
#include "src/world/ecology/EcologicalRenderSnapshot.hpp"
#include "src/world/wildlife/WildlifeRenderSnapshot.hpp"
#include "src/world/wildlife/WildlifeWorld.hpp"
#include "src/world/insects/InsectEcologyWorld.hpp"
#include "src/world/insects/InsectRenderSnapshot.hpp"
#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/environment/SurfaceFormationField.hpp"
#include "src/world/erosion/ErodedTerrainSurface.hpp"
#include "src/world/erosion/ErosionField.hpp"
#include "src/world/geotime/GeologicalEvolutionResult.hpp"
#include "src/world/geotime/GeologicalEvolvedTerrainSurface.hpp"
#include "src/world/hydrology/HydrologyEvolutionResult.hpp"
#include "src/world/hydrology/HydrologyEvolvedTerrainSurface.hpp"
#include "src/world/hydrology/HydrologyField.hpp"
#include "src/world/linear/LinearFeatureNetwork.hpp"
#include "src/world/linear/RoadModifiedTerrainSurface.hpp"
#include "src/world/terrain/GeologicalTerrainSurface.hpp"
#include "src/world/vegetation/VegetationDensityField.hpp"
#include "src/world/worldgen/WorldEnvironmentPreparation.hpp"
#include "src/world/worldgen/WorldGenerationConfig.hpp"
#include "src/world/worldgen/WorldGenerationManifest.hpp"

// Coherent bundle of generated world data shared by the coordinator, cache,
// Open World scene and debug/chunk samplers. All fields are read-only after
// publication; the coordinator builds into a fresh bundle and only publishes
// it when every dependency is satisfied.
struct WorldGenerationData {
    bool valid = false;
    WorldGenerationConfig config;
    WorldGenerationManifest manifest;

    // Terrain surfaces (base -> geological -> eroded -> road-modified/final).
    std::shared_ptr<const HeightFunction> baseHeightSurface;
    std::shared_ptr<const SignedDistanceFunction> baseDistanceSurface;
    std::shared_ptr<const GeologicalTerrainSurface> geologicalSurface;
    std::shared_ptr<const ErodedTerrainSurface> erodedSurface;
    std::shared_ptr<const RoadModifiedTerrainSurface> roadSurface;
    std::shared_ptr<const HeightFunction> finalHeightSurface;
    std::shared_ptr<const SignedDistanceFunction> finalDistanceSurface;

    // Existing generation fields. environmentField is mutable during the
    // staged build so climate/hydrology can attach; consumers treat it as
    // read-only after publication.
    std::shared_ptr<EnvironmentalField> environmentField;
    std::shared_ptr<const ClimateField> climateField;
    std::shared_ptr<const HydrologyField> hydrologyField;
    std::shared_ptr<const HydrologyField> preErosionHydrology;
    std::shared_ptr<const ErosionField> erosionField;
    std::shared_ptr<const SurfaceFormationField> surfaceFormationField;
    std::shared_ptr<const EcosystemField> ecosystemField;
    std::shared_ptr<EcologicalWorld> ecologicalWorld;
    std::shared_ptr<const EcologicalRenderSnapshot> ecologicalRenderSnapshot;
    std::shared_ptr<WildlifeWorld> wildlifeWorld;
    std::shared_ptr<const WildlifeRenderSnapshot> wildlifeRenderSnapshot;
    std::shared_ptr<InsectEcologyWorld> insectEcologyWorld;
    std::shared_ptr<const InsectRenderSnapshot> insectRenderSnapshot;
    std::shared_ptr<const VegetationDensityField> vegetationDensityField;
    std::shared_ptr<const LinearFeatureNetwork> linearFeatures;
    std::shared_ptr<const GeologicalEvolutionResult> geologicalEvolution;
    std::shared_ptr<const GeologicalEvolvedTerrainSurface>
        geologicalEvolvedSurface;
    std::shared_ptr<const HydrologyEvolutionResult> hydrologicalEvolution;
    std::shared_ptr<const HydrologyEvolvedTerrainSurface>
        hydrologicalEvolvedSurface;
    float effectiveWaterLevelMeters = 0.0f;
    WorldEnvironmentPreparation environmentPreparation;

    std::size_t memoryBytes() const;
};
