#include "src/world/ecosystem/EcosystemSpeciesCatalog.hpp"

#include <array>

#include "src/world/trees/species/TreeSpeciesId.hpp"

namespace {

using GeoArray = std::array<float,
                            static_cast<std::size_t>(GeologicalClass::Count)>;
using SoilArray = std::array<float,
                            static_cast<std::size_t>(SoilClass::Count)>;
using FormationArray =
    std::array<float,
               static_cast<std::size_t>(GeologicalFormationClass::Count)>;
using BiomeArray = std::array<float, kEcosystemBiomeCount>;

GeoArray geo(float unknown, float rock, float sedimentary, float soil,
             float sand, float gravel, float alluvial) {
    return {{unknown, rock, sedimentary, soil, sand, gravel, alluvial}};
}

SoilArray soil(float bedrock, float thin, float sandy, float gravelly,
               float alluvial, float loam) {
    return {{bedrock, thin, sandy, gravelly, alluvial, loam}};
}

FormationArray formation(float unknown, float lowland, float basin,
                         float mountain, float ridge, float escarpment,
                         float valley, float strata) {
    return {{unknown, lowland, basin, mountain, ridge, escarpment, valley,
             strata}};
}

BiomeArray biomes(float med, float temperate, float conifer, float alpine,
                  float grass, float shrub, float riparian, float wetland,
                  float arid) {
    return {{med, temperate, conifer, alpine, grass, shrub, riparian, wetland,
             arid}};
}

EcosystemSpeciesProfile baseProfile() { return EcosystemSpeciesProfile{}; }

std::vector<EcosystemSpeciesProfile> buildCatalog() {
    std::vector<EcosystemSpeciesProfile> profiles;

    // 1. Mediterranean cork-oak woodland over dry, warm, base-rich slopes.
    EcosystemSpeciesProfile cork = baseProfile();
    cork.id = "mediterranean_cork_oak";
    cork.displayName = "Mediterranean Cork Oak";
    cork.vegetationLayer = VegetationLayer::Tree;
    cork.structuralLayer = EcosystemStructuralLayer::Canopy;
    cork.primaryBiome = EcosystemBiome::MediterraneanWoodland;
    cork.treeFamily = 0;
    cork.treeSpeciesId = static_cast<int>(tree::TreeSpeciesId::CorkOak);
    cork.minTemperatureC = 2.0f;
    cork.preferredMinTemperatureC = 12.0f;
    cork.preferredMaxTemperatureC = 25.0f;
    cork.maxTemperatureC = 36.0f;
    cork.minPrecipitationMm = 180.0f;
    cork.preferredMinPrecipitationMm = 450.0f;
    cork.preferredMaxPrecipitationMm = 1000.0f;
    cork.maxPrecipitationMm = 1600.0f;
    cork.minMoisture = 0.08f;
    cork.preferredMinMoisture = 0.28f;
    cork.preferredMaxMoisture = 0.62f;
    cork.maxMoisture = 0.85f;
    cork.minElevationMeters = 0.0f;
    cork.preferredMinElevationMeters = 15.0f;
    cork.preferredMaxElevationMeters = 350.0f;
    cork.maxElevationMeters = 700.0f;
    cork.minSlope = 0.0f;
    cork.preferredMinSlope = 0.0f;
    cork.preferredMaxSlope = 0.38f;
    cork.maxSlope = 0.85f;
    cork.minSolarExposure = 0.25f;
    cork.preferredMinSolarExposure = 0.55f;
    cork.preferredMaxSolarExposure = 1.0f;
    cork.maxSolarExposure = 1.0f;
    cork.minUnderstoryLight = 0.30f;
    cork.preferredMinUnderstoryLight = 0.55f;
    cork.preferredMaxUnderstoryLight = 1.0f;
    cork.maxUnderstoryLight = 1.0f;
    cork.shadeTolerance = 0.32f;
    cork.minWindExposure = 0.02f;
    cork.preferredMinWindExposure = 0.0f;
    cork.preferredMaxWindExposure = 0.62f;
    cork.maxWindExposure = 0.90f;
    cork.minWaterProximity = 0.0f;
    cork.preferredMinWaterProximity = 0.04f;
    cork.preferredMaxWaterProximity = 0.50f;
    cork.maxWaterProximity = 0.85f;
    cork.floodingTolerance = 0.18f;
    cork.droughtTolerance = 0.82f;
    cork.snowTolerance = 0.35f;
    cork.minSoilFertility = 0.12f;
    cork.preferredMinSoilFertility = 0.32f;
    cork.preferredMaxSoilFertility = 0.86f;
    cork.maxSoilFertility = 1.0f;
    cork.minRockExposure = 0.0f;
    cork.preferredMinRockExposure = 0.0f;
    cork.preferredMaxRockExposure = 0.42f;
    cork.maxRockExposure = 0.82f;
    cork.geologicalClassWeights =
        geo(0.80f, 0.18f, 0.65f, 1.0f, 0.50f, 0.38f, 0.82f);
    cork.soilClassWeights =
        soil(0.08f, 0.58f, 0.40f, 0.32f, 0.86f, 0.92f);
    cork.formationClassWeights =
        formation(0.80f, 0.95f, 0.82f, 0.42f, 0.34f, 0.26f, 0.92f, 0.78f);
    cork.biomeAffinities =
        biomes(0.98f, 0.46f, 0.22f, 0.08f, 0.18f, 0.55f, 0.24f, 0.10f, 0.46f);
    cork.matureHeightMeters = 17.0f;
    cork.crownRadiusMeters = 7.0f;
    cork.trunkHeightMeters = 5.0f;
    cork.trunkRadiusMeters = 0.42f;
    cork.rootRadiusMeters = 8.0f;
    cork.rootDepthMeters = 2.4f;
    cork.typicalSpacingMeters = 9.5f;
    cork.ageVariation = 0.35f;
    cork.crownDensity = 0.68f;
    cork.branchDensity = 0.58f;
    cork.growthRate = 0.55f;
    cork.competitiveAbility = 0.62f;
    cork.waterUse = 0.45f;
    cork.deciduous = false;
    cork.springColor = {0.24f, 0.46f, 0.16f};
    cork.summerColor = {0.18f, 0.36f, 0.12f};
    cork.autumnColor = {0.34f, 0.38f, 0.16f};
    cork.winterColor = {0.22f, 0.31f, 0.16f};
    cork.barkColor = {0.34f, 0.29f, 0.24f};
    cork.colorVariation = 0.28f;
    cork.leafSizeScale = 0.85f;
    cork.windResponse = 0.55f;
    cork.seedProduction = 0.68f;
    cork.seedDispersalDistanceMeters = 45.0f;
    cork.germinationMinMoisture = 0.22f;
    cork.germinationMinTemperatureC = 8.0f;
    cork.germinationMaxTemperatureC = 32.0f;
    cork.establishmentProbability = 0.58f;
    cork.regenerationRate = 0.55f;
    cork.pioneerAffinity = 0.12f;
    cork.climaxAffinity = 0.72f;
    cork.minSuccessionStage = 2.0f;
    cork.preferredMinSuccessionStage = 3.4f;
    cork.preferredMaxSuccessionStage = 5.0f;
    cork.maxSuccessionStage = 5.0f;
    cork.fireSensitivity = 0.55f;
    cork.windThrowRisk = 0.32f;
    cork.droughtSensitivity = 0.28f;
    cork.baseDensity = 0.72f;
    cork.maxDensity = 1.0f;
    cork.clustering = 0.58f;
    cork.preferredScaleMeters = 210.0f;
    cork.sanitize();
    profiles.push_back(cork);

    // 2. Temperate broadleaf oak in mesic mixed forests.
    EcosystemSpeciesProfile oak = baseProfile();
    oak.id = "temperate_broadleaf_oak";
    oak.displayName = "Temperate Broadleaf Oak";
    oak.vegetationLayer = VegetationLayer::Tree;
    oak.structuralLayer = EcosystemStructuralLayer::Emergent;
    oak.primaryBiome = EcosystemBiome::TemperateMixedForest;
    oak.treeFamily = 1;
    oak.treeSpeciesId =
        static_cast<int>(tree::TreeSpeciesId::PedunculateOak);
    oak.minTemperatureC = -8.0f;
    oak.preferredMinTemperatureC = 6.0f;
    oak.preferredMaxTemperatureC = 21.0f;
    oak.maxTemperatureC = 31.0f;
    oak.minPrecipitationMm = 320.0f;
    oak.preferredMinPrecipitationMm = 650.0f;
    oak.preferredMaxPrecipitationMm = 1500.0f;
    oak.maxPrecipitationMm = 2300.0f;
    oak.minMoisture = 0.22f;
    oak.preferredMinMoisture = 0.42f;
    oak.preferredMaxMoisture = 0.86f;
    oak.maxMoisture = 1.0f;
    oak.minElevationMeters = 0.0f;
    oak.preferredMinElevationMeters = 10.0f;
    oak.preferredMaxElevationMeters = 650.0f;
    oak.maxElevationMeters = 1200.0f;
    oak.minSlope = 0.0f;
    oak.preferredMinSlope = 0.0f;
    oak.preferredMaxSlope = 0.42f;
    oak.maxSlope = 0.95f;
    oak.minSolarExposure = 0.18f;
    oak.preferredMinSolarExposure = 0.42f;
    oak.preferredMaxSolarExposure = 0.95f;
    oak.maxSolarExposure = 1.0f;
    oak.minUnderstoryLight = 0.22f;
    oak.preferredMinUnderstoryLight = 0.45f;
    oak.preferredMaxUnderstoryLight = 1.0f;
    oak.maxUnderstoryLight = 1.0f;
    oak.shadeTolerance = 0.55f;
    oak.minWindExposure = 0.0f;
    oak.preferredMinWindExposure = 0.0f;
    oak.preferredMaxWindExposure = 0.62f;
    oak.maxWindExposure = 0.92f;
    oak.minWaterProximity = 0.0f;
    oak.preferredMinWaterProximity = 0.08f;
    oak.preferredMaxWaterProximity = 0.62f;
    oak.maxWaterProximity = 0.92f;
    oak.floodingTolerance = 0.28f;
    oak.droughtTolerance = 0.42f;
    oak.snowTolerance = 0.65f;
    oak.minSoilFertility = 0.18f;
    oak.preferredMinSoilFertility = 0.45f;
    oak.preferredMaxSoilFertility = 0.95f;
    oak.maxSoilFertility = 1.0f;
    oak.minRockExposure = 0.0f;
    oak.preferredMinRockExposure = 0.0f;
    oak.preferredMaxRockExposure = 0.30f;
    oak.maxRockExposure = 0.68f;
    oak.geologicalClassWeights =
        geo(0.75f, 0.08f, 0.70f, 1.0f, 0.42f, 0.30f, 0.95f);
    oak.soilClassWeights =
        soil(0.04f, 0.55f, 0.45f, 0.28f, 0.95f, 1.0f);
    oak.formationClassWeights =
        formation(0.78f, 1.0f, 0.95f, 0.45f, 0.42f, 0.30f, 0.98f, 0.72f);
    oak.biomeAffinities =
        biomes(0.40f, 0.98f, 0.42f, 0.12f, 0.32f, 0.32f, 0.62f, 0.30f, 0.10f);
    oak.matureHeightMeters = 23.0f;
    oak.crownRadiusMeters = 8.5f;
    oak.trunkHeightMeters = 7.0f;
    oak.trunkRadiusMeters = 0.55f;
    oak.rootRadiusMeters = 9.0f;
    oak.rootDepthMeters = 2.8f;
    oak.typicalSpacingMeters = 9.0f;
    oak.ageVariation = 0.40f;
    oak.crownDensity = 0.80f;
    oak.branchDensity = 0.65f;
    oak.growthRate = 0.66f;
    oak.competitiveAbility = 0.72f;
    oak.waterUse = 0.62f;
    oak.deciduous = true;
    oak.springColor = {0.30f, 0.58f, 0.16f};
    oak.summerColor = {0.16f, 0.42f, 0.11f};
    oak.autumnColor = {0.68f, 0.34f, 0.07f};
    oak.winterColor = {0.30f, 0.27f, 0.21f};
    oak.barkColor = {0.28f, 0.23f, 0.18f};
    oak.colorVariation = 0.35f;
    oak.leafSizeScale = 1.0f;
    oak.windResponse = 0.65f;
    oak.seedProduction = 0.82f;
    oak.seedDispersalDistanceMeters = 55.0f;
    oak.germinationMinMoisture = 0.30f;
    oak.germinationMinTemperatureC = 4.0f;
    oak.germinationMaxTemperatureC = 30.0f;
    oak.establishmentProbability = 0.68f;
    oak.regenerationRate = 0.68f;
    oak.pioneerAffinity = 0.10f;
    oak.climaxAffinity = 0.82f;
    oak.minSuccessionStage = 1.8f;
    oak.preferredMinSuccessionStage = 3.2f;
    oak.preferredMaxSuccessionStage = 5.0f;
    oak.maxSuccessionStage = 5.0f;
    oak.fireSensitivity = 0.42f;
    oak.windThrowRisk = 0.40f;
    oak.droughtSensitivity = 0.45f;
    oak.baseDensity = 0.78f;
    oak.maxDensity = 1.0f;
    oak.clustering = 0.52f;
    oak.preferredScaleMeters = 230.0f;
    oak.sanitize();
    profiles.push_back(oak);

    // 3. Montane conifer on cooler, drier and wind-exposed ground.
    EcosystemSpeciesProfile pine = baseProfile();
    pine.id = "montane_conifer";
    pine.displayName = "Montane Maritime Pine";
    pine.vegetationLayer = VegetationLayer::Tree;
    pine.structuralLayer = EcosystemStructuralLayer::Canopy;
    pine.primaryBiome = EcosystemBiome::ConiferousForest;
    pine.treeFamily = 2;
    pine.treeSpeciesId =
        static_cast<int>(tree::TreeSpeciesId::MaritimePine);
    pine.minTemperatureC = -14.0f;
    pine.preferredMinTemperatureC = 0.0f;
    pine.preferredMaxTemperatureC = 18.0f;
    pine.maxTemperatureC = 28.0f;
    pine.minPrecipitationMm = 180.0f;
    pine.preferredMinPrecipitationMm = 380.0f;
    pine.preferredMaxPrecipitationMm = 1150.0f;
    pine.maxPrecipitationMm = 1800.0f;
    pine.minMoisture = 0.10f;
    pine.preferredMinMoisture = 0.22f;
    pine.preferredMaxMoisture = 0.60f;
    pine.maxMoisture = 0.88f;
    pine.minElevationMeters = 30.0f;
    pine.preferredMinElevationMeters = 150.0f;
    pine.preferredMaxElevationMeters = 1050.0f;
    pine.maxElevationMeters = 1550.0f;
    pine.minSlope = 0.0f;
    pine.preferredMinSlope = 0.0f;
    pine.preferredMaxSlope = 0.58f;
    pine.maxSlope = 1.15f;
    pine.minSolarExposure = 0.22f;
    pine.preferredMinSolarExposure = 0.45f;
    pine.preferredMaxSolarExposure = 1.0f;
    pine.maxSolarExposure = 1.0f;
    pine.minUnderstoryLight = 0.28f;
    pine.preferredMinUnderstoryLight = 0.55f;
    pine.preferredMaxUnderstoryLight = 1.0f;
    pine.maxUnderstoryLight = 1.0f;
    pine.shadeTolerance = 0.22f;
    pine.minWindExposure = 0.05f;
    pine.preferredMinWindExposure = 0.0f;
    pine.preferredMaxWindExposure = 0.82f;
    pine.maxWindExposure = 1.0f;
    pine.minWaterProximity = 0.0f;
    pine.preferredMinWaterProximity = 0.02f;
    pine.preferredMaxWaterProximity = 0.42f;
    pine.maxWaterProximity = 0.78f;
    pine.floodingTolerance = 0.08f;
    pine.droughtTolerance = 0.68f;
    pine.snowTolerance = 0.85f;
    pine.minSoilFertility = 0.06f;
    pine.preferredMinSoilFertility = 0.20f;
    pine.preferredMaxSoilFertility = 0.72f;
    pine.maxSoilFertility = 0.95f;
    pine.minRockExposure = 0.0f;
    pine.preferredMinRockExposure = 0.0f;
    pine.preferredMaxRockExposure = 0.58f;
    pine.maxRockExposure = 0.95f;
    pine.geologicalClassWeights =
        geo(0.78f, 0.62f, 0.80f, 0.62f, 0.42f, 0.74f, 0.34f);
    pine.soilClassWeights =
        soil(0.22f, 0.80f, 0.58f, 0.82f, 0.34f, 0.66f);
    pine.formationClassWeights =
        formation(0.78f, 0.45f, 0.30f, 0.98f, 1.0f, 0.76f, 0.42f, 0.84f);
    pine.biomeAffinities =
        biomes(0.48f, 0.40f, 0.98f, 0.72f, 0.10f, 0.28f, 0.16f, 0.06f, 0.30f);
    pine.matureHeightMeters = 20.0f;
    pine.crownRadiusMeters = 5.2f;
    pine.trunkHeightMeters = 8.0f;
    pine.trunkRadiusMeters = 0.48f;
    pine.rootRadiusMeters = 6.5f;
    pine.rootDepthMeters = 2.1f;
    pine.typicalSpacingMeters = 7.8f;
    pine.ageVariation = 0.38f;
    pine.crownDensity = 0.62f;
    pine.branchDensity = 0.55f;
    pine.growthRate = 0.58f;
    pine.competitiveAbility = 0.68f;
    pine.waterUse = 0.42f;
    pine.deciduous = false;
    pine.springColor = {0.16f, 0.38f, 0.18f};
    pine.summerColor = {0.12f, 0.30f, 0.15f};
    pine.autumnColor = {0.20f, 0.30f, 0.14f};
    pine.winterColor = {0.13f, 0.27f, 0.16f};
    pine.barkColor = {0.34f, 0.25f, 0.18f};
    pine.colorVariation = 0.25f;
    pine.leafSizeScale = 0.8f;
    pine.windResponse = 0.78f;
    pine.seedProduction = 0.72f;
    pine.seedDispersalDistanceMeters = 60.0f;
    pine.germinationMinMoisture = 0.20f;
    pine.germinationMinTemperatureC = 0.0f;
    pine.germinationMaxTemperatureC = 28.0f;
    pine.establishmentProbability = 0.56f;
    pine.regenerationRate = 0.52f;
    pine.pioneerAffinity = 0.45f;
    pine.climaxAffinity = 0.62f;
    pine.minSuccessionStage = 1.5f;
    pine.preferredMinSuccessionStage = 2.8f;
    pine.preferredMaxSuccessionStage = 5.0f;
    pine.maxSuccessionStage = 5.0f;
    pine.fireSensitivity = 0.58f;
    pine.windThrowRisk = 0.58f;
    pine.droughtSensitivity = 0.36f;
    pine.baseDensity = 0.68f;
    pine.maxDensity = 1.0f;
    pine.clustering = 0.48f;
    pine.preferredScaleMeters = 240.0f;
    pine.sanitize();
    profiles.push_back(pine);

    // 4. Riparian willow along riverbanks and moist alluvial flats.
    EcosystemSpeciesProfile willow = baseProfile();
    willow.id = "riparian_willow";
    willow.displayName = "Riparian White Willow";
    willow.vegetationLayer = VegetationLayer::Tree;
    willow.structuralLayer = EcosystemStructuralLayer::SubCanopy;
    willow.primaryBiome = EcosystemBiome::RiparianWoodland;
    willow.treeFamily = 1;
    willow.treeSpeciesId = static_cast<int>(tree::TreeSpeciesId::Willow);
    willow.minTemperatureC = -8.0f;
    willow.preferredMinTemperatureC = 5.0f;
    willow.preferredMaxTemperatureC = 21.0f;
    willow.maxTemperatureC = 31.0f;
    willow.minPrecipitationMm = 380.0f;
    willow.preferredMinPrecipitationMm = 700.0f;
    willow.preferredMaxPrecipitationMm = 1900.0f;
    willow.maxPrecipitationMm = 2800.0f;
    willow.minMoisture = 0.45f;
    willow.preferredMinMoisture = 0.68f;
    willow.preferredMaxMoisture = 1.0f;
    willow.maxMoisture = 1.0f;
    willow.minElevationMeters = -1.0f;
    willow.preferredMinElevationMeters = 0.0f;
    willow.preferredMaxElevationMeters = 90.0f;
    willow.maxElevationMeters = 260.0f;
    willow.minSlope = 0.0f;
    willow.preferredMinSlope = 0.0f;
    willow.preferredMaxSlope = 0.24f;
    willow.maxSlope = 0.48f;
    willow.minSolarExposure = 0.15f;
    willow.preferredMinSolarExposure = 0.40f;
    willow.preferredMaxSolarExposure = 0.95f;
    willow.maxSolarExposure = 1.0f;
    willow.minUnderstoryLight = 0.22f;
    willow.preferredMinUnderstoryLight = 0.45f;
    willow.preferredMaxUnderstoryLight = 1.0f;
    willow.maxUnderstoryLight = 1.0f;
    willow.shadeTolerance = 0.42f;
    willow.minWindExposure = 0.0f;
    willow.preferredMinWindExposure = 0.0f;
    willow.preferredMaxWindExposure = 0.55f;
    willow.maxWindExposure = 0.82f;
    willow.minWaterProximity = 0.30f;
    willow.preferredMinWaterProximity = 0.62f;
    willow.preferredMaxWaterProximity = 1.0f;
    willow.maxWaterProximity = 1.0f;
    willow.floodingTolerance = 0.90f;
    willow.droughtTolerance = 0.15f;
    willow.snowTolerance = 0.42f;
    willow.minSoilFertility = 0.20f;
    willow.preferredMinSoilFertility = 0.50f;
    willow.preferredMaxSoilFertility = 1.0f;
    willow.maxSoilFertility = 1.0f;
    willow.minRockExposure = 0.0f;
    willow.preferredMinRockExposure = 0.0f;
    willow.preferredMaxRockExposure = 0.22f;
    willow.maxRockExposure = 0.55f;
    willow.geologicalClassWeights =
        geo(0.55f, 0.02f, 0.45f, 0.82f, 0.62f, 0.32f, 1.0f);
    willow.soilClassWeights =
        soil(0.0f, 0.30f, 0.68f, 0.35f, 1.0f, 0.82f);
    willow.formationClassWeights =
        formation(0.60f, 0.88f, 1.0f, 0.04f, 0.02f, 0.08f, 1.0f, 0.28f);
    willow.biomeAffinities =
        biomes(0.24f, 0.44f, 0.12f, 0.04f, 0.18f, 0.24f, 0.98f, 0.72f, 0.06f);
    willow.matureHeightMeters = 14.0f;
    willow.crownRadiusMeters = 5.8f;
    willow.trunkHeightMeters = 4.0f;
    willow.trunkRadiusMeters = 0.36f;
    willow.rootRadiusMeters = 7.5f;
    willow.rootDepthMeters = 2.6f;
    willow.typicalSpacingMeters = 6.8f;
    willow.ageVariation = 0.36f;
    willow.crownDensity = 0.72f;
    willow.branchDensity = 0.62f;
    willow.growthRate = 0.78f;
    willow.competitiveAbility = 0.58f;
    willow.waterUse = 0.88f;
    willow.deciduous = true;
    willow.springColor = {0.34f, 0.62f, 0.20f};
    willow.summerColor = {0.22f, 0.48f, 0.15f};
    willow.autumnColor = {0.72f, 0.48f, 0.08f};
    willow.winterColor = {0.34f, 0.32f, 0.24f};
    willow.barkColor = {0.38f, 0.34f, 0.27f};
    willow.colorVariation = 0.30f;
    willow.leafSizeScale = 0.9f;
    willow.windResponse = 0.72f;
    willow.seedProduction = 0.88f;
    willow.seedDispersalDistanceMeters = 85.0f;
    willow.germinationMinMoisture = 0.55f;
    willow.germinationMinTemperatureC = 5.0f;
    willow.germinationMaxTemperatureC = 30.0f;
    willow.establishmentProbability = 0.78f;
    willow.regenerationRate = 0.82f;
    willow.pioneerAffinity = 0.58f;
    willow.climaxAffinity = 0.48f;
    willow.minSuccessionStage = 1.4f;
    willow.preferredMinSuccessionStage = 2.4f;
    willow.preferredMaxSuccessionStage = 5.0f;
    willow.maxSuccessionStage = 5.0f;
    willow.fireSensitivity = 0.35f;
    willow.windThrowRisk = 0.46f;
    willow.droughtSensitivity = 0.78f;
    willow.baseDensity = 0.74f;
    willow.maxDensity = 1.0f;
    willow.clustering = 0.45f;
    willow.preferredScaleMeters = 150.0f;
    willow.sanitize();
    profiles.push_back(willow);

    // 5. Alpine juniper small tree / krummholz.
    EcosystemSpeciesProfile juniper = baseProfile();
    juniper.id = "alpine_juniper";
    juniper.displayName = "Alpine Juniper";
    juniper.vegetationLayer = VegetationLayer::SmallTree;
    juniper.structuralLayer = EcosystemStructuralLayer::Understory;
    juniper.primaryBiome = EcosystemBiome::Alpine;
    juniper.treeFamily = 2;
    juniper.treeSpeciesId =
        static_cast<int>(tree::TreeSpeciesId::MadeiraJuniper);
    juniper.minTemperatureC = -22.0f;
    juniper.preferredMinTemperatureC = -5.0f;
    juniper.preferredMaxTemperatureC = 13.0f;
    juniper.maxTemperatureC = 23.0f;
    juniper.minPrecipitationMm = 120.0f;
    juniper.preferredMinPrecipitationMm = 280.0f;
    juniper.preferredMaxPrecipitationMm = 950.0f;
    juniper.maxPrecipitationMm = 1500.0f;
    juniper.minMoisture = 0.08f;
    juniper.preferredMinMoisture = 0.20f;
    juniper.preferredMaxMoisture = 0.68f;
    juniper.maxMoisture = 0.92f;
    juniper.minElevationMeters = 180.0f;
    juniper.preferredMinElevationMeters = 450.0f;
    juniper.preferredMaxElevationMeters = 1450.0f;
    juniper.maxElevationMeters = 1900.0f;
    juniper.minSlope = 0.0f;
    juniper.preferredMinSlope = 0.0f;
    juniper.preferredMaxSlope = 0.72f;
    juniper.maxSlope = 1.35f;
    juniper.minSolarExposure = 0.20f;
    juniper.preferredMinSolarExposure = 0.46f;
    juniper.preferredMaxSolarExposure = 1.0f;
    juniper.maxSolarExposure = 1.0f;
    juniper.minUnderstoryLight = 0.28f;
    juniper.preferredMinUnderstoryLight = 0.58f;
    juniper.preferredMaxUnderstoryLight = 1.0f;
    juniper.maxUnderstoryLight = 1.0f;
    juniper.shadeTolerance = 0.26f;
    juniper.minWindExposure = 0.08f;
    juniper.preferredMinWindExposure = 0.0f;
    juniper.preferredMaxWindExposure = 0.85f;
    juniper.maxWindExposure = 1.0f;
    juniper.minWaterProximity = 0.0f;
    juniper.preferredMinWaterProximity = 0.02f;
    juniper.preferredMaxWaterProximity = 0.36f;
    juniper.maxWaterProximity = 0.68f;
    juniper.floodingTolerance = 0.05f;
    juniper.droughtTolerance = 0.70f;
    juniper.snowTolerance = 0.94f;
    juniper.minSoilFertility = 0.04f;
    juniper.preferredMinSoilFertility = 0.18f;
    juniper.preferredMaxSoilFertility = 0.68f;
    juniper.maxSoilFertility = 0.90f;
    juniper.minRockExposure = 0.0f;
    juniper.preferredMinRockExposure = 0.0f;
    juniper.preferredMaxRockExposure = 0.62f;
    juniper.maxRockExposure = 0.96f;
    juniper.geologicalClassWeights =
        geo(0.75f, 0.68f, 0.72f, 0.52f, 0.38f, 0.72f, 0.20f);
    juniper.soilClassWeights =
        soil(0.34f, 0.82f, 0.54f, 0.78f, 0.20f, 0.48f);
    juniper.formationClassWeights =
        formation(0.75f, 0.28f, 0.16f, 1.0f, 0.95f, 0.82f, 0.32f, 0.76f);
    juniper.biomeAffinities =
        biomes(0.22f, 0.14f, 0.58f, 0.98f, 0.18f, 0.44f, 0.06f, 0.04f, 0.30f);
    juniper.matureHeightMeters = 4.8f;
    juniper.crownRadiusMeters = 2.4f;
    juniper.trunkHeightMeters = 1.2f;
    juniper.trunkRadiusMeters = 0.16f;
    juniper.rootRadiusMeters = 3.4f;
    juniper.rootDepthMeters = 1.6f;
    juniper.typicalSpacingMeters = 3.6f;
    juniper.ageVariation = 0.45f;
    juniper.crownDensity = 0.68f;
    juniper.branchDensity = 0.62f;
    juniper.growthRate = 0.32f;
    juniper.competitiveAbility = 0.46f;
    juniper.waterUse = 0.32f;
    juniper.deciduous = false;
    juniper.springColor = {0.20f, 0.38f, 0.22f};
    juniper.summerColor = {0.15f, 0.28f, 0.19f};
    juniper.autumnColor = {0.22f, 0.27f, 0.18f};
    juniper.winterColor = {0.16f, 0.23f, 0.20f};
    juniper.barkColor = {0.34f, 0.29f, 0.23f};
    juniper.colorVariation = 0.24f;
    juniper.leafSizeScale = 0.65f;
    juniper.windResponse = 0.65f;
    juniper.seedProduction = 0.52f;
    juniper.seedDispersalDistanceMeters = 35.0f;
    juniper.germinationMinMoisture = 0.18f;
    juniper.germinationMinTemperatureC = -4.0f;
    juniper.germinationMaxTemperatureC = 24.0f;
    juniper.establishmentProbability = 0.38f;
    juniper.regenerationRate = 0.34f;
    juniper.pioneerAffinity = 0.32f;
    juniper.climaxAffinity = 0.62f;
    juniper.minSuccessionStage = 1.2f;
    juniper.preferredMinSuccessionStage = 2.4f;
    juniper.preferredMaxSuccessionStage = 5.0f;
    juniper.maxSuccessionStage = 5.0f;
    juniper.fireSensitivity = 0.42f;
    juniper.windThrowRisk = 0.30f;
    juniper.droughtSensitivity = 0.32f;
    juniper.baseDensity = 0.56f;
    juniper.maxDensity = 0.90f;
    juniper.clustering = 0.60f;
    juniper.preferredScaleMeters = 150.0f;
    juniper.sanitize();
    profiles.push_back(juniper);

    // 6. Holm oak understory/small tree for Mediterranean and semi-arid edges.
    EcosystemSpeciesProfile holm = baseProfile();
    holm.id = "holm_oak_scrub";
    holm.displayName = "Holm Oak Scrub";
    holm.vegetationLayer = VegetationLayer::SmallTree;
    holm.structuralLayer = EcosystemStructuralLayer::Understory;
    holm.primaryBiome = EcosystemBiome::MediterraneanWoodland;
    holm.treeFamily = 0;
    holm.treeSpeciesId = static_cast<int>(tree::TreeSpeciesId::HolmOak);
    holm.minTemperatureC = -4.0f;
    holm.preferredMinTemperatureC = 10.0f;
    holm.preferredMaxTemperatureC = 26.0f;
    holm.maxTemperatureC = 38.0f;
    holm.minPrecipitationMm = 120.0f;
    holm.preferredMinPrecipitationMm = 300.0f;
    holm.preferredMaxPrecipitationMm = 1050.0f;
    holm.maxPrecipitationMm = 1700.0f;
    holm.minMoisture = 0.05f;
    holm.preferredMinMoisture = 0.20f;
    holm.preferredMaxMoisture = 0.58f;
    holm.maxMoisture = 0.82f;
    holm.minElevationMeters = 0.0f;
    holm.preferredMinElevationMeters = 15.0f;
    holm.preferredMaxElevationMeters = 480.0f;
    holm.maxElevationMeters = 900.0f;
    holm.minSlope = 0.0f;
    holm.preferredMinSlope = 0.0f;
    holm.preferredMaxSlope = 0.52f;
    holm.maxSlope = 1.05f;
    holm.minSolarExposure = 0.20f;
    holm.preferredMinSolarExposure = 0.48f;
    holm.preferredMaxSolarExposure = 1.0f;
    holm.maxSolarExposure = 1.0f;
    holm.minUnderstoryLight = 0.20f;
    holm.preferredMinUnderstoryLight = 0.40f;
    holm.preferredMaxUnderstoryLight = 0.95f;
    holm.maxUnderstoryLight = 1.0f;
    holm.shadeTolerance = 0.58f;
    holm.minWindExposure = 0.0f;
    holm.preferredMinWindExposure = 0.0f;
    holm.preferredMaxWindExposure = 0.72f;
    holm.maxWindExposure = 1.0f;
    holm.minWaterProximity = 0.0f;
    holm.preferredMinWaterProximity = 0.04f;
    holm.preferredMaxWaterProximity = 0.46f;
    holm.maxWaterProximity = 0.80f;
    holm.floodingTolerance = 0.12f;
    holm.droughtTolerance = 0.90f;
    holm.snowTolerance = 0.42f;
    holm.minSoilFertility = 0.08f;
    holm.preferredMinSoilFertility = 0.24f;
    holm.preferredMaxSoilFertility = 0.78f;
    holm.maxSoilFertility = 0.98f;
    holm.minRockExposure = 0.0f;
    holm.preferredMinRockExposure = 0.0f;
    holm.preferredMaxRockExposure = 0.48f;
    holm.maxRockExposure = 0.88f;
    holm.geologicalClassWeights =
        geo(0.75f, 0.30f, 0.64f, 0.92f, 0.52f, 0.48f, 0.72f);
    holm.soilClassWeights =
        soil(0.16f, 0.66f, 0.48f, 0.46f, 0.76f, 0.82f);
    holm.formationClassWeights =
        formation(0.75f, 0.82f, 0.72f, 0.56f, 0.56f, 0.46f, 0.86f, 0.88f);
    holm.biomeAffinities =
        biomes(0.96f, 0.38f, 0.28f, 0.12f, 0.22f, 0.68f, 0.22f, 0.10f, 0.58f);
    holm.matureHeightMeters = 8.5f;
    holm.crownRadiusMeters = 4.2f;
    holm.trunkHeightMeters = 2.0f;
    holm.trunkRadiusMeters = 0.22f;
    holm.rootRadiusMeters = 5.5f;
    holm.rootDepthMeters = 2.2f;
    holm.typicalSpacingMeters = 5.8f;
    holm.ageVariation = 0.42f;
    holm.crownDensity = 0.74f;
    holm.branchDensity = 0.58f;
    holm.growthRate = 0.36f;
    holm.competitiveAbility = 0.58f;
    holm.waterUse = 0.40f;
    holm.deciduous = false;
    holm.springColor = {0.20f, 0.42f, 0.16f};
    holm.summerColor = {0.15f, 0.32f, 0.12f};
    holm.autumnColor = {0.30f, 0.34f, 0.14f};
    holm.winterColor = {0.18f, 0.27f, 0.15f};
    holm.barkColor = {0.30f, 0.26f, 0.21f};
    holm.colorVariation = 0.30f;
    holm.leafSizeScale = 0.7f;
    holm.windResponse = 0.52f;
    holm.seedProduction = 0.62f;
    holm.seedDispersalDistanceMeters = 35.0f;
    holm.germinationMinMoisture = 0.20f;
    holm.germinationMinTemperatureC = 7.0f;
    holm.germinationMaxTemperatureC = 33.0f;
    holm.establishmentProbability = 0.50f;
    holm.regenerationRate = 0.44f;
    holm.pioneerAffinity = 0.28f;
    holm.climaxAffinity = 0.60f;
    holm.minSuccessionStage = 1.0f;
    holm.preferredMinSuccessionStage = 2.2f;
    holm.preferredMaxSuccessionStage = 5.0f;
    holm.maxSuccessionStage = 5.0f;
    holm.fireSensitivity = 0.50f;
    holm.windThrowRisk = 0.36f;
    holm.droughtSensitivity = 0.22f;
    holm.baseDensity = 0.58f;
    holm.maxDensity = 0.90f;
    holm.clustering = 0.58f;
    holm.preferredScaleMeters = 170.0f;
    holm.sanitize();
    profiles.push_back(holm);

    // 7. Xeric scrub for exposed dry hillsides and semi-arid sites.
    EcosystemSpeciesProfile scrub = baseProfile();
    scrub.id = "mediterranean_scrub";
    scrub.displayName = "Mediterranean and Semi-arid Scrub";
    scrub.vegetationLayer = VegetationLayer::Shrub;
    scrub.structuralLayer = EcosystemStructuralLayer::Shrub;
    scrub.primaryBiome = EcosystemBiome::SemiArid;
    scrub.minTemperatureC = -2.0f;
    scrub.preferredMinTemperatureC = 10.0f;
    scrub.preferredMaxTemperatureC = 29.0f;
    scrub.maxTemperatureC = 43.0f;
    scrub.minPrecipitationMm = 40.0f;
    scrub.preferredMinPrecipitationMm = 180.0f;
    scrub.preferredMaxPrecipitationMm = 780.0f;
    scrub.maxPrecipitationMm = 1200.0f;
    scrub.minMoisture = 0.02f;
    scrub.preferredMinMoisture = 0.14f;
    scrub.preferredMaxMoisture = 0.50f;
    scrub.maxMoisture = 0.74f;
    scrub.minElevationMeters = 0.0f;
    scrub.preferredMinElevationMeters = 10.0f;
    scrub.preferredMaxElevationMeters = 900.0f;
    scrub.maxElevationMeters = 1500.0f;
    scrub.minSlope = 0.0f;
    scrub.preferredMinSlope = 0.0f;
    scrub.preferredMaxSlope = 0.62f;
    scrub.maxSlope = 1.30f;
    scrub.minSolarExposure = 0.25f;
    scrub.preferredMinSolarExposure = 0.58f;
    scrub.preferredMaxSolarExposure = 1.0f;
    scrub.maxSolarExposure = 1.0f;
    scrub.minUnderstoryLight = 0.42f;
    scrub.preferredMinUnderstoryLight = 0.68f;
    scrub.preferredMaxUnderstoryLight = 1.0f;
    scrub.maxUnderstoryLight = 1.0f;
    scrub.shadeTolerance = 0.16f;
    scrub.minWindExposure = 0.02f;
    scrub.preferredMinWindExposure = 0.0f;
    scrub.preferredMaxWindExposure = 0.82f;
    scrub.maxWindExposure = 1.0f;
    scrub.minWaterProximity = 0.0f;
    scrub.preferredMinWaterProximity = 0.0f;
    scrub.preferredMaxWaterProximity = 0.34f;
    scrub.maxWaterProximity = 0.65f;
    scrub.floodingTolerance = 0.04f;
    scrub.droughtTolerance = 0.95f;
    scrub.snowTolerance = 0.28f;
    scrub.minSoilFertility = 0.03f;
    scrub.preferredMinSoilFertility = 0.15f;
    scrub.preferredMaxSoilFertility = 0.58f;
    scrub.maxSoilFertility = 0.86f;
    scrub.minRockExposure = 0.0f;
    scrub.preferredMinRockExposure = 0.0f;
    scrub.preferredMaxRockExposure = 0.62f;
    scrub.maxRockExposure = 0.96f;
    scrub.geologicalClassWeights =
        geo(0.72f, 0.58f, 0.66f, 0.72f, 0.72f, 0.78f, 0.46f);
    scrub.soilClassWeights =
        soil(0.24f, 0.78f, 0.68f, 0.74f, 0.52f, 0.62f);
    scrub.formationClassWeights =
        formation(0.72f, 0.72f, 0.58f, 0.72f, 0.80f, 0.76f, 0.62f, 0.80f);
    scrub.biomeAffinities =
        biomes(0.62f, 0.22f, 0.18f, 0.18f, 0.44f, 0.96f, 0.08f, 0.04f, 0.98f);
    scrub.matureHeightMeters = 1.9f;
    scrub.crownRadiusMeters = 1.15f;
    scrub.trunkHeightMeters = 0.4f;
    scrub.trunkRadiusMeters = 0.06f;
    scrub.rootRadiusMeters = 2.0f;
    scrub.rootDepthMeters = 1.4f;
    scrub.typicalSpacingMeters = 1.6f;
    scrub.ageVariation = 0.40f;
    scrub.crownDensity = 0.64f;
    scrub.branchDensity = 0.60f;
    scrub.growthRate = 0.60f;
    scrub.competitiveAbility = 0.44f;
    scrub.waterUse = 0.22f;
    scrub.deciduous = false;
    scrub.springColor = {0.28f, 0.48f, 0.18f};
    scrub.summerColor = {0.22f, 0.38f, 0.15f};
    scrub.autumnColor = {0.40f, 0.38f, 0.17f};
    scrub.winterColor = {0.24f, 0.34f, 0.18f};
    scrub.barkColor = {0.32f, 0.26f, 0.20f};
    scrub.colorVariation = 0.32f;
    scrub.leafSizeScale = 0.65f;
    scrub.windResponse = 0.55f;
    scrub.seedProduction = 0.76f;
    scrub.seedDispersalDistanceMeters = 25.0f;
    scrub.germinationMinMoisture = 0.14f;
    scrub.germinationMinTemperatureC = 8.0f;
    scrub.germinationMaxTemperatureC = 38.0f;
    scrub.establishmentProbability = 0.66f;
    scrub.regenerationRate = 0.74f;
    scrub.pioneerAffinity = 0.52f;
    scrub.climaxAffinity = 0.44f;
    scrub.minSuccessionStage = 0.8f;
    scrub.preferredMinSuccessionStage = 1.7f;
    scrub.preferredMaxSuccessionStage = 5.0f;
    scrub.maxSuccessionStage = 5.0f;
    scrub.fireSensitivity = 0.66f;
    scrub.windThrowRisk = 0.22f;
    scrub.droughtSensitivity = 0.16f;
    scrub.baseDensity = 0.66f;
    scrub.maxDensity = 0.96f;
    scrub.clustering = 0.62f;
    scrub.preferredScaleMeters = 85.0f;
    scrub.sanitize();
    profiles.push_back(scrub);

    // 8. Open grassland meadow.
    EcosystemSpeciesProfile meadow = baseProfile();
    meadow.id = "grassland_meadow";
    meadow.displayName = "Temperate and Semi-arid Meadow Grass";
    meadow.vegetationLayer = VegetationLayer::Grass;
    meadow.structuralLayer = EcosystemStructuralLayer::Ground;
    meadow.primaryBiome = EcosystemBiome::Grassland;
    meadow.minTemperatureC = -10.0f;
    meadow.preferredMinTemperatureC = 4.0f;
    meadow.preferredMaxTemperatureC = 24.0f;
    meadow.maxTemperatureC = 38.0f;
    meadow.minPrecipitationMm = 100.0f;
    meadow.preferredMinPrecipitationMm = 300.0f;
    meadow.preferredMaxPrecipitationMm = 1500.0f;
    meadow.maxPrecipitationMm = 2200.0f;
    meadow.minMoisture = 0.08f;
    meadow.preferredMinMoisture = 0.28f;
    meadow.preferredMaxMoisture = 0.82f;
    meadow.maxMoisture = 1.0f;
    meadow.minElevationMeters = 0.0f;
    meadow.preferredMinElevationMeters = 5.0f;
    meadow.preferredMaxElevationMeters = 950.0f;
    meadow.maxElevationMeters = 1500.0f;
    meadow.minSlope = 0.0f;
    meadow.preferredMinSlope = 0.0f;
    meadow.preferredMaxSlope = 0.45f;
    meadow.maxSlope = 0.85f;
    meadow.minSolarExposure = 0.20f;
    meadow.preferredMinSolarExposure = 0.48f;
    meadow.preferredMaxSolarExposure = 1.0f;
    meadow.maxSolarExposure = 1.0f;
    meadow.minUnderstoryLight = 0.35f;
    meadow.preferredMinUnderstoryLight = 0.65f;
    meadow.preferredMaxUnderstoryLight = 1.0f;
    meadow.maxUnderstoryLight = 1.0f;
    meadow.shadeTolerance = 0.14f;
    meadow.minWindExposure = 0.0f;
    meadow.preferredMinWindExposure = 0.0f;
    meadow.preferredMaxWindExposure = 0.76f;
    meadow.maxWindExposure = 1.0f;
    meadow.minWaterProximity = 0.0f;
    meadow.preferredMinWaterProximity = 0.08f;
    meadow.preferredMaxWaterProximity = 0.66f;
    meadow.maxWaterProximity = 0.96f;
    meadow.floodingTolerance = 0.26f;
    meadow.droughtTolerance = 0.56f;
    meadow.snowTolerance = 0.48f;
    meadow.minSoilFertility = 0.12f;
    meadow.preferredMinSoilFertility = 0.36f;
    meadow.preferredMaxSoilFertility = 0.95f;
    meadow.maxSoilFertility = 1.0f;
    meadow.minRockExposure = 0.0f;
    meadow.preferredMinRockExposure = 0.0f;
    meadow.preferredMaxRockExposure = 0.24f;
    meadow.maxRockExposure = 0.60f;
    meadow.geologicalClassWeights =
        geo(0.75f, 0.04f, 0.48f, 1.0f, 0.62f, 0.42f, 0.95f);
    meadow.soilClassWeights =
        soil(0.03f, 0.55f, 0.66f, 0.42f, 0.96f, 1.0f);
    meadow.formationClassWeights =
        formation(0.75f, 1.0f, 0.92f, 0.36f, 0.30f, 0.18f, 0.96f, 0.72f);
    meadow.biomeAffinities =
        biomes(0.34f, 0.66f, 0.16f, 0.34f, 0.98f, 0.50f, 0.22f, 0.18f, 0.52f);
    meadow.matureHeightMeters = 0.55f;
    meadow.crownRadiusMeters = 0.35f;
    meadow.trunkHeightMeters = 0.1f;
    meadow.trunkRadiusMeters = 0.01f;
    meadow.rootRadiusMeters = 0.6f;
    meadow.rootDepthMeters = 0.45f;
    meadow.typicalSpacingMeters = 0.45f;
    meadow.ageVariation = 0.30f;
    meadow.crownDensity = 0.70f;
    meadow.branchDensity = 0.20f;
    meadow.growthRate = 1.20f;
    meadow.competitiveAbility = 0.34f;
    meadow.waterUse = 0.35f;
    meadow.deciduous = true;
    meadow.springColor = {0.36f, 0.64f, 0.20f};
    meadow.summerColor = {0.25f, 0.50f, 0.14f};
    meadow.autumnColor = {0.66f, 0.52f, 0.18f};
    meadow.winterColor = {0.42f, 0.39f, 0.28f};
    meadow.barkColor = {0.40f, 0.36f, 0.22f};
    meadow.colorVariation = 0.35f;
    meadow.leafSizeScale = 0.6f;
    meadow.windResponse = 0.85f;
    meadow.seedProduction = 0.95f;
    meadow.seedDispersalDistanceMeters = 12.0f;
    meadow.germinationMinMoisture = 0.18f;
    meadow.germinationMinTemperatureC = 2.0f;
    meadow.germinationMaxTemperatureC = 34.0f;
    meadow.establishmentProbability = 0.88f;
    meadow.regenerationRate = 1.05f;
    meadow.pioneerAffinity = 0.88f;
    meadow.climaxAffinity = 0.25f;
    meadow.minSuccessionStage = 0.0f;
    meadow.preferredMinSuccessionStage = 0.8f;
    meadow.preferredMaxSuccessionStage = 5.0f;
    meadow.maxSuccessionStage = 5.0f;
    meadow.fireSensitivity = 0.62f;
    meadow.windThrowRisk = 0.05f;
    meadow.droughtSensitivity = 0.46f;
    meadow.baseDensity = 0.86f;
    meadow.maxDensity = 1.0f;
    meadow.clustering = 0.38f;
    meadow.preferredScaleMeters = 28.0f;
    meadow.sanitize();
    profiles.push_back(meadow);

    // 9. Wetland sedge / riparian grass.
    EcosystemSpeciesProfile sedge = baseProfile();
    sedge.id = "wetland_sedge";
    sedge.displayName = "Wetland Sedge and Riparian Grass";
    sedge.vegetationLayer = VegetationLayer::Grass;
    sedge.structuralLayer = EcosystemStructuralLayer::Ground;
    sedge.primaryBiome = EcosystemBiome::Wetland;
    sedge.minTemperatureC = -8.0f;
    sedge.preferredMinTemperatureC = 5.0f;
    sedge.preferredMaxTemperatureC = 22.0f;
    sedge.maxTemperatureC = 32.0f;
    sedge.minPrecipitationMm = 420.0f;
    sedge.preferredMinPrecipitationMm = 750.0f;
    sedge.preferredMaxPrecipitationMm = 2400.0f;
    sedge.maxPrecipitationMm = 3000.0f;
    sedge.minMoisture = 0.50f;
    sedge.preferredMinMoisture = 0.72f;
    sedge.preferredMaxMoisture = 1.0f;
    sedge.maxMoisture = 1.0f;
    sedge.minElevationMeters = -1.0f;
    sedge.preferredMinElevationMeters = 0.0f;
    sedge.preferredMaxElevationMeters = 35.0f;
    sedge.maxElevationMeters = 80.0f;
    sedge.minSlope = 0.0f;
    sedge.preferredMinSlope = 0.0f;
    sedge.preferredMaxSlope = 0.16f;
    sedge.maxSlope = 0.32f;
    sedge.minSolarExposure = 0.15f;
    sedge.preferredMinSolarExposure = 0.42f;
    sedge.preferredMaxSolarExposure = 1.0f;
    sedge.maxSolarExposure = 1.0f;
    sedge.minUnderstoryLight = 0.28f;
    sedge.preferredMinUnderstoryLight = 0.55f;
    sedge.preferredMaxUnderstoryLight = 1.0f;
    sedge.maxUnderstoryLight = 1.0f;
    sedge.shadeTolerance = 0.36f;
    sedge.minWindExposure = 0.0f;
    sedge.preferredMinWindExposure = 0.0f;
    sedge.preferredMaxWindExposure = 0.55f;
    sedge.maxWindExposure = 0.85f;
    sedge.minWaterProximity = 0.42f;
    sedge.preferredMinWaterProximity = 0.68f;
    sedge.preferredMaxWaterProximity = 1.0f;
    sedge.maxWaterProximity = 1.0f;
    sedge.floodingTolerance = 0.98f;
    sedge.droughtTolerance = 0.08f;
    sedge.snowTolerance = 0.42f;
    sedge.minSoilFertility = 0.10f;
    sedge.preferredMinSoilFertility = 0.36f;
    sedge.preferredMaxSoilFertility = 0.92f;
    sedge.maxSoilFertility = 1.0f;
    sedge.minRockExposure = 0.0f;
    sedge.preferredMinRockExposure = 0.0f;
    sedge.preferredMaxRockExposure = 0.18f;
    sedge.maxRockExposure = 0.42f;
    sedge.geologicalClassWeights =
        geo(0.55f, 0.0f, 0.32f, 0.72f, 0.72f, 0.34f, 1.0f);
    sedge.soilClassWeights =
        soil(0.0f, 0.30f, 0.72f, 0.42f, 1.0f, 0.72f);
    sedge.formationClassWeights =
        formation(0.58f, 0.84f, 1.0f, 0.08f, 0.04f, 0.06f, 1.0f, 0.18f);
    sedge.biomeAffinities =
        biomes(0.10f, 0.28f, 0.08f, 0.12f, 0.30f, 0.16f, 0.78f, 0.98f, 0.04f);
    sedge.matureHeightMeters = 0.85f;
    sedge.crownRadiusMeters = 0.45f;
    sedge.trunkHeightMeters = 0.1f;
    sedge.trunkRadiusMeters = 0.01f;
    sedge.rootRadiusMeters = 0.7f;
    sedge.rootDepthMeters = 0.6f;
    sedge.typicalSpacingMeters = 0.5f;
    sedge.ageVariation = 0.25f;
    sedge.crownDensity = 0.76f;
    sedge.branchDensity = 0.20f;
    sedge.growthRate = 1.05f;
    sedge.competitiveAbility = 0.42f;
    sedge.waterUse = 0.72f;
    sedge.deciduous = true;
    sedge.springColor = {0.34f, 0.60f, 0.22f};
    sedge.summerColor = {0.24f, 0.48f, 0.17f};
    sedge.autumnColor = {0.62f, 0.50f, 0.20f};
    sedge.winterColor = {0.38f, 0.36f, 0.27f};
    sedge.barkColor = {0.38f, 0.34f, 0.22f};
    sedge.colorVariation = 0.30f;
    sedge.leafSizeScale = 0.75f;
    sedge.windResponse = 0.80f;
    sedge.seedProduction = 0.90f;
    sedge.seedDispersalDistanceMeters = 18.0f;
    sedge.germinationMinMoisture = 0.45f;
    sedge.germinationMinTemperatureC = 4.0f;
    sedge.germinationMaxTemperatureC = 30.0f;
    sedge.establishmentProbability = 0.90f;
    sedge.regenerationRate = 1.00f;
    sedge.pioneerAffinity = 0.75f;
    sedge.climaxAffinity = 0.30f;
    sedge.minSuccessionStage = 0.2f;
    sedge.preferredMinSuccessionStage = 1.0f;
    sedge.preferredMaxSuccessionStage = 5.0f;
    sedge.maxSuccessionStage = 5.0f;
    sedge.fireSensitivity = 0.22f;
    sedge.windThrowRisk = 0.04f;
    sedge.droughtSensitivity = 0.92f;
    sedge.baseDensity = 0.90f;
    sedge.maxDensity = 1.0f;
    sedge.clustering = 0.32f;
    sedge.preferredScaleMeters = 24.0f;
    sedge.sanitize();
    profiles.push_back(sedge);

    // 10. Shade-tolerant forest fern.
    EcosystemSpeciesProfile fern = baseProfile();
    fern.id = "forest_fern";
    fern.displayName = "Forest Floor Fern";
    fern.vegetationLayer = VegetationLayer::GroundCover;
    fern.structuralLayer = EcosystemStructuralLayer::ForestFloor;
    fern.primaryBiome = EcosystemBiome::TemperateMixedForest;
    fern.minTemperatureC = -6.0f;
    fern.preferredMinTemperatureC = 5.0f;
    fern.preferredMaxTemperatureC = 19.0f;
    fern.maxTemperatureC = 28.0f;
    fern.minPrecipitationMm = 450.0f;
    fern.preferredMinPrecipitationMm = 800.0f;
    fern.preferredMaxPrecipitationMm = 2200.0f;
    fern.maxPrecipitationMm = 2800.0f;
    fern.minMoisture = 0.26f;
    fern.preferredMinMoisture = 0.48f;
    fern.preferredMaxMoisture = 1.0f;
    fern.maxMoisture = 1.0f;
    fern.minElevationMeters = 0.0f;
    fern.preferredMinElevationMeters = 10.0f;
    fern.preferredMaxElevationMeters = 700.0f;
    fern.maxElevationMeters = 1150.0f;
    fern.minSlope = 0.0f;
    fern.preferredMinSlope = 0.0f;
    fern.preferredMaxSlope = 0.38f;
    fern.maxSlope = 0.68f;
    fern.minSolarExposure = 0.05f;
    fern.preferredMinSolarExposure = 0.22f;
    fern.preferredMaxSolarExposure = 0.65f;
    fern.maxSolarExposure = 0.85f;
    fern.minUnderstoryLight = 0.06f;
    fern.preferredMinUnderstoryLight = 0.18f;
    fern.preferredMaxUnderstoryLight = 0.62f;
    fern.maxUnderstoryLight = 0.86f;
    fern.shadeTolerance = 0.94f;
    fern.minWindExposure = 0.0f;
    fern.preferredMinWindExposure = 0.0f;
    fern.preferredMaxWindExposure = 0.45f;
    fern.maxWindExposure = 0.72f;
    fern.minWaterProximity = 0.10f;
    fern.preferredMinWaterProximity = 0.35f;
    fern.preferredMaxWaterProximity = 0.88f;
    fern.maxWaterProximity = 1.0f;
    fern.floodingTolerance = 0.45f;
    fern.droughtTolerance = 0.16f;
    fern.snowTolerance = 0.45f;
    fern.minSoilFertility = 0.25f;
    fern.preferredMinSoilFertility = 0.55f;
    fern.preferredMaxSoilFertility = 1.0f;
    fern.maxSoilFertility = 1.0f;
    fern.minRockExposure = 0.0f;
    fern.preferredMinRockExposure = 0.0f;
    fern.preferredMaxRockExposure = 0.18f;
    fern.maxRockExposure = 0.46f;
    fern.geologicalClassWeights =
        geo(0.62f, 0.04f, 0.62f, 0.92f, 0.44f, 0.30f, 0.88f);
    fern.soilClassWeights =
        soil(0.02f, 0.50f, 0.38f, 0.30f, 0.90f, 0.96f);
    fern.formationClassWeights =
        formation(0.72f, 0.94f, 0.92f, 0.42f, 0.38f, 0.28f, 0.96f, 0.70f);
    fern.biomeAffinities =
        biomes(0.18f, 0.94f, 0.70f, 0.14f, 0.10f, 0.14f, 0.56f, 0.42f, 0.04f);
    fern.matureHeightMeters = 0.65f;
    fern.crownRadiusMeters = 0.55f;
    fern.trunkHeightMeters = 0.05f;
    fern.trunkRadiusMeters = 0.01f;
    fern.rootRadiusMeters = 0.7f;
    fern.rootDepthMeters = 0.5f;
    fern.typicalSpacingMeters = 0.65f;
    fern.ageVariation = 0.25f;
    fern.crownDensity = 0.62f;
    fern.branchDensity = 0.30f;
    fern.growthRate = 0.75f;
    fern.competitiveAbility = 0.38f;
    fern.waterUse = 0.48f;
    fern.deciduous = true;
    fern.springColor = {0.24f, 0.58f, 0.20f};
    fern.summerColor = {0.16f, 0.44f, 0.14f};
    fern.autumnColor = {0.54f, 0.42f, 0.16f};
    fern.winterColor = {0.30f, 0.29f, 0.22f};
    fern.barkColor = {0.28f, 0.32f, 0.18f};
    fern.colorVariation = 0.26f;
    fern.leafSizeScale = 0.9f;
    fern.windResponse = 0.42f;
    fern.seedProduction = 0.70f;
    fern.seedDispersalDistanceMeters = 8.0f;
    fern.germinationMinMoisture = 0.42f;
    fern.germinationMinTemperatureC = 4.0f;
    fern.germinationMaxTemperatureC = 26.0f;
    fern.establishmentProbability = 0.58f;
    fern.regenerationRate = 0.62f;
    fern.pioneerAffinity = 0.16f;
    fern.climaxAffinity = 0.76f;
    fern.minSuccessionStage = 2.2f;
    fern.preferredMinSuccessionStage = 3.8f;
    fern.preferredMaxSuccessionStage = 5.0f;
    fern.maxSuccessionStage = 5.0f;
    fern.fireSensitivity = 0.64f;
    fern.windThrowRisk = 0.06f;
    fern.droughtSensitivity = 0.84f;
    fern.baseDensity = 0.62f;
    fern.maxDensity = 0.92f;
    fern.clustering = 0.56f;
    fern.preferredScaleMeters = 42.0f;
    fern.sanitize();
    profiles.push_back(fern);

    // 11. Shade and moisture loving forest moss.
    EcosystemSpeciesProfile moss = baseProfile();
    moss.id = "forest_moss";
    moss.displayName = "Forest Floor Moss";
    moss.vegetationLayer = VegetationLayer::GroundCover;
    moss.structuralLayer = EcosystemStructuralLayer::ForestFloor;
    moss.primaryBiome = EcosystemBiome::ConiferousForest;
    moss.minTemperatureC = -12.0f;
    moss.preferredMinTemperatureC = 0.0f;
    moss.preferredMaxTemperatureC = 17.0f;
    moss.maxTemperatureC = 25.0f;
    moss.minPrecipitationMm = 250.0f;
    moss.preferredMinPrecipitationMm = 550.0f;
    moss.preferredMaxPrecipitationMm = 2100.0f;
    moss.maxPrecipitationMm = 2700.0f;
    moss.minMoisture = 0.24f;
    moss.preferredMinMoisture = 0.46f;
    moss.preferredMaxMoisture = 1.0f;
    moss.maxMoisture = 1.0f;
    moss.minElevationMeters = 0.0f;
    moss.preferredMinElevationMeters = 20.0f;
    moss.preferredMaxElevationMeters = 1100.0f;
    moss.maxElevationMeters = 1650.0f;
    moss.minSlope = 0.0f;
    moss.preferredMinSlope = 0.0f;
    moss.preferredMaxSlope = 0.55f;
    moss.maxSlope = 0.92f;
    moss.minSolarExposure = 0.02f;
    moss.preferredMinSolarExposure = 0.10f;
    moss.preferredMaxSolarExposure = 0.55f;
    moss.maxSolarExposure = 0.80f;
    moss.minUnderstoryLight = 0.02f;
    moss.preferredMinUnderstoryLight = 0.10f;
    moss.preferredMaxUnderstoryLight = 0.56f;
    moss.maxUnderstoryLight = 0.82f;
    moss.shadeTolerance = 0.98f;
    moss.minWindExposure = 0.0f;
    moss.preferredMinWindExposure = 0.0f;
    moss.preferredMaxWindExposure = 0.48f;
    moss.maxWindExposure = 0.74f;
    moss.minWaterProximity = 0.08f;
    moss.preferredMinWaterProximity = 0.30f;
    moss.preferredMaxWaterProximity = 0.82f;
    moss.maxWaterProximity = 0.98f;
    moss.floodingTolerance = 0.46f;
    moss.droughtTolerance = 0.12f;
    moss.snowTolerance = 0.76f;
    moss.minSoilFertility = 0.10f;
    moss.preferredMinSoilFertility = 0.38f;
    moss.preferredMaxSoilFertility = 0.92f;
    moss.maxSoilFertility = 1.0f;
    moss.minRockExposure = 0.0f;
    moss.preferredMinRockExposure = 0.0f;
    moss.preferredMaxRockExposure = 0.48f;
    moss.maxRockExposure = 0.82f;
    moss.geologicalClassWeights =
        geo(0.62f, 0.28f, 0.64f, 0.86f, 0.44f, 0.42f, 0.82f);
    moss.soilClassWeights =
        soil(0.12f, 0.62f, 0.42f, 0.40f, 0.86f, 0.94f);
    moss.formationClassWeights =
        formation(0.72f, 0.86f, 0.88f, 0.58f, 0.56f, 0.48f, 0.90f, 0.78f);
    moss.biomeAffinities =
        biomes(0.16f, 0.78f, 0.92f, 0.52f, 0.08f, 0.10f, 0.46f, 0.40f, 0.04f);
    moss.matureHeightMeters = 0.16f;
    moss.crownRadiusMeters = 0.26f;
    moss.trunkHeightMeters = 0.02f;
    moss.trunkRadiusMeters = 0.01f;
    moss.rootRadiusMeters = 0.35f;
    moss.rootDepthMeters = 0.2f;
    moss.typicalSpacingMeters = 0.32f;
    moss.ageVariation = 0.20f;
    moss.crownDensity = 0.58f;
    moss.branchDensity = 0.12f;
    moss.growthRate = 0.80f;
    moss.competitiveAbility = 0.30f;
    moss.waterUse = 0.30f;
    moss.deciduous = false;
    moss.springColor = {0.22f, 0.46f, 0.20f};
    moss.summerColor = {0.16f, 0.38f, 0.16f};
    moss.autumnColor = {0.30f, 0.36f, 0.16f};
    moss.winterColor = {0.20f, 0.30f, 0.18f};
    moss.barkColor = {0.24f, 0.28f, 0.16f};
    moss.colorVariation = 0.30f;
    moss.leafSizeScale = 0.45f;
    moss.windResponse = 0.18f;
    moss.seedProduction = 0.65f;
    moss.seedDispersalDistanceMeters = 4.0f;
    moss.germinationMinMoisture = 0.45f;
    moss.germinationMinTemperatureC = 0.0f;
    moss.germinationMaxTemperatureC = 24.0f;
    moss.establishmentProbability = 0.62f;
    moss.regenerationRate = 0.70f;
    moss.pioneerAffinity = 0.24f;
    moss.climaxAffinity = 0.78f;
    moss.minSuccessionStage = 2.4f;
    moss.preferredMinSuccessionStage = 4.0f;
    moss.preferredMaxSuccessionStage = 5.0f;
    moss.maxSuccessionStage = 5.0f;
    moss.fireSensitivity = 0.70f;
    moss.windThrowRisk = 0.02f;
    moss.droughtSensitivity = 0.88f;
    moss.baseDensity = 0.58f;
    moss.maxDensity = 0.88f;
    moss.clustering = 0.62f;
    moss.preferredScaleMeters = 34.0f;
    moss.sanitize();
    profiles.push_back(moss);

    // 12. Alpine heath/low shrub ground cover.
    EcosystemSpeciesProfile heath = baseProfile();
    heath.id = "alpine_heath";
    heath.displayName = "Alpine Heath and Dwarf Shrub";
    heath.vegetationLayer = VegetationLayer::GroundCover;
    heath.structuralLayer = EcosystemStructuralLayer::Ground;
    heath.primaryBiome = EcosystemBiome::Alpine;
    heath.minTemperatureC = -26.0f;
    heath.preferredMinTemperatureC = -8.0f;
    heath.preferredMaxTemperatureC = 11.0f;
    heath.maxTemperatureC = 22.0f;
    heath.minPrecipitationMm = 80.0f;
    heath.preferredMinPrecipitationMm = 220.0f;
    heath.preferredMaxPrecipitationMm = 900.0f;
    heath.maxPrecipitationMm = 1450.0f;
    heath.minMoisture = 0.06f;
    heath.preferredMinMoisture = 0.22f;
    heath.preferredMaxMoisture = 0.68f;
    heath.maxMoisture = 0.92f;
    heath.minElevationMeters = 250.0f;
    heath.preferredMinElevationMeters = 550.0f;
    heath.preferredMaxElevationMeters = 1550.0f;
    heath.maxElevationMeters = 2000.0f;
    heath.minSlope = 0.0f;
    heath.preferredMinSlope = 0.0f;
    heath.preferredMaxSlope = 0.68f;
    heath.maxSlope = 1.25f;
    heath.minSolarExposure = 0.20f;
    heath.preferredMinSolarExposure = 0.45f;
    heath.preferredMaxSolarExposure = 1.0f;
    heath.maxSolarExposure = 1.0f;
    heath.minUnderstoryLight = 0.32f;
    heath.preferredMinUnderstoryLight = 0.62f;
    heath.preferredMaxUnderstoryLight = 1.0f;
    heath.maxUnderstoryLight = 1.0f;
    heath.shadeTolerance = 0.18f;
    heath.minWindExposure = 0.05f;
    heath.preferredMinWindExposure = 0.0f;
    heath.preferredMaxWindExposure = 0.88f;
    heath.maxWindExposure = 1.0f;
    heath.minWaterProximity = 0.0f;
    heath.preferredMinWaterProximity = 0.0f;
    heath.preferredMaxWaterProximity = 0.34f;
    heath.maxWaterProximity = 0.66f;
    heath.floodingTolerance = 0.05f;
    heath.droughtTolerance = 0.52f;
    heath.snowTolerance = 0.98f;
    heath.minSoilFertility = 0.03f;
    heath.preferredMinSoilFertility = 0.16f;
    heath.preferredMaxSoilFertility = 0.64f;
    heath.maxSoilFertility = 0.88f;
    heath.minRockExposure = 0.0f;
    heath.preferredMinRockExposure = 0.0f;
    heath.preferredMaxRockExposure = 0.58f;
    heath.maxRockExposure = 0.94f;
    heath.geologicalClassWeights =
        geo(0.72f, 0.64f, 0.68f, 0.50f, 0.40f, 0.72f, 0.16f);
    heath.soilClassWeights =
        soil(0.32f, 0.84f, 0.54f, 0.78f, 0.16f, 0.44f);
    heath.formationClassWeights =
        formation(0.72f, 0.24f, 0.14f, 1.0f, 0.96f, 0.82f, 0.28f, 0.74f);
    heath.biomeAffinities =
        biomes(0.12f, 0.16f, 0.44f, 0.98f, 0.36f, 0.52f, 0.06f, 0.08f, 0.28f);
    heath.matureHeightMeters = 0.55f;
    heath.crownRadiusMeters = 0.48f;
    heath.trunkHeightMeters = 0.06f;
    heath.trunkRadiusMeters = 0.01f;
    heath.rootRadiusMeters = 0.65f;
    heath.rootDepthMeters = 0.4f;
    heath.typicalSpacingMeters = 0.55f;
    heath.ageVariation = 0.30f;
    heath.crownDensity = 0.62f;
    heath.branchDensity = 0.30f;
    heath.growthRate = 0.42f;
    heath.competitiveAbility = 0.34f;
    heath.waterUse = 0.24f;
    heath.deciduous = false;
    heath.springColor = {0.34f, 0.42f, 0.20f};
    heath.summerColor = {0.25f, 0.36f, 0.18f};
    heath.autumnColor = {0.52f, 0.34f, 0.16f};
    heath.winterColor = {0.26f, 0.28f, 0.22f};
    heath.barkColor = {0.30f, 0.26f, 0.20f};
    heath.colorVariation = 0.28f;
    heath.leafSizeScale = 0.55f;
    heath.windResponse = 0.50f;
    heath.seedProduction = 0.70f;
    heath.seedDispersalDistanceMeters = 14.0f;
    heath.germinationMinMoisture = 0.16f;
    heath.germinationMinTemperatureC = -6.0f;
    heath.germinationMaxTemperatureC = 24.0f;
    heath.establishmentProbability = 0.55f;
    heath.regenerationRate = 0.44f;
    heath.pioneerAffinity = 0.50f;
    heath.climaxAffinity = 0.44f;
    heath.minSuccessionStage = 0.8f;
    heath.preferredMinSuccessionStage = 2.0f;
    heath.preferredMaxSuccessionStage = 5.0f;
    heath.maxSuccessionStage = 5.0f;
    heath.fireSensitivity = 0.42f;
    heath.windThrowRisk = 0.04f;
    heath.droughtSensitivity = 0.42f;
    heath.baseDensity = 0.60f;
    heath.maxDensity = 0.90f;
    heath.clustering = 0.58f;
    heath.preferredScaleMeters = 48.0f;
    heath.sanitize();
    profiles.push_back(heath);

    // Phase 14 life-history values are data-driven per profile. Defaults keep
    // the catalogue valid if additional profiles are appended by callers.
    struct Life { const char* id; float maxAge; float maturity; float exponent;
                  float waterReq; float nutrientReq; float litter;
                  float wood; float decomposition; float mortality;
                  float stressThreshold; float resprout;
                  EcologicalDispersalMode dispersal; float seasonalAmp; };
    const std::array<Life, 12> lives{{
        {"mediterranean_cork_oak", 320.0f, 26.0f, 0.62f, 0.55f, 0.55f,
         0.24f, 0.58f, 0.045f, 0.012f, 0.78f, 0.28f,
         EcologicalDispersalMode::Animal, 0.22f},
        {"temperate_broadleaf_oak", 300.0f, 24.0f, 0.66f, 0.68f, 0.62f,
         0.25f, 0.60f, 0.055f, 0.014f, 0.76f, 0.20f,
         EcologicalDispersalMode::Animal, 0.42f},
        {"montane_conifer", 260.0f, 20.0f, 0.60f, 0.38f, 0.40f,
         0.22f, 0.56f, 0.038f, 0.016f, 0.80f, 0.05f,
         EcologicalDispersalMode::Wind, 0.26f},
        {"riparian_willow", 130.0f, 10.0f, 0.72f, 0.82f, 0.65f,
         0.28f, 0.50f, 0.075f, 0.030f, 0.74f, 0.55f,
         EcologicalDispersalMode::Water, 0.48f},
        {"alpine_juniper", 150.0f, 14.0f, 0.70f, 0.28f, 0.30f,
         0.25f, 0.44f, 0.050f, 0.020f, 0.82f, 0.08f,
         EcologicalDispersalMode::Animal, 0.30f},
        {"mediterranean_holm_oak", 240.0f, 22.0f, 0.64f, 0.46f, 0.48f,
         0.24f, 0.55f, 0.048f, 0.013f, 0.78f, 0.32f,
         EcologicalDispersalMode::Animal, 0.24f},
        {"mediterranean_scrub", 55.0f, 5.0f, 0.74f, 0.34f, 0.32f,
         0.34f, 0.32f, 0.095f, 0.035f, 0.72f, 0.45f,
         EcologicalDispersalMode::Animal, 0.36f},
        {"grassland_meadow", 7.0f, 0.8f, 0.86f, 0.44f, 0.38f,
         0.55f, 0.12f, 0.22f, 0.10f, 0.80f, 0.65f,
         EcologicalDispersalMode::Wind, 0.55f},
        {"wetland_sedge", 9.0f, 1.0f, 0.84f, 0.82f, 0.50f,
         0.52f, 0.10f, 0.24f, 0.085f, 0.82f, 0.70f,
         EcologicalDispersalMode::Water, 0.58f},
        {"forest_fern", 12.0f, 2.0f, 0.80f, 0.64f, 0.48f,
         0.48f, 0.08f, 0.26f, 0.08f, 0.80f, 0.72f,
         EcologicalDispersalMode::Wind, 0.50f},
        {"forest_moss", 16.0f, 2.0f, 0.78f, 0.70f, 0.40f,
         0.46f, 0.05f, 0.28f, 0.06f, 0.82f, 0.60f,
         EcologicalDispersalMode::Water, 0.30f},
        {"alpine_heath", 26.0f, 3.0f, 0.76f, 0.28f, 0.24f,
         0.38f, 0.24f, 0.11f, 0.045f, 0.78f, 0.36f,
         EcologicalDispersalMode::Animal, 0.25f},
    }};
    for (EcosystemSpeciesProfile& profile : profiles) {
        for (const Life& life : lives) {
            if (profile.id != life.id) continue;
            profile.maxAgeYears = life.maxAge;
            profile.maturityAgeYears = life.maturity;
            profile.heightGrowthExponent = life.exponent;
            profile.waterRequirement = life.waterReq;
            profile.nutrientRequirement = life.nutrientReq;
            profile.litterFraction = life.litter;
            profile.woodFraction = life.wood;
            profile.decompositionRate = life.decomposition;
            profile.baseMortalityRate = life.mortality;
            profile.stressMortalityThreshold = life.stressThreshold;
            profile.resproutProbability = life.resprout;
            profile.dispersalMode = life.dispersal;
            profile.seasonalGrowthAmplitude = life.seasonalAmp;
            break;
        }
    }
    struct FlowerTraits {
        const char* id;
        EcosystemPollinationStrategy strategy;
        float start, end, nectar, pollen, attract, size, fruit, dep;
        glm::vec3 color;
    };
    static constexpr FlowerTraits flowers[] = {
        {"mediterranean_cork_oak", EcosystemPollinationStrategy::Mixed,
         0.10f, 0.32f, 0.55f, 0.90f, 0.45f, 0.05f, 1.0f, 0.55f,
         {0.55f, 0.70f, 0.25f}},
        {"temperate_broadleaf_oak", EcosystemPollinationStrategy::Mixed,
         0.14f, 0.36f, 0.45f, 0.95f, 0.40f, 0.05f, 1.0f, 0.55f,
         {0.62f, 0.76f, 0.28f}},
        {"montane_conifer", EcosystemPollinationStrategy::WindPollinated,
         0.16f, 0.36f, 0.0f, 1.0f, 0.10f, 0.02f, 0.8f, 0.0f,
         {0.75f, 0.65f, 0.35f}},
        {"riparian_willow", EcosystemPollinationStrategy::InsectPollinated,
         0.04f, 0.25f, 0.95f, 1.0f, 0.80f, 0.06f, 1.1f, 0.95f,
         {0.92f, 0.88f, 0.40f}},
        {"alpine_juniper", EcosystemPollinationStrategy::WindPollinated,
         0.12f, 0.30f, 0.0f, 0.7f, 0.08f, 0.02f, 0.7f, 0.0f,
         {0.66f, 0.58f, 0.28f}},
        {"holm_oak_scrub", EcosystemPollinationStrategy::Mixed,
         0.12f, 0.34f, 0.50f, 0.85f, 0.45f, 0.04f, 0.95f, 0.60f,
         {0.58f, 0.72f, 0.26f}},
        {"mediterranean_scrub", EcosystemPollinationStrategy::InsectPollinated,
         0.16f, 0.52f, 0.85f, 0.80f, 0.78f, 0.04f, 1.05f, 0.90f,
         {0.86f, 0.56f, 0.72f}},
        {"grassland_meadow", EcosystemPollinationStrategy::InsectPollinated,
         0.22f, 0.72f, 1.0f, 0.90f, 0.90f, 0.03f, 1.15f, 0.95f,
         {0.95f, 0.82f, 0.30f}},
        {"wetland_sedge", EcosystemPollinationStrategy::WindPollinated,
         0.26f, 0.62f, 0.0f, 0.55f, 0.05f, 0.02f, 0.8f, 0.0f,
         {0.70f, 0.62f, 0.36f}},
        {"forest_fern", EcosystemPollinationStrategy::SelfPollinated,
         0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
         {0.25f, 0.45f, 0.20f}},
        {"forest_moss", EcosystemPollinationStrategy::SelfPollinated,
         0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
         {0.20f, 0.42f, 0.18f}},
        {"alpine_heath", EcosystemPollinationStrategy::InsectPollinated,
         0.28f, 0.68f, 0.80f, 0.75f, 0.82f, 0.035f, 1.0f, 0.90f,
         {0.82f, 0.46f, 0.70f}},
    };
    for (EcosystemSpeciesProfile& profile : profiles) {
        for (const FlowerTraits& f : flowers) {
            if (profile.id != f.id) continue;
            profile.pollinationStrategy = f.strategy;
            profile.floweringSeasonStart = f.start;
            profile.floweringSeasonEnd = f.end;
            profile.flowerNectarProduction = f.nectar;
            profile.flowerPollenProduction = f.pollen;
            profile.flowerAttractiveness = f.attract;
            profile.flowerSizeMeters = f.size;
            profile.fruitProduction = f.fruit;
            profile.pollinationDependence = f.dep;
            profile.flowerColor = f.color;
            break;
        }
        profile.sanitize();
    }

    return profiles;
}

} // namespace

const std::vector<EcosystemSpeciesProfile>&
defaultEcosystemSpeciesProfiles() {
    static const std::vector<EcosystemSpeciesProfile> profiles = buildCatalog();
    return profiles;
}

std::size_t ecosystemSpeciesIndexById(const char* id) {
    if (id == nullptr) return defaultEcosystemSpeciesProfiles().size();
    const auto& profiles = defaultEcosystemSpeciesProfiles();
    for (std::size_t i = 0; i < profiles.size(); ++i) {
        if (profiles[i].id == id) return i;
    }
    return profiles.size();
}
