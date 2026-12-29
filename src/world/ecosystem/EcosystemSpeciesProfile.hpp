#pragma once

#include <array>
#include <cstddef>
#include <string>

#include <glm/glm.hpp>

#include "src/world/ecosystem/EcosystemBiome.hpp"
#include "src/world/ecosystem/EcosystemStructuralLayer.hpp"
#include "src/world/environment/GeologicalClass.hpp"
#include "src/world/environment/GeologicalFormationClass.hpp"
#include "src/world/environment/SoilClass.hpp"
#include "src/world/vegetation/VegetationLayer.hpp"
#include "src/world/ecology/EcologicalDispersalMode.hpp"
#include "src/world/ecosystem/EcosystemPollinationStrategy.hpp"

// Data-driven ecological species profile for Phase 10 ecosystems. The struct
// describes environmental tolerances, structure, visual traits and
// reproduction/regeneration using logical data only; no renderer handles, GPU
// layouts or material ids are stored here. Renderer-specific choices (tree
// family / TreeSpeciesId) are explicit integer mappings kept at the seam.
struct EcosystemSpeciesProfile {
    std::string id;
    std::string displayName;
    VegetationLayer vegetationLayer = VegetationLayer::Grass;
    EcosystemStructuralLayer structuralLayer = EcosystemStructuralLayer::Ground;
    EcosystemBiome primaryBiome = EcosystemBiome::Grassland;
    // Existing renderer family mapping (0..2 for trees/small trees; -1 for
    // ground/low vegetation that has no tree impostor asset).
    int treeFamily = -1;
    // Numeric tree::TreeSpeciesId (kept as int to keep this module independent
    // of the tree generator); -1 for non-tree profiles.
    int treeSpeciesId = -1;

    // ── Ecological environmental responses ───────────────────────────────
    // Every numeric response is continuous: 0 below min / above max, 1 across
    // the preferred plateau and smooth transitions between. Units are SI/°C.
    float minTemperatureC = -12.0f;
    float preferredMinTemperatureC = 4.0f;
    float preferredMaxTemperatureC = 22.0f;
    float maxTemperatureC = 34.0f;

    float minPrecipitationMm = 80.0f;
    float preferredMinPrecipitationMm = 450.0f;
    float preferredMaxPrecipitationMm = 1400.0f;
    float maxPrecipitationMm = 2600.0f;

    float minMoisture = 0.02f;
    float preferredMinMoisture = 0.30f;
    float preferredMaxMoisture = 0.85f;
    float maxMoisture = 1.0f;

    float minElevationMeters = 0.0f;
    float preferredMinElevationMeters = 5.0f;
    float preferredMaxElevationMeters = 650.0f;
    float maxElevationMeters = 1200.0f;

    float minSlope = 0.0f;
    float preferredMinSlope = 0.0f;
    float preferredMaxSlope = 0.45f;
    float maxSlope = 1.25f;

    float minSolarExposure = 0.12f;
    float preferredMinSolarExposure = 0.42f;
    float preferredMaxSolarExposure = 1.0f;
    float maxSolarExposure = 1.0f;

    // Understory light tolerance (0..1 of open-sky light). Shade-tolerant
    // species use a low preferred light range and a high shadeTolerance.
    float minUnderstoryLight = 0.30f;
    float preferredMinUnderstoryLight = 0.58f;
    float preferredMaxUnderstoryLight = 1.0f;
    float maxUnderstoryLight = 1.0f;
    float shadeTolerance = 0.35f; // [0,1], 1 tolerates deep shade

    float minWindExposure = 0.0f;
    float preferredMinWindExposure = 0.0f;
    float preferredMaxWindExposure = 0.68f;
    float maxWindExposure = 1.0f;

    float minWaterProximity = 0.0f;
    float preferredMinWaterProximity = 0.05f;
    float preferredMaxWaterProximity = 0.62f;
    float maxWaterProximity = 1.0f;
    float floodingTolerance = 0.22f; // [0,1] tolerance to high water/flood
    float droughtTolerance = 0.40f;  // [0,1]
    float snowTolerance = 0.45f;     // [0,1]

    float minSoilFertility = 0.05f;
    float preferredMinSoilFertility = 0.28f;
    float preferredMaxSoilFertility = 0.90f;
    float maxSoilFertility = 1.0f;

    float minRockExposure = 0.0f;
    float preferredMinRockExposure = 0.0f;
    float preferredMaxRockExposure = 0.45f;
    float maxRockExposure = 0.90f;

    float minRockHardness = 0.10f;
    float preferredMinRockHardness = 0.20f;
    float preferredMaxRockHardness = 0.80f;
    float maxRockHardness = 1.0f;

    // Compatibility weights in [0,1] for discrete substrate fields; these are
    // continuous partial compatibility, never hard exclusions.
    std::array<float, static_cast<std::size_t>(GeologicalClass::Count)>
        geologicalClassWeights{{1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f}};
    std::array<float, static_cast<std::size_t>(SoilClass::Count)>
        soilClassWeights{{1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f}};
    std::array<float,
               static_cast<std::size_t>(GeologicalFormationClass::Count)>
        formationClassWeights{{1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f,
                               1.0f}};
    std::array<float, kEcosystemBiomeCount> biomeAffinities{{1.0f, 1.0f, 1.0f,
                                                             1.0f, 1.0f, 1.0f,
                                                             1.0f, 1.0f, 1.0f}};

    // ── Structural characteristics ───────────────────────────────────────
    float matureHeightMeters = 6.0f;
    float crownRadiusMeters = 1.5f;
    float trunkHeightMeters = 2.0f;
    float trunkRadiusMeters = 0.12f;
    float rootRadiusMeters = 2.0f;
    float rootDepthMeters = 0.8f;
    float typicalSpacingMeters = 3.0f;
    float ageVariation = 0.30f;
    float crownDensity = 0.55f;
    float branchDensity = 0.50f;
    float growthRate = 0.55f;
    float competitiveAbility = 0.50f;
    float waterUse = 0.35f;

    // ── Visual/seasonal characteristics ──────────────────────────────────
    bool deciduous = false;
    glm::vec3 springColor{0.28f, 0.55f, 0.18f};
    glm::vec3 summerColor{0.18f, 0.42f, 0.12f};
    glm::vec3 autumnColor{0.62f, 0.30f, 0.07f};
    glm::vec3 winterColor{0.28f, 0.30f, 0.22f};
    glm::vec3 barkColor{0.32f, 0.25f, 0.18f};
    float colorVariation = 0.25f;
    float leafSizeScale = 1.0f;
    float windResponse = 0.50f;

    // ── Reproduction and regeneration ────────────────────────────────────
    float seedProduction = 0.60f;
    float seedDispersalDistanceMeters = 35.0f;
    float germinationMinMoisture = 0.25f;
    float germinationMinTemperatureC = 3.0f;
    float germinationMaxTemperatureC = 32.0f;
    float establishmentProbability = 0.50f;
    float regenerationRate = 0.55f;
    float pioneerAffinity = 0.20f;
    float climaxAffinity = 0.30f;
    float minSuccessionStage = 0.0f;
    float preferredMinSuccessionStage = 0.0f;
    float preferredMaxSuccessionStage = 5.0f;
    float maxSuccessionStage = 5.0f;

    // Disturbance sensitivities in [0,1].
    float fireSensitivity = 0.50f;
    float windThrowRisk = 0.35f;
    float droughtSensitivity = 0.40f;

    // Density/clustering controls (coverage in [0,1]).
    float baseDensity = 0.50f;
    float maxDensity = 1.0f;
    float clustering = 0.50f;
    float preferredScaleMeters = 160.0f;

    // ── Phase 14 life-history traits (defaults preserve Phase 10) ───────
    // Long-term individual/cohort processes use these explicit data-driven
    // traits; none are renderer handles or derived runtime values.
    float maxAgeYears = 120.0f;
    float maturityAgeYears = 8.0f;
    float heightGrowthExponent = 0.65f;
    float waterRequirement = 0.50f;
    float nutrientRequirement = 0.50f;
    float litterFraction = 0.30f;
    float woodFraction = 0.45f;
    float decompositionRate = 0.08f;
    float baseMortalityRate = 0.02f;
    float stressMortalityThreshold = 0.78f;
    float resproutProbability = 0.0f;
    EcologicalDispersalMode dispersalMode = EcologicalDispersalMode::Wind;
    float seasonalGrowthAmplitude = 0.35f;

    // ── Phase 16 flowering and pollination traits (defaults preserve
    // legacy self-pollinated/no-flower behaviour for custom profiles) ────
    EcosystemPollinationStrategy pollinationStrategy =
        EcosystemPollinationStrategy::SelfPollinated;
    float floweringSeasonStart = 0.0f; // continuous year [0,1)
    float floweringSeasonEnd = 0.0f;   // inclusive end; start==end means none
    float flowerNectarProduction = 0.0f;
    float flowerPollenProduction = 0.0f;
    float flowerAttractiveness = 0.0f; // [0,1]
    float flowerSizeMeters = 0.0f;
    float fruitProduction = 1.0f;
    float pollinationDependence = 0.0f; // [0,1], used by Mixed
    glm::vec3 flowerColor{0.86f, 0.82f, 0.42f};

    bool hasFlowers() const {
        return (flowerNectarProduction > 0.0f ||
                flowerPollenProduction > 0.0f) &&
               floweringSeasonEnd > floweringSeasonStart;
    }

    // Clamps/repairs invalid or inverted ranges; idempotent.
    void sanitize();
};
