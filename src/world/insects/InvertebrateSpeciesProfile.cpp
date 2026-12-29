#include "src/world/insects/InvertebrateSpeciesProfile.hpp"

#include <algorithm>
#include <cmath>

namespace {
float finiteOr(float v, float fallback) {
    return std::isfinite(v) ? v : fallback;
}
float clampFinite(float v, float fallback, float lo, float hi) {
    return std::clamp(finiteOr(v, fallback), lo, hi);
}
void dedupStrings(std::vector<std::string>& values) {
    std::vector<std::string> kept;
    for (const std::string& s : values) {
        if (s.empty()) continue;
        if (std::find(kept.begin(), kept.end(), s) == kept.end())
            kept.push_back(s);
    }
    values.swap(kept);
}
} // namespace

void InvertebrateSpeciesProfile::sanitize() {
    if (id.empty()) id = "invertebrate";
    if (commonName.empty()) commonName = id;
    if (scientificName.empty()) scientificName = id;
    const int cat = static_cast<int>(category);
    if (cat < 0 || cat >= static_cast<int>(InvertebrateCategory::Count))
        category = InvertebrateCategory::PollinatingInsect;
    const int rep = static_cast<int>(representation);
    if (rep < 0 ||
        rep >= static_cast<int>(InvertebrateRepresentation::Count))
        representation = InvertebrateRepresentation::Individual;
    const int pat = static_cast<int>(activityPattern);
    if (pat < 0 ||
        pat >= static_cast<int>(InvertebrateActivityPattern::Count))
        activityPattern = InvertebrateActivityPattern::Diurnal;
    if (representation == InvertebrateRepresentation::Colony &&
        !(category == InvertebrateCategory::Bee ||
          category == InvertebrateCategory::Ant))
        representation = InvertebrateRepresentation::Individual;
    dedupStrings(hostPlantSpeciesIds);
    dedupStrings(preySpeciesIds);
    dedupStrings(consumedByWildlifeSpeciesIds);

    bodyLengthMeters = clampFinite(bodyLengthMeters, 0.02f, 0.0005f, 2.0f);
    bodyHeightMeters = clampFinite(bodyHeightMeters, 0.01f, 0.0003f, 1.0f);
    bodyMassKg = clampFinite(bodyMassKg, 0.0001f, 1.0e-7f, 5.0f);
    wingSpanMeters = clampFinite(wingSpanMeters, 0.0f, 0.0f, 4.0f);
    visualScale = clampFinite(visualScale, 1.0f, 0.05f, 20.0f);
    if (hasWings && wingSpanMeters <= 0.0f)
        wingSpanMeters = bodyLengthMeters * 1.4f;
    for (int i = 0; i < 3; ++i) {
        bodyColor[i] = clampFinite(bodyColor[i], 0.3f, 0.0f, 1.0f);
        secondaryColor[i] = clampFinite(secondaryColor[i], 0.5f, 0.0f, 1.0f);
        accentColor[i] = clampFinite(accentColor[i], 0.1f, 0.0f, 1.0f);
    }

    minActivityTemperatureC =
        clampFinite(minActivityTemperatureC, 5.0f, -30.0f, 30.0f);
    maxActivityTemperatureC =
        clampFinite(maxActivityTemperatureC, 38.0f, minActivityTemperatureC + 1.0f,
                    70.0f);
    preferredMinTemperatureC = clampFinite(
        preferredMinTemperatureC, 15.0f, minActivityTemperatureC,
        maxActivityTemperatureC);
    preferredMaxTemperatureC = clampFinite(
        preferredMaxTemperatureC, 28.0f, minActivityTemperatureC,
        maxActivityTemperatureC);
    if (preferredMaxTemperatureC < preferredMinTemperatureC)
        std::swap(preferredMaxTemperatureC, preferredMinTemperatureC);
    preferredMoistureMin =
        clampFinite(preferredMoistureMin, 0.15f, 0.0f, 1.0f);
    preferredMoistureMax =
        clampFinite(preferredMoistureMax, 0.85f, 0.0f, 1.0f);
    if (preferredMoistureMax < preferredMoistureMin)
        std::swap(preferredMoistureMax, preferredMoistureMin);
    maxWindExposure = clampFinite(maxWindExposure, 0.75f, 0.0f, 1.0f);
    maxPrecipitation = clampFinite(maxPrecipitation, 0.65f, 0.0f, 1.0f);
    droughtTolerance = clampFinite(droughtTolerance, 0.45f, 0.0f, 1.0f);
    frostTolerance = clampFinite(frostTolerance, 0.15f, 0.0f, 1.0f);
    snowTolerance = clampFinite(snowTolerance, 0.10f, 0.0f, 1.0f);
    activitySeasonStart =
        clampFinite(activitySeasonStart, 0.15f, 0.0f, 1.0f);
    activitySeasonEnd = clampFinite(activitySeasonEnd, 0.85f, 0.0f, 1.0f);
    if (activitySeasonEnd < activitySeasonStart)
        std::swap(activitySeasonStart, activitySeasonEnd);
    overwinteringSurvival =
        clampFinite(overwinteringSurvival, 0.35f, 0.0f, 1.0f);
    dailyActivitySpan = clampFinite(dailyActivitySpan, 0.60f, 0.05f, 1.0f);

    flightSpeedMps = clampFinite(flightSpeedMps, 3.0f, 0.0f, 60.0f);
    walkSpeedMps = clampFinite(walkSpeedMps, 0.20f, 0.0f, 10.0f);
    maxFlightAltitudeMeters =
        clampFinite(maxFlightAltitudeMeters, 3.0f, 0.0f, 200.0f);
    forageRangeMeters = clampFinite(forageRangeMeters, 90.0f, 2.0f, 5000.0f);
    dispersalDistanceMeters =
        clampFinite(dispersalDistanceMeters, 180.0f, 0.0f, 10000.0f);
    homeRangeRadiusMeters =
        clampFinite(homeRangeRadiusMeters, 120.0f, 2.0f, 10000.0f);

    nectarPreference = clampFinite(nectarPreference, 0.0f, 0.0f, 1.0f);
    pollenPreference = clampFinite(pollenPreference, 0.0f, 0.0f, 1.0f);
    leafHerbivoryRate = clampFinite(leafHerbivoryRate, 0.0f, 0.0f, 10.0f);
    flowerHerbivoryRate =
        clampFinite(flowerHerbivoryRate, 0.0f, 0.0f, 10.0f);
    fruitHerbivoryRate = clampFinite(fruitHerbivoryRate, 0.0f, 0.0f, 10.0f);
    rootHerbivoryRate = clampFinite(rootHerbivoryRate, 0.0f, 0.0f, 10.0f);
    predationRate = clampFinite(predationRate, 0.0f, 0.0f, 10.0f);
    decompositionRate = clampFinite(decompositionRate, 0.0f, 0.0f, 20.0f);
    soilProcessingRate = clampFinite(soilProcessingRate, 0.0f, 0.0f, 20.0f);
    mycorrhizalGrowthRate =
        clampFinite(mycorrhizalGrowthRate, 0.0f, 0.0f, 10.0f);
    nutrientExchangeRate =
        clampFinite(nutrientExchangeRate, 0.0f, 0.0f, 10.0f);
    pollinationEfficiency =
        clampFinite(pollinationEfficiency, 0.0f, 0.0f, 1.0f);
    flowerConstancy = clampFinite(flowerConstancy, 0.5f, 0.0f, 1.0f);
    feedingRateKgPerDay =
        clampFinite(feedingRateKgPerDay, 0.001f, 0.0f, 100.0f);

    baseDensityPerSquareKm =
        clampFinite(baseDensityPerSquareKm, 100.0f, 0.0f, 1.0e7f);
    maxPopulationPerCell =
        clampFinite(maxPopulationPerCell, 500.0f, 1.0f, 1.0e7f);
    growthRate = clampFinite(growthRate, 0.8f, 0.0f, 20.0f);
    mortalityRate = clampFinite(mortalityRate, 0.15f, 0.0f, 20.0f);
    generationYears = clampFinite(generationYears, 0.25f, 0.01f, 50.0f);
    maturityYears = clampFinite(maturityYears, 0.08f, 0.0f, generationYears);
    fecundity = clampFinite(fecundity, 8.0f, 0.0f, 10000.0f);
    baseSoilBiomassKgPerCell =
        clampFinite(baseSoilBiomassKgPerCell, 0.0f, 0.0f, 10000.0f);
    microbeActivityRate =
        clampFinite(microbeActivityRate, 0.0f, 0.0f, 20.0f);
    fungalActivityRate = clampFinite(fungalActivityRate, 0.0f, 0.0f, 20.0f);
    earthwormActivityRate =
        clampFinite(earthwormActivityRate, 0.0f, 0.0f, 20.0f);
    decompositionEfficiency =
        clampFinite(decompositionEfficiency, 0.0f, 0.0f, 2.0f);
    mineralizationFraction =
        clampFinite(mineralizationFraction, 0.06f, 0.0f, 1.0f);
    organicCarbonFraction =
        clampFinite(organicCarbonFraction, 0.25f, 0.0f, 1.0f);
    soilDisturbanceRate =
        clampFinite(soilDisturbanceRate, 0.0f, 0.0f, 10.0f);
    mycorrhizalCompatibility =
        clampFinite(mycorrhizalCompatibility, 0.0f, 0.0f, 1.0f);
    networkEdgeRadiusMeters =
        clampFinite(networkEdgeRadiusMeters, 48.0f, 4.0f, 1000.0f);
    networkGrowthRate = clampFinite(networkGrowthRate, 0.0f, 0.0f, 10.0f);
    networkDecayRate = clampFinite(networkDecayRate, 0.02f, 0.0f, 5.0f);

    colonyFoundingWorkers =
        clampFinite(colonyFoundingWorkers, 40.0f, 1.0f, 100000.0f);
    colonyMaxWorkers =
        clampFinite(colonyMaxWorkers, 800.0f, colonyFoundingWorkers, 1.0e6f);
    colonyForageRate =
        clampFinite(colonyForageRate, 0.12f, 0.0f, 100.0f);
    colonyFoodCapacity =
        clampFinite(colonyFoodCapacity, 40.0f, 0.1f, 1.0e6f);
    colonyBroodRate = clampFinite(colonyBroodRate, 0.08f, 0.0f, 10.0f);
    colonyMortalityRate =
        clampFinite(colonyMortalityRate, 0.05f, 0.0f, 5.0f);
    colonyForagingRadiusMeters = clampFinite(
        colonyForagingRadiusMeters, 180.0f, 2.0f, 10000.0f);
    colonySwarmThreshold =
        clampFinite(colonySwarmThreshold, 0.75f, 0.0f, 1.0f);

    if (representation == InvertebrateRepresentation::Colony) {
        hasWings = category == InvertebrateCategory::Bee ? true : hasWings;
        swarming = true;
    }
    if (representation == InvertebrateRepresentation::FungalNetwork) {
        networkGrowthRate = std::max(networkGrowthRate, 0.05f);
    }
}
