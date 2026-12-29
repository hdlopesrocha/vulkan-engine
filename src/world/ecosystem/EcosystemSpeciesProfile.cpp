#include "src/world/ecosystem/EcosystemSpeciesProfile.hpp"

#include <algorithm>
#include <cmath>

namespace {

float finiteOr(float value, float fallback) {
    return std::isfinite(value) ? value : fallback;
}

float clampFinite(float value, float fallback, float lo, float hi) {
    return std::clamp(finiteOr(value, fallback), lo, hi);
}

template <typename Array>
void clampArray(Array& values, float fallback) {
    for (float& value : values)
        value = clampFinite(value, fallback, 0.0f, 1.0f);
}

void sanitizeRange(float& minValue, float& prefMin, float& prefMax,
                   float& maxValue, float fallbackMin, float fallbackPrefMin,
                   float fallbackPrefMax, float fallbackMax, float absLo,
                   float absHi) {
    minValue = clampFinite(minValue, fallbackMin, absLo, absHi);
    maxValue = clampFinite(maxValue, fallbackMax, absLo, absHi);
    if (maxValue < minValue + 1.0e-4f) maxValue = minValue + 1.0e-4f;
    prefMin = clampFinite(prefMin, fallbackPrefMin, minValue, maxValue);
    prefMax = clampFinite(prefMax, fallbackPrefMax, minValue, maxValue);
    if (prefMax < prefMin) std::swap(prefMax, prefMin);
}

} // namespace

void EcosystemSpeciesProfile::sanitize() {
    if (id.empty()) id = "species";
    if (displayName.empty()) displayName = id;
    const int vegLayer = static_cast<int>(vegetationLayer);
    if (vegLayer < 0 ||
        vegLayer >= static_cast<int>(VegetationLayer::Count)) {
        vegetationLayer = VegetationLayer::Grass;
    }
    const int structural = static_cast<int>(structuralLayer);
    if (structural < 0 ||
        structural >= static_cast<int>(EcosystemStructuralLayer::Count)) {
        structuralLayer = EcosystemStructuralLayer::Ground;
    }
    const int biome = static_cast<int>(primaryBiome);
    if (biome < 0 || biome >= static_cast<int>(EcosystemBiome::Count)) {
        primaryBiome = EcosystemBiome::Grassland;
    }
    const bool treeLayer = vegetationLayer == VegetationLayer::Tree ||
                           vegetationLayer == VegetationLayer::SmallTree;
    if (!treeLayer) {
        treeFamily = -1;
        treeSpeciesId = -1;
    } else {
        treeFamily = std::clamp(treeFamily, -1, 31);
        treeSpeciesId = treeSpeciesId < 0 ? -1 : treeSpeciesId;
    }

    sanitizeRange(minTemperatureC, preferredMinTemperatureC,
                  preferredMaxTemperatureC, maxTemperatureC, -12.0f, 4.0f,
                  22.0f, 34.0f, -80.0f, 70.0f);
    sanitizeRange(minPrecipitationMm, preferredMinPrecipitationMm,
                  preferredMaxPrecipitationMm, maxPrecipitationMm, 80.0f,
                  450.0f, 1400.0f, 2600.0f, 0.0f, 12000.0f);
    sanitizeRange(minMoisture, preferredMinMoisture, preferredMaxMoisture,
                  maxMoisture, 0.02f, 0.30f, 0.85f, 1.0f, 0.0f, 1.0f);
    sanitizeRange(minElevationMeters, preferredMinElevationMeters,
                  preferredMaxElevationMeters, maxElevationMeters, 0.0f, 5.0f,
                  650.0f, 1200.0f, -2000.0f, 12000.0f);
    sanitizeRange(minSlope, preferredMinSlope, preferredMaxSlope, maxSlope,
                  0.0f, 0.02f, 0.45f, 1.25f, 0.0f, 8.0f);
    sanitizeRange(minSolarExposure, preferredMinSolarExposure,
                  preferredMaxSolarExposure, maxSolarExposure, 0.12f, 0.42f,
                  1.0f, 1.0f, 0.0f, 1.0f);
    sanitizeRange(minUnderstoryLight, preferredMinUnderstoryLight,
                  preferredMaxUnderstoryLight, maxUnderstoryLight, 0.30f, 0.58f,
                  1.0f, 1.0f, 0.0f, 1.0f);
    sanitizeRange(minWindExposure, preferredMinWindExposure,
                  preferredMaxWindExposure, maxWindExposure, 0.0f, 0.10f, 0.68f,
                  1.0f, 0.0f, 1.0f);
    sanitizeRange(minWaterProximity, preferredMinWaterProximity,
                  preferredMaxWaterProximity, maxWaterProximity, 0.0f, 0.05f,
                  0.62f, 1.0f, 0.0f, 1.0f);
    sanitizeRange(minSoilFertility, preferredMinSoilFertility,
                  preferredMaxSoilFertility, maxSoilFertility, 0.05f, 0.28f,
                  0.90f, 1.0f, 0.0f, 1.0f);
    sanitizeRange(minRockExposure, preferredMinRockExposure,
                  preferredMaxRockExposure, maxRockExposure, 0.0f, 0.0f, 0.45f,
                  0.90f, 0.0f, 1.0f);
    sanitizeRange(minRockHardness, preferredMinRockHardness,
                  preferredMaxRockHardness, maxRockHardness, 0.10f, 0.20f,
                  0.80f, 1.0f, 0.0f, 1.0f);

    shadeTolerance = clampFinite(shadeTolerance, 0.35f, 0.0f, 1.0f);
    floodingTolerance = clampFinite(floodingTolerance, 0.22f, 0.0f, 1.0f);
    droughtTolerance = clampFinite(droughtTolerance, 0.40f, 0.0f, 1.0f);
    snowTolerance = clampFinite(snowTolerance, 0.45f, 0.0f, 1.0f);
    clampArray(geologicalClassWeights, 1.0f);
    clampArray(soilClassWeights, 1.0f);
    clampArray(formationClassWeights, 1.0f);
    clampArray(biomeAffinities, 1.0f);

    matureHeightMeters =
        clampFinite(matureHeightMeters, 6.0f, 0.05f, 120.0f);
    crownRadiusMeters = clampFinite(crownRadiusMeters, 1.5f, 0.05f, 60.0f);
    trunkHeightMeters =
        clampFinite(trunkHeightMeters, 2.0f, 0.01f, 100.0f);
    trunkRadiusMeters =
        clampFinite(trunkRadiusMeters, 0.12f, 0.01f, 10.0f);
    rootRadiusMeters = clampFinite(rootRadiusMeters, 2.0f, 0.05f, 80.0f);
    rootDepthMeters = clampFinite(rootDepthMeters, 0.8f, 0.01f, 20.0f);
    typicalSpacingMeters =
        clampFinite(typicalSpacingMeters, 3.0f, 0.05f, 100.0f);
    ageVariation = clampFinite(ageVariation, 0.30f, 0.0f, 1.0f);
    crownDensity = clampFinite(crownDensity, 0.55f, 0.0f, 1.0f);
    branchDensity = clampFinite(branchDensity, 0.50f, 0.0f, 1.0f);
    growthRate = clampFinite(growthRate, 0.55f, 0.01f, 4.0f);
    competitiveAbility = clampFinite(competitiveAbility, 0.50f, 0.0f, 1.0f);
    waterUse = clampFinite(waterUse, 0.35f, 0.0f, 2.0f);

    const auto clampColor = [](glm::vec3& color, const glm::vec3& fallback) {
        for (int i = 0; i < 3; ++i)
            color[i] = clampFinite(color[i], fallback[i], 0.0f, 4.0f);
    };
    clampColor(springColor, glm::vec3(0.28f, 0.55f, 0.18f));
    clampColor(summerColor, glm::vec3(0.18f, 0.42f, 0.12f));
    clampColor(autumnColor, glm::vec3(0.62f, 0.30f, 0.07f));
    clampColor(winterColor, glm::vec3(0.28f, 0.30f, 0.22f));
    clampColor(barkColor, glm::vec3(0.32f, 0.25f, 0.18f));
    colorVariation = clampFinite(colorVariation, 0.25f, 0.0f, 1.0f);
    leafSizeScale = clampFinite(leafSizeScale, 1.0f, 0.05f, 10.0f);
    windResponse = clampFinite(windResponse, 0.50f, 0.0f, 4.0f);

    seedProduction = clampFinite(seedProduction, 0.60f, 0.0f, 1.0f);
    seedDispersalDistanceMeters =
        clampFinite(seedDispersalDistanceMeters, 35.0f, 0.0f, 5000.0f);
    germinationMinMoisture =
        clampFinite(germinationMinMoisture, 0.25f, 0.0f, 1.0f);
    germinationMinTemperatureC =
        clampFinite(germinationMinTemperatureC, 3.0f, -40.0f, 40.0f);
    germinationMaxTemperatureC =
        clampFinite(germinationMaxTemperatureC, 32.0f, -20.0f, 60.0f);
    if (germinationMaxTemperatureC < germinationMinTemperatureC + 0.5f)
        germinationMaxTemperatureC = germinationMinTemperatureC + 0.5f;
    establishmentProbability =
        clampFinite(establishmentProbability, 0.50f, 0.0f, 1.0f);
    regenerationRate = clampFinite(regenerationRate, 0.55f, 0.0f, 4.0f);
    pioneerAffinity = clampFinite(pioneerAffinity, 0.20f, 0.0f, 1.0f);
    climaxAffinity = clampFinite(climaxAffinity, 0.30f, 0.0f, 1.0f);
    sanitizeRange(minSuccessionStage, preferredMinSuccessionStage,
                  preferredMaxSuccessionStage, maxSuccessionStage, 0.0f, 0.0f,
                  5.0f, 5.0f, 0.0f, 5.0f);

    fireSensitivity = clampFinite(fireSensitivity, 0.50f, 0.0f, 1.0f);
    windThrowRisk = clampFinite(windThrowRisk, 0.35f, 0.0f, 1.0f);
    droughtSensitivity = clampFinite(droughtSensitivity, 0.40f, 0.0f, 1.0f);

    baseDensity = clampFinite(baseDensity, 0.50f, 0.0f, 1.0f);
    maxDensity = clampFinite(maxDensity, 1.0f, 0.0f, 1.0f);
    if (maxDensity < baseDensity) baseDensity = maxDensity;
    clustering = clampFinite(clustering, 0.50f, 0.0f, 1.0f);
    preferredScaleMeters =
        clampFinite(preferredScaleMeters, 160.0f, 4.0f, 20000.0f);

    maxAgeYears = clampFinite(maxAgeYears, 120.0f, 0.5f, 5000.0f);
    maturityAgeYears =
        clampFinite(maturityAgeYears, 8.0f, 0.05f, maxAgeYears);
    heightGrowthExponent =
        clampFinite(heightGrowthExponent, 0.65f, 0.15f, 2.0f);
    waterRequirement = clampFinite(waterRequirement, 0.50f, 0.0f, 2.0f);
    nutrientRequirement =
        clampFinite(nutrientRequirement, 0.50f, 0.0f, 2.0f);
    litterFraction = clampFinite(litterFraction, 0.30f, 0.0f, 1.0f);
    woodFraction = clampFinite(woodFraction, 0.45f, 0.0f, 1.0f);
    decompositionRate =
        clampFinite(decompositionRate, 0.08f, 0.001f, 4.0f);
    baseMortalityRate =
        clampFinite(baseMortalityRate, 0.02f, 0.0f, 1.0f);
    stressMortalityThreshold = clampFinite(
        stressMortalityThreshold, 0.78f, 0.05f, 1.0f);
    resproutProbability =
        clampFinite(resproutProbability, 0.0f, 0.0f, 1.0f);
    if (static_cast<int>(dispersalMode) >=
        static_cast<int>(EcologicalDispersalMode::Count)) {
        dispersalMode = EcologicalDispersalMode::Wind;
    }
    seasonalGrowthAmplitude =
        clampFinite(seasonalGrowthAmplitude, 0.35f, 0.0f, 1.0f);

    if (static_cast<int>(pollinationStrategy) >=
        static_cast<int>(EcosystemPollinationStrategy::Count)) {
        pollinationStrategy = EcosystemPollinationStrategy::SelfPollinated;
    }
    floweringSeasonStart =
        clampFinite(floweringSeasonStart, 0.0f, 0.0f, 1.0f);
    floweringSeasonEnd =
        clampFinite(floweringSeasonEnd, 0.0f, 0.0f, 1.0f);
    if (floweringSeasonEnd < floweringSeasonStart)
        std::swap(floweringSeasonStart, floweringSeasonEnd);
    flowerNectarProduction =
        clampFinite(flowerNectarProduction, 0.0f, 0.0f, 10.0f);
    flowerPollenProduction =
        clampFinite(flowerPollenProduction, 0.0f, 0.0f, 10.0f);
    flowerAttractiveness =
        clampFinite(flowerAttractiveness, 0.0f, 0.0f, 1.0f);
    flowerSizeMeters =
        clampFinite(flowerSizeMeters, 0.0f, 0.0f, 2.0f);
    fruitProduction = clampFinite(fruitProduction, 1.0f, 0.0f, 5.0f);
    pollinationDependence =
        clampFinite(pollinationDependence, 0.0f, 0.0f, 1.0f);
    for (int i = 0; i < 3; ++i)
        flowerColor[i] = clampFinite(flowerColor[i], 0.86f, 0.0f, 1.0f);
}
