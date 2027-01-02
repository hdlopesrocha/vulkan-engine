#include "src/world/wildlife/WildlifeSpeciesProfile.hpp"

#include <algorithm>
#include <cmath>

namespace {
float clampFinite(float value, float fallback, float lo, float hi) {
    if (!std::isfinite(value)) value = fallback;
    return std::clamp(value, lo, hi);
}
float clamp01(float value, float fallback = 0.0f) {
    return clampFinite(value, fallback, 0.0f, 1.0f);
}
}

void WildlifeSpeciesProfile::sanitize() {
    if (id.empty()) id = "species";
    if (commonName.empty()) commonName = id;
    if (static_cast<int>(category) >=
        static_cast<int>(WildlifeSpeciesCategory::Count))
        category = WildlifeSpeciesCategory::Herbivore;
    if (static_cast<int>(dietClass) >=
        static_cast<int>(WildlifeDietClass::Count))
        dietClass = WildlifeDietClass::Herbivore;
    if (static_cast<int>(activityPattern) >=
        static_cast<int>(WildlifeActivityPattern::Count))
        activityPattern = WildlifeActivityPattern::Diurnal;
    if (static_cast<int>(socialStructure) >=
        static_cast<int>(WildlifeSocialStructure::Count))
        socialStructure = WildlifeSocialStructure::Solitary;

    bodyLengthMeters = clampFinite(bodyLengthMeters, 1.0f, 0.01f, 8.0f);
    bodyHeightMeters = clampFinite(bodyHeightMeters, 0.8f, 0.01f, 5.0f);
    bodyMassKg = clampFinite(bodyMassKg, 20.0f, 0.0001f, 6000.0f);
    maxLifespanYears = clampFinite(maxLifespanYears, 12.0f, 0.5f, 150.0f);
    growthRate = clampFinite(growthRate, 0.35f, 0.05f, 4.0f);
    maturityAgeYears =
        clampFinite(maturityAgeYears, 2.0f, 0.05f, maxLifespanYears * 0.8f);
    gestationYears =
        clampFinite(gestationYears, 0.5f, 0.01f, maxLifespanYears * 0.4f);
    offspringPerBirth =
        clampFinite(offspringPerBirth, 1.0f, 0.1f, 20.0f);
    reproductionCooldownYears =
        clampFinite(reproductionCooldownYears, 0.8f, 0.02f,
                    maxLifespanYears * 0.5f);
    reproductionEnergyThreshold =
        clampFinite(reproductionEnergyThreshold, 0.55f, 0.1f, 0.98f);
    juvenileMortalityRate =
        clampFinite(juvenileMortalityRate, 0.10f, 0.0f, 1.0f);

    plantDiet = clampFinite(plantDiet, 1.0f, 0.0f, 1.0f);
    meatDiet = clampFinite(meatDiet, 0.0f, 0.0f, 1.0f);
    insectDiet = clampFinite(insectDiet, 0.0f, 0.0f, 1.0f);
    fruitDiet = clampFinite(fruitDiet, 0.0f, 0.0f, 1.0f);
    scavengeDiet = clampFinite(scavengeDiet, 0.0f, 0.0f, 1.0f);
    const float dietSum = plantDiet + meatDiet + insectDiet + fruitDiet +
                          scavengeDiet;
    if (!(dietSum > 1.0e-5f)) {
        plantDiet = dietClass == WildlifeDietClass::Carnivore ||
                            dietClass == WildlifeDietClass::Scavenger
                        ? 0.0f : 1.0f;
        meatDiet = dietClass == WildlifeDietClass::Carnivore ||
                           dietClass == WildlifeDietClass::Scavenger
                       ? 1.0f : 0.0f;
        insectDiet = dietClass == WildlifeDietClass::Insectivore ? 1.0f : 0.0f;
        fruitDiet = 0.0f;
        scavengeDiet = dietClass == WildlifeDietClass::Scavenger ? 1.0f : 0.0f;
    } else {
        plantDiet /= dietSum;
        meatDiet /= dietSum;
        insectDiet /= dietSum;
        fruitDiet /= dietSum;
        scavengeDiet /= dietSum;
    }
    foodRequirementKgPerKgDay =
        clampFinite(foodRequirementKgPerKgDay, 0.06f, 0.002f, 1.0f);
    waterRequirementLitersPerKgDay =
        clampFinite(waterRequirementLitersPerKgDay, 0.08f, 0.002f, 1.0f);
    energyPerKgFood = clampFinite(energyPerKgFood, 3.2f, 0.2f, 12.0f);
    maxEnergy = clampFinite(maxEnergy, 1.0f, 0.2f, 10.0f);
    maxHydration = clampFinite(maxHydration, 1.0f, 0.2f, 10.0f);

    minTemperatureC = clampFinite(minTemperatureC, -15.0f, -80.0f, 30.0f);
    maxTemperatureC = clampFinite(maxTemperatureC, 38.0f, -20.0f, 70.0f);
    if (maxTemperatureC <= minTemperatureC + 1.0f)
        maxTemperatureC = minTemperatureC + 1.0f;
    preferredMinTemperatureC = clampFinite(
        preferredMinTemperatureC, 2.0f, minTemperatureC, maxTemperatureC);
    preferredMaxTemperatureC = clampFinite(
        preferredMaxTemperatureC, 26.0f, minTemperatureC, maxTemperatureC);
    if (preferredMaxTemperatureC < preferredMinTemperatureC)
        std::swap(preferredMaxTemperatureC, preferredMinTemperatureC);
    minPrecipitationMm = clampFinite(minPrecipitationMm, 80.0f, 0.0f, 6000.0f);
    maxPrecipitationMm = clampFinite(maxPrecipitationMm, 3200.0f, 1.0f, 12000.0f);
    if (maxPrecipitationMm <= minPrecipitationMm + 1.0f)
        maxPrecipitationMm = minPrecipitationMm + 1.0f;
    preferredMinPrecipitationMm = clampFinite(
        preferredMinPrecipitationMm, 250.0f, minPrecipitationMm,
        maxPrecipitationMm);
    preferredMaxPrecipitationMm = clampFinite(
        preferredMaxPrecipitationMm, 1800.0f, minPrecipitationMm,
        maxPrecipitationMm);
    if (preferredMaxPrecipitationMm < preferredMinPrecipitationMm)
        std::swap(preferredMaxPrecipitationMm, preferredMinPrecipitationMm);
    preferredMoistureMin =
        clampFinite(preferredMoistureMin, 0.15f, 0.0f, 1.0f);
    preferredMoistureMax =
        clampFinite(preferredMoistureMax, 0.85f, 0.0f, 1.0f);
    if (preferredMoistureMax < preferredMoistureMin)
        std::swap(preferredMoistureMax, preferredMoistureMin);
    preferredElevationMinMeters =
        clampFinite(preferredElevationMinMeters, 0.0f, -500.0f, 6000.0f);
    preferredElevationMaxMeters =
        clampFinite(preferredElevationMaxMeters, 1800.0f, -500.0f, 6000.0f);
    if (preferredElevationMaxMeters < preferredElevationMinMeters)
        std::swap(preferredElevationMaxMeters, preferredElevationMinMeters);
    maxSlope = clampFinite(maxSlope, 0.65f, 0.05f, 4.0f);
    minGrassCover = clamp01(minGrassCover);
    minShrubCover = clamp01(minShrubCover);
    minCanopyCover = clamp01(minCanopyCover);
    shelterCoverPreference = clamp01(shelterCoverPreference, 0.5f);
    waterProximityPreference = clamp01(waterProximityPreference, 0.5f);
    wetlandAffinity = clamp01(wetlandAffinity, 0.0f);
    maxWaterDepthMeters =
        clampFinite(maxWaterDepthMeters, 0.2f, 0.0f, 20.0f);
    flightAltitudeMeters =
        clampFinite(flightAltitudeMeters, 12.0f, 0.5f, 300.0f);

    walkSpeedMps = clampFinite(walkSpeedMps, 0.8f, 0.05f, 20.0f);
    runSpeedMps = clampFinite(runSpeedMps, 2.4f, walkSpeedMps, 40.0f);
    maxSpeedMps = clampFinite(maxSpeedMps, runSpeedMps, walkSpeedMps, 50.0f);
    if (runSpeedMps > maxSpeedMps) runSpeedMps = maxSpeedMps;
    accelerationMps2 = clampFinite(accelerationMps2, 2.0f, 0.1f, 40.0f);
    turnRateRadPerSec = clampFinite(turnRateRadPerSec, 2.5f, 0.2f, 20.0f);
    swimSpeedMps = clampFinite(swimSpeedMps, 0.6f, 0.05f, 15.0f);
    climbSpeedMps = clampFinite(climbSpeedMps, 0.4f, 0.05f, 10.0f);
    flightSpeedMps = clampFinite(flightSpeedMps, 6.0f, 0.5f, 60.0f);
    if (canFly) maxSpeedMps = std::max(maxSpeedMps, flightSpeedMps);

    visionRangeMeters =
        clampFinite(visionRangeMeters, 90.0f, 2.0f, 2000.0f);
    hearingRangeMeters =
        clampFinite(hearingRangeMeters, 70.0f, 1.0f, 1500.0f);
    smellRangeMeters = clampFinite(smellRangeMeters, 55.0f, 1.0f, 1500.0f);
    threatDetectionRangeMeters =
        clampFinite(threatDetectionRangeMeters, 80.0f, 2.0f, 2000.0f);
    foodDetectionRangeMeters =
        clampFinite(foodDetectionRangeMeters, 70.0f, 2.0f, 2000.0f);
    groupAwarenessRangeMeters =
        clampFinite(groupAwarenessRangeMeters, 90.0f, 2.0f, 2000.0f);
    perceptionIntervalYears =
        clampFinite(perceptionIntervalYears, 0.015f, 0.0005f, 1.0f);

    fleeDistanceMeters =
        clampFinite(fleeDistanceMeters, 18.0f, 1.0f, 500.0f);
    alarmCallRangeMeters =
        clampFinite(alarmCallRangeMeters, 120.0f, 1.0f, 2000.0f);
    groupMinSize = std::clamp(groupMinSize, 1, 500);
    groupMaxSize = std::clamp(groupMaxSize, groupMinSize, 2000);
    groupCohesion = clamp01(groupCohesion, 0.5f);
    groupSeparationMeters =
        clampFinite(groupSeparationMeters, 2.5f, 0.1f, 100.0f);
    groupAlignment = clamp01(groupAlignment, 0.5f);
    groupAlarmResponse = clamp01(groupAlarmResponse, 0.7f);
    defenseCapability = clamp01(defenseCapability, 0.0f);

    baseHuntSuccess = clamp01(baseHuntSuccess, 0.0f);
    huntingEnergyThreshold = clamp01(huntingEnergyThreshold, 0.35f);
    huntingTimeoutYears =
        clampFinite(huntingTimeoutYears, 0.03f, 0.001f, 2.0f);
    escapeSpeedBonus = clampFinite(escapeSpeedBonus, 0.0f, 0.0f, 2.0f);
    injuryRisk = clamp01(injuryRisk, 0.05f);

    homeRangeRadiusMeters =
        clampFinite(homeRangeRadiusMeters, 120.0f, 5.0f, 20000.0f);
    territoryRadiusMeters =
        clampFinite(territoryRadiusMeters, 0.0f, 0.0f, 20000.0f);
    dispersalDistanceMeters =
        clampFinite(dispersalDistanceMeters, 180.0f, 0.0f, 50000.0f);
    migrationSeasonStart = clamp01(migrationSeasonStart, 0.25f);
    migrationSeasonEnd = clamp01(migrationSeasonEnd, 0.75f);
    migrationDistanceMeters =
        clampFinite(migrationDistanceMeters, 800.0f, 10.0f, 50000.0f);
    migrationStressThreshold = clamp01(migrationStressThreshold, 0.55f);
    seedDispersalAmount = clampFinite(seedDispersalAmount, 0.0f, 0.0f, 5.0f);
    if (dispersedPlantSpeciesId.empty())
        dispersedPlantSpeciesId = "temperate_broadleaf_oak";
    pollinationFactor = clampFinite(pollinationFactor, 0.0f, 0.0f, 2.0f);
    soilDisturbanceFactor =
        clampFinite(soilDisturbanceFactor, 0.0f, 0.0f, 1.0f);
    nutrientDepositionFactor =
        clampFinite(nutrientDepositionFactor, 0.02f, 0.0f, 1.0f);
    rootingFactor = clampFinite(rootingFactor, 0.0f, 0.0f, 2.0f);
    aquaticForageFactor =
        clampFinite(aquaticForageFactor, 0.0f, 0.0f, 2.0f);
    baseDensityPerSquareKm =
        clampFinite(baseDensityPerSquareKm, 4.0f, 0.0f, 5000.0f);

    if (canFly) hasWings = true;
    if (hasAntlers && hasHorns) hasHorns = false;
    if (bodyMaterialStyle > 24u) bodyMaterialStyle = 0u;
    if (secondaryMaterialStyle > 24u) secondaryMaterialStyle = 4u;
    if (accentMaterialStyle > 24u) accentMaterialStyle = 6u;
    auto sanitizeColor = [](glm::vec3& c, const glm::vec3& fallback) {
        if (!std::isfinite(c.x) || !std::isfinite(c.y) ||
            !std::isfinite(c.z))
            c = fallback;
        c = glm::clamp(c, glm::vec3(0.0f), glm::vec3(1.0f));
    };
    sanitizeColor(bodyColor, {0.46f, 0.36f, 0.24f});
    sanitizeColor(secondaryColor, {0.70f, 0.64f, 0.52f});
    sanitizeColor(accentColor, {0.18f, 0.15f, 0.12f});
}
