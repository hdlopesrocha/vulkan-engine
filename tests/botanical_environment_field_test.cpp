// CPU contract test for Task 26 integrated climate, hydrology and
// environmental fields: unified sample model, seasonal evaluation, climate
// zones, orographic precipitation, flow/watershed proxies, soil drainage,
// adapters to existing engine fields, disturbances, seven reproducible
// landscape scenarios, tile cache continuity, serialization and performance.
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "src/core/io/DocumentJson.hpp"
#include "src/world/botanical/BotanicalClimateWeights.hpp"
#include "src/world/botanical/BotanicalCommunityGenerator.hpp"
#include "src/world/botanical/BotanicalEnvironmentalField.hpp"
#include "src/world/botanical/BotanicalEnvironmentalRegionSummary.hpp"
#include "src/world/botanical/BotanicalEnvironmentalSample.hpp"
#include "src/world/botanical/BotanicalEnvironmentalSettings.hpp"
#include "src/world/botanical/BotanicalEnvironmentalTileCache.hpp"

namespace {

int g_checks = 0;
int g_failures = 0;
void check(bool condition, const std::string& what) {
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::fprintf(stderr, "FAIL: %s\n", what.c_str());
    }
}

bool bounded(float v, float lo, float hi) {
    return std::isfinite(v) && v >= lo - 1e-4f && v <= hi + 1e-4f;
}

void testSettingsAndField() {
    BotanicalEnvironmentalSettings s;
    std::string error;
    check(s.validate(&error), "environment settings validate: " + error);
    const std::string json = documentJsonString(s.toJson());
    BotanicalEnvironmentalSettings loaded;
    check(loaded.fromJson(documentJsonParseOrNull(json), &error),
          "environment settings JSON round-trip: " + error);
    check(loaded.sizeMeters == s.sizeMeters && loaded.seed == s.seed &&
              loaded.baseTemperatureC == s.baseTemperatureC &&
              loaded.basePrecipitationMm == s.basePrecipitationMm &&
              loaded.windSpeedMps == s.windSpeedMps &&
              loaded.seasonProgress == s.seasonProgress &&
              loaded.latitudeDegrees == s.latitudeDegrees &&
              loaded.seasonalTemperatureAmplitudeC ==
                  s.seasonalTemperatureAmplitudeC &&
              loaded.seasonalPrecipitationAmplitude ==
                  s.seasonalPrecipitationAmplitude &&
              loaded.baseHumidity == s.baseHumidity &&
              loaded.baseSoilType == s.baseSoilType,
          "environment settings fields preserved through JSON");
    BotanicalEnvironmentalSettings broken = s;
    broken.sizeMeters = -1.0f;
    check(!broken.validate(&error), "invalid size rejected");
    broken = s;
    broken.baseSoilMoisture = 2.0f;
    check(!broken.validate(&error), "invalid moisture rejected");
    broken = s;
    broken.latitudeDegrees = 120.0f;
    check(!broken.validate(&error), "invalid latitude rejected");
    broken = s;
    broken.seasonalPrecipitationAmplitude = 2.0f;
    check(!broken.validate(&error), "invalid seasonal amplitude rejected");
    broken = s;
    broken.baseSoilType = static_cast<BotanicalSoilType>(99);
    check(!broken.validate(&error), "invalid soil type rejected");
    geojson::Value badJson;
    badJson.type = geojson::Value::Type::Object;
    geojson::Value soilField;
    soilField.type = geojson::Value::Type::Number;
    soilField.number = 99;
    documentJsonSetMember(badJson, "baseSoilType", soilField);
    BotanicalEnvironmentalSettings rejected;
    check(!rejected.fromJson(badJson, &error),
          "invalid soil type JSON rejected");

    BotanicalEnvironmentalField field(s);
    BotanicalEnvironmentalField field2(s);
    const auto a = field.sample(123.5f, -456.25f);
    const auto b = field2.sample(123.5f, -456.25f);
    check(a.elevationMeters == b.elevationMeters &&
              a.temperatureC == b.temperatureC &&
              a.precipitationMmPerYear == b.precipitationMmPerYear &&
              a.soilMoisture == b.soilMoisture &&
              a.vegetationSuitability == b.vegetationSuitability &&
              a.runoff == b.runoff && a.waterProximity == b.waterProximity &&
              a.watershedId == b.watershedId &&
              a.flowAccumulation == b.flowAccumulation &&
              a.humidity == b.humidity,
          "environmental field deterministic");
    check(std::isfinite(a.elevationMeters) && bounded(a.soilMoisture, 0, 1) &&
              bounded(a.runoff, 0, 1.5f) && bounded(a.waterProximity, 0, 1) &&
              bounded(a.vegetationSuitability, 0, 1) &&
              bounded(a.droughtStress, 0, 1) &&
              bounded(a.surfaceWaterFraction, 0, 1) &&
              bounded(a.humidity, 0, 1) && bounded(a.flowAccumulation, 0, 1) &&
              bounded(a.aspectDegrees, 0, 360) && a.watershedId != 0u &&
              bounded(a.soilDrainage, 0, 1) && bounded(a.soilRetention, 0, 1) &&
              bounded(a.floodStress, 0, 1) &&
              bounded(a.saturationStress, 0, 1) &&
              bounded(a.waterScarcityStress, 0, 1) &&
              bounded(a.windStress, 0, 1) &&
              bounded(a.disturbanceStress, 0, 1),
          "all environmental fields bounded and finite");
    const auto near = field.sample(123.9f, -456.25f);
    check(std::fabs(a.elevationMeters - near.elevationMeters) < 12.0f &&
              std::fabs(a.soilMoisture - near.soilMoisture) < 0.12f &&
              std::fabs(a.temperatureC - near.temperatureC) < 0.8f &&
              std::fabs(a.humidity - near.humidity) < 0.2f,
          "environmental fields spatially coherent");
    const auto repeated = field.sample(123.5f, -456.25f);
    check(repeated.elevationMeters == a.elevationMeters &&
              repeated.soilMoisture == a.soilMoisture &&
              repeated.vegetationSuitability == a.vegetationSuitability &&
              repeated.flowAccumulation == a.flowAccumulation &&
              repeated.aspectRadians == a.aspectRadians &&
              repeated.drainageDirectionX == a.drainageDirectionX &&
              repeated.drainageDirectionZ == a.drainageDirectionZ,
          "world sample independent of evaluation order/context");

    // Landscape survey: hydrology/climate/vegetation coherence.
    float sumRunoff = 0.0f, sumMoisture = 0.0f, sumSuitability = 0.0f;
    float maxRunoff = 0.0f, maxWater = 0.0f, maxHumidity = 0.0f;
    int wetPoints = 0, dryPoints = 0;
    float wetSuit = 0.0f, drySuit = 0.0f;
    for (int iz = 0; iz < 20; ++iz) {
        for (int ix = 0; ix < 20; ++ix) {
            const auto e = field.sample(static_cast<float>(ix) * 180.0f,
                                        static_cast<float>(iz) * 180.0f);
            sumRunoff += e.runoff;
            sumMoisture += e.soilMoisture;
            sumSuitability += e.vegetationSuitability;
            maxRunoff = std::max(maxRunoff, e.runoff);
            maxWater = std::max(maxWater, e.waterProximity);
            maxHumidity = std::max(maxHumidity, e.humidity);
            if (e.soilMoisture > 0.55f) {
                wetSuit += e.vegetationSuitability;
                ++wetPoints;
            } else if (e.soilMoisture < 0.25f) {
                drySuit += e.vegetationSuitability;
                ++dryPoints;
            }
            check(std::isfinite(e.temperatureC) &&
                      std::isfinite(e.precipitationMmPerYear) &&
                      std::isfinite(e.runoff) && e.temperatureC > -40.0f &&
                      e.temperatureC < 60.0f &&
                      e.precipitationMmPerYear >= 20.0f &&
                      e.precipitationMmPerYear <= 6000.0f &&
                      e.streamOrder <= 4u,
                  "landscape climate/hydrology values finite and plausible");
        }
    }
    check(sumRunoff > 0.0f && sumMoisture > 0.0f && sumSuitability > 0.0f &&
              maxWater > 0.0f && maxHumidity > 0.3f && maxRunoff > 0.05f,
          "landscape survey produces runoff/moisture/suitability/water/humidity");
    check(wetPoints == 0 || dryPoints == 0 ||
              wetSuit / static_cast<float>(std::max(1, wetPoints)) >
                  drySuit / static_cast<float>(std::max(1, dryPoints)),
          "wetter sites support higher vegetation suitability than dry sites");

    // Elevation/lapse relationship: raising the land by 1000 m lowers mean
    // temperature by roughly the configured lapse rate.
    BotanicalEnvironmentalSettings high = s;
    high.baseElevationMeters = s.baseElevationMeters + 1000.0f;
    high.waterLevelMeters = s.waterLevelMeters + 1000.0f;
    const BotanicalEnvironmentalField highField(high);
    float lowTemp = 0.0f, highTemp = 0.0f, lowElev = 0.0f, highElev = 0.0f;
    for (int i = 0; i < 64; ++i) {
        const float x = static_cast<float>(i) * 97.0f;
        const float z = static_cast<float>(i % 9) * 311.0f;
        const auto lo = field.sample(x, z);
        const auto hi = highField.sample(x, z);
        lowTemp += lo.meanTemperatureC;
        highTemp += hi.meanTemperatureC;
        lowElev += lo.elevationMeters;
        highElev += hi.elevationMeters;
    }
    check(highElev > lowElev + 60000.0f &&
              lowTemp - highTemp > 5.0f * 64.0f &&
              lowTemp - highTemp < 7.0f * 64.0f,
          "elevation lapse cools temperature ~6 C per 1000 m");

    // Continuous climate zones: normalized weights, plausible dominants.
    auto synthetic = [&](float temp, float precip, float elev,
                         float seasonVar) {
        BotanicalEnvironmentalSample e;
        e.temperatureC = temp;
        e.meanTemperatureC = temp;
        e.precipitationMmPerYear = precip;
        e.elevationMeters = elev;
        e.seasonalPrecipVariation = seasonVar;
        e.seasonalTemperatureOffsetC = seasonVar * 12.0f;
        return BotanicalEnvironmentalField::climateWeights(e);
    };
    const auto wArid = synthetic(28.0f, 120.0f, 200.0f, 0.35f);
    const auto wSemiArid = synthetic(21.0f, 350.0f, 300.0f, 0.35f);
    const auto wMed = synthetic(17.0f, 650.0f, 300.0f, 0.55f);
    const auto wTemperate = synthetic(11.0f, 900.0f, 300.0f, 0.25f);
    const auto wContinental = synthetic(5.0f, 550.0f, 300.0f, 0.75f);
    const auto wOceanic = synthetic(11.0f, 1200.0f, 300.0f, 0.12f);
    const auto wTropical = synthetic(26.0f, 2000.0f, 200.0f, 0.35f);
    const auto wAlpine = synthetic(2.0f, 900.0f, 2600.0f, 0.35f);
    const auto wBoreal = synthetic(-3.0f, 500.0f, 300.0f, 0.45f);
    for (const auto* weights :
         {&wArid, &wSemiArid, &wMed, &wTemperate, &wContinental, &wOceanic,
          &wTropical, &wAlpine, &wBoreal}) {
        check(weights->valid(), "climate weights normalized");
    }
    check(wArid.dominant() == BotanicalClimateZone::Arid,
          "arid climate zone dominant");
    check(wSemiArid.dominant() == BotanicalClimateZone::SemiArid,
          "semi-arid climate zone dominant");
    check(wMed.dominant() == BotanicalClimateZone::Mediterranean,
          "Mediterranean climate zone dominant");
    check(wTemperate.dominant() == BotanicalClimateZone::Temperate,
          "temperate climate zone dominant");
    check(wContinental.dominant() == BotanicalClimateZone::Continental,
          "continental climate zone dominant");
    check(wOceanic.dominant() == BotanicalClimateZone::Oceanic,
          "oceanic climate zone dominant");
    check(wTropical.dominant() == BotanicalClimateZone::Tropical,
          "tropical climate zone dominant");
    check(wAlpine.dominant() == BotanicalClimateZone::Alpine,
          "alpine climate zone dominant");
    check(wBoreal.dominant() == BotanicalClimateZone::Boreal,
          "boreal climate zone dominant");
    check(wMed.weight(BotanicalClimateZone::Mediterranean) > 0.25f &&
              wMed.weight(BotanicalClimateZone::Temperate) > 0.01f &&
              wMed.normalizedEntropy() > 0.1f &&
              wMed.normalizedEntropy() < 1.0f,
          "climate zones are continuous with transition weights");
    check(std::string(botanicalClimateZoneName(
                  BotanicalClimateZone::Mediterranean)) == "Mediterranean" &&
              std::string(botanicalSoilTypeName(BotanicalSoilType::Clay)) ==
                  "Clay",
          "climate/soil names stable");

    // Habitat conversion feeds ecology and carries bounded disturbance.
    const BotanicalHabitatSample habitat = field.habitatAt(500.0f, 600.0f);
    const BotanicalBiome biome =
        BotanicalCommunityGenerator::dominantBiome(habitat);
    check(static_cast<int>(biome) < static_cast<int>(BotanicalBiome::Count),
          "environment field maps into valid ecology habitat/biome");
    const auto at500 = field.sample(500.0f, 600.0f);
    check(habitat.soilMoisture == at500.soilMoisture &&
              habitat.temperatureC == at500.temperatureC &&
              habitat.annualPrecipitationMm == at500.precipitationMmPerYear &&
              habitat.disturbance == at500.disturbanceStress,
          "habitat conversion preserves climate/moisture/disturbance fields");
}

void testSeasonalClimateHydrology() {
    BotanicalEnvironmentalSettings s;
    s.latitudeDegrees = 38.7f;
    s.baseTemperatureC = 18.0f;
    s.basePrecipitationMm = 720.0f;
    s.seasonalTemperatureAmplitudeC = 9.0f;
    s.seasonalPrecipitationAmplitude = 0.45f;
    s.seasonalMoistureAmplitude = 0.35f;
    const BotanicalEnvironmentalField field(s);
    float winterTemp = 0.0f, summerTemp = 0.0f;
    float winterMoist = 0.0f, summerMoist = 0.0f;
    float winterDrought = 0.0f, summerDrought = 0.0f;
    float winterPrecip = 0.0f, summerPrecip = 0.0f;
    float winterScarcity = 0.0f, summerScarcity = 0.0f;
    float winterFlood = 0.0f, summerFlood = 0.0f;
    for (int i = 0; i < 64; ++i) {
        const float x = static_cast<float>(i) * 173.0f;
        const float z = static_cast<float>((i * 7) % 13) * 229.0f;
        const auto winter = field.sampleAtSeason(x, z, 0.0f);
        const auto summer = field.sampleAtSeason(x, z, 0.5f);
        winterTemp += winter.temperatureC;
        summerTemp += summer.temperatureC;
        winterMoist += winter.soilMoisture;
        summerMoist += summer.soilMoisture;
        winterDrought += winter.droughtStress;
        summerDrought += summer.droughtStress;
        winterPrecip += winter.seasonalPrecipitationFactor;
        summerPrecip += summer.seasonalPrecipitationFactor;
        winterScarcity += winter.waterScarcityStress;
        summerScarcity += summer.waterScarcityStress;
        winterFlood += winter.floodStress;
        summerFlood += summer.floodStress;
        const auto timeSample = field.sampleAtTime(x, z, 365.0f * 0.5f);
        check(std::fabs(timeSample.temperatureC - summer.temperatureC) < 1e-3f &&
                  std::fabs(timeSample.soilMoisture - summer.soilMoisture) < 1e-3f,
              "day-of-year evaluation matches direct seasonal phase");
        check(winter.seasonProgress == 0.0f && summer.seasonProgress == 0.5f,
              "season phase stored in sample");
    }
    check(summerTemp > winterTemp + 5.0f * 64.0f,
          "summer is warmer than winter");
    check(winterMoist > summerMoist + 0.05f * 64.0f,
          "winter soil moisture exceeds summer catchment moisture");
    check(summerDrought > winterDrought && summerScarcity > winterScarcity,
          "summer seasonal water scarcity raises drought/scarcity stress");
    check(winterPrecip > summerPrecip &&
              winterFlood >= summerFlood,
          "winter wet season increases precipitation/flood response");
    // Southern hemisphere flips the thermal cycle.
    BotanicalEnvironmentalSettings south = s;
    south.latitudeDegrees = -38.7f;
    const BotanicalEnvironmentalField southField(south);
    const auto southJan = southField.sampleAtSeason(120.0f, 80.0f, 0.0f);
    const auto northJan = field.sampleAtSeason(120.0f, 80.0f, 0.0f);
    check(southJan.temperatureC > northJan.temperatureC,
          "southern hemisphere seasonal temperature cycle is inverted");
}

void testOrographicAndHydrology() {
    BotanicalEnvironmentalSettings s;
    s.reliefMeters = 900.0f;
    s.sizeMeters = 12000.0f;
    s.regionalReliefDistanceMeters = 2400.0f;
    s.prevailingWindDirectionDeg = 0.0f; // wind travels toward +X
    s.basePrecipitationMm = 900.0f;
    s.orographicPrecipitation = 0.6f;
    const BotanicalEnvironmentalField field(s);
    float windwardFactorSum = 0.0f, leewardFactorSum = 0.0f;
    float windwardPrecip = 0.0f, leewardPrecip = 0.0f;
    int windwardCount = 0, leewardCount = 0;
    float corrX = 0.0f, corrY = 0.0f;
    for (int iz = 0; iz < 48; ++iz) {
        for (int ix = 0; ix < 48; ++ix) {
            const auto e = field.sample(static_cast<float>(ix) * 211.0f - 4000.0f,
                                        static_cast<float>(iz) * 211.0f - 4000.0f);
            corrX += e.windwardFactor;
            corrY += e.orographicFactor;
            if (e.windwardFactor > 0.62f && e.rainShadow < 0.25f) {
                windwardFactorSum += e.orographicFactor;
                windwardPrecip += e.precipitationMmPerYear;
                ++windwardCount;
            } else if (e.rainShadow > 0.38f && e.windwardFactor < 0.42f) {
                leewardFactorSum += e.orographicFactor;
                leewardPrecip += e.precipitationMmPerYear;
                ++leewardCount;
            }
        }
    }
    check(windwardCount > 20 && leewardCount > 20,
          "orographic survey has windward and leeward samples");
    if (windwardCount > 0 && leewardCount > 0) {
        check(windwardFactorSum / static_cast<float>(windwardCount) >
                  1.15f * leewardFactorSum / static_cast<float>(leewardCount),
              "windward orographic factor exceeds leeward rain-shadow factor");
        check(windwardPrecip / static_cast<float>(windwardCount) >
                  0.90f * leewardPrecip / static_cast<float>(leewardCount),
              "windward precipitation exceeds leeward rain-shadow precipitation");
    }
    check(corrX > 0.0f && corrY > 0.0f, "orographic survey sums positive");

    // Downslope drainage direction follows terrain gradient.
    float downhillAgreement = 0.0f;
    int downhillCount = 0;
    for (int i = 0; i < 80; ++i) {
        const float x = static_cast<float>(i) * 137.0f - 2500.0f;
        const float z = static_cast<float>((i * 11) % 23) * 163.0f - 1800.0f;
        const auto e = field.sample(x, z);
        if (e.slope < 0.015f) continue;
        const float dirLen =
            std::sqrt(e.drainageDirectionX * e.drainageDirectionX +
                      e.drainageDirectionZ * e.drainageDirectionZ);
        if (std::fabs(dirLen - 1.0f) > 1e-3f) continue;
        const float eps = 1.0f;
        const float downstream =
            field.elevationAt(x + e.drainageDirectionX * eps,
                              z + e.drainageDirectionZ * eps);
        const float upstream =
            field.elevationAt(x - e.drainageDirectionX * eps,
                              z - e.drainageDirectionZ * eps);
        ++downhillCount;
        if (downstream <= upstream) downhillAgreement += 1.0f;
    }
    check(downhillCount > 20 &&
              downhillAgreement / static_cast<float>(downhillCount) > 0.85f,
          "drainage direction points downhill consistently");
    // Flow accumulation/stream order/watershed consistency.
    int flowBands = 0;
    int flowSamples = 0;
    for (int i = 0; i < 120; ++i) {
        const auto e = field.sample(static_cast<float>(i) * 233.0f - 5000.0f,
                                    static_cast<float>((i * 17) % 31) * 191.0f);
        const std::uint8_t expectedOrder =
            e.flowAccumulation > 0.82f   ? 4u
            : e.flowAccumulation > 0.68f ? 3u
            : e.flowAccumulation > 0.48f ? 2u
            : e.flowAccumulation > 0.28f ? 1u
                                         : 0u;
        if (e.streamOrder == expectedOrder) ++flowBands;
        ++flowSamples;
        check(e.watershedId != 0u && bounded(e.flowAccumulation, 0, 1) &&
                  bounded(e.riverStrength, 0, 1) &&
                  bounded(e.wetlandFraction, 0, 1) &&
                  bounded(e.lakeFraction, 0, 1),
              "hydrology fields bounded and watershed identified");
        // Surface water is consistent with river/lake/wetland components.
        check(e.surfaceWaterFraction + 1e-4f >=
                  std::max({e.lakeFraction, e.riverStrength,
                            e.wetlandFraction * 0.85f}),
              "surface water fraction includes river/lake/wetland components");
    }
    check(flowSamples > 0 && flowBands == flowSamples,
          "flow accumulation matches stream-order bands");
    // Same watershed id within a compact neighbourhood away from cell edge.
    const auto w0 = field.sample(100.0f, 100.0f);
    bool sameWatershedNeighbour = true;
    for (float dx : {-1.0f, 0.0f, 1.0f}) {
        for (float dz : {-1.0f, 0.0f, 1.0f}) {
            if (field.sample(100.0f + dx, 100.0f + dz).watershedId !=
                w0.watershedId)
                sameWatershedNeighbour = false;
        }
    }
    check(sameWatershedNeighbour, "watershed id stable in local neighbourhood");
    // Tile cache boundary continuity.
    BotanicalEnvironmentalTileCache cache(s, 500.0f, 5, 2);
    const auto& tileA = cache.acquireTile(0, 0, 0.35f);
    const auto& tileB = cache.acquireTile(1, 0, 0.35f);
    check(tileA.size() == 25 && tileB.size() == 25,
          "tile cache produces deterministic resolution grid");
    bool boundaryEqual = true;
    for (int iz = 0; iz < 5; ++iz) {
        const auto& a = tileA[static_cast<std::size_t>(iz * 5 + 4)];
        const auto& b = tileB[static_cast<std::size_t>(iz * 5 + 0)];
        if (a.elevationMeters != b.elevationMeters ||
            a.temperatureC != b.temperatureC ||
            a.soilMoisture != b.soilMoisture ||
            a.precipitationMmPerYear != b.precipitationMmPerYear ||
            a.watershedId != b.watershedId ||
            a.flowAccumulation != b.flowAccumulation)
            boundaryEqual = false;
    }
    check(boundaryEqual,
          "neighbouring tile boundaries agree on shared environmental values");
    const std::size_t hitsBefore = cache.hits();
    cache.acquireTile(0, 0, 0.35f);
    check(cache.hits() == hitsBefore + 1 && cache.tileCount() == 2 &&
              cache.misses() == 2,
          "tile cache hit/miss accounting deterministic");
    cache.acquireTile(2, 0, 0.35f);
    check(cache.evictions() == 1 && cache.tileCount() == 2 &&
              cache.memoryBytes() > 0,
          "tile cache bounds capacity and tracks memory");
    check(cache.invalidateTile(2, 0) && cache.tileCount() == 1,
          "tile cache incremental invalidation");
    cache.setSettings(s);
    check(cache.tileCount() == 0, "tile cache settings replacement clears entries");
}

void testSoilsSeasonsScenariosAndDisturbances() {
    // Soil drainage classes: clay retains more and drains less than sand.
    check(botanicalSoilRetention(BotanicalSoilType::Clay) >
              botanicalSoilRetention(BotanicalSoilType::Sand) &&
              botanicalSoilDrainage(BotanicalSoilType::Sand) >
                  botanicalSoilDrainage(BotanicalSoilType::Clay) &&
              botanicalSoilInfiltration(BotanicalSoilType::Sand) >
                  botanicalSoilInfiltration(BotanicalSoilType::Clay),
          "soil texture coefficients differentiate drainage/retention");
    BotanicalEnvironmentalSettings sandSettings;
    sandSettings.baseSoilType = BotanicalSoilType::Sand;
    sandSettings.basePrecipitationMm = 900.0f;
    BotanicalEnvironmentalSettings claySettings = sandSettings;
    claySettings.baseSoilType = BotanicalSoilType::Clay;
    const BotanicalEnvironmentalField sandField(sandSettings);
    const BotanicalEnvironmentalField clayField(claySettings);
    float sandMoisture = 0.0f, clayMoisture = 0.0f;
    float sandRunoff = 0.0f, clayRunoff = 0.0f;
    float sandDrainage = 0.0f, clayDrainage = 0.0f;
    float sandSat = 0.0f, claySat = 0.0f;
    for (int i = 0; i < 64; ++i) {
        const float x = static_cast<float>(i) * 157.0f;
        const float z = static_cast<float>((i * 5) % 19) * 131.0f;
        const auto sand = sandField.sample(x, z);
        const auto clay = clayField.sample(x, z);
        sandMoisture += sand.soilMoisture;
        clayMoisture += clay.soilMoisture;
        sandRunoff += sand.runoff;
        clayRunoff += clay.runoff;
        sandDrainage += sand.soilDrainage;
        clayDrainage += clay.soilDrainage;
        sandSat += sand.saturationStress;
        claySat += clay.saturationStress;
        check(sand.soilType == BotanicalSoilType::Sand ||
                  sand.soilType == BotanicalSoilType::Rocky,
              "sand soil type preserved where not rocky");
        check(clay.soilType == BotanicalSoilType::Clay ||
                  clay.soilType == BotanicalSoilType::Rocky,
              "clay soil type preserved where not rocky");
    }
    check(clayMoisture > sandMoisture && clayRunoff > sandRunoff &&
              sandDrainage > clayDrainage && claySat >= sandSat,
          "clay holds more moisture with higher runoff/saturation, sand drains");

    // Weather intensity coupling.
    BotanicalEnvironmentalSettings wet = BotanicalEnvironmentalSettings{};
    wet.weatherIntensity = 0.9f;
    BotanicalEnvironmentalSettings calm = BotanicalEnvironmentalSettings{};
    calm.weatherIntensity = 0.1f;
    const BotanicalEnvironmentalField wetField(wet), calmField(calm);
    float wetPrecip = 0.0f, calmPrecip = 0.0f;
    for (int i = 0; i < 20; ++i) {
        wetPrecip += wetField.sample(static_cast<float>(i) * 350.0f, 500.0f)
                         .precipitationMmPerYear;
        calmPrecip += calmField.sample(static_cast<float>(i) * 350.0f, 500.0f)
                          .precipitationMmPerYear;
    }
    check(wetPrecip > calmPrecip,
          "higher weather intensity increases precipitation field");

    // Scenario 1: mountain range windward/leeward precipitation contrast.
    BotanicalEnvironmentalSettings mountain;
    mountain.reliefMeters = 1200.0f;
    mountain.sizeMeters = 12000.0f;
    mountain.regionalReliefDistanceMeters = 3000.0f;
    mountain.prevailingWindDirectionDeg = 90.0f;
    mountain.basePrecipitationMm = 800.0f;
    mountain.orographicPrecipitation = 0.6f;
    const BotanicalEnvironmentalField mountainField(mountain);
    float mWind = 0.0f, mLee = 0.0f;
    int mWindN = 0, mLeeN = 0;
    for (int iz = 0; iz < 40; ++iz) {
        for (int ix = 0; ix < 40; ++ix) {
            const auto e = mountainField.sample(
                static_cast<float>(ix) * 300.0f - 5000.0f,
                static_cast<float>(iz) * 300.0f - 5000.0f);
            if (e.windwardFactor > 0.62f && e.rainShadow < 0.22f) {
                mWind += e.precipitationMmPerYear;
                ++mWindN;
            } else if (e.rainShadow > 0.4f && e.windwardFactor < 0.42f) {
                mLee += e.precipitationMmPerYear;
                ++mLeeN;
            }
        }
    }
    check(mWindN > 0 && mLeeN > 0 && mWindN + mLeeN > 0,
          "mountain range scenario yields windward and leeward samples");
    if (mWindN > 0 && mLeeN > 0)
        check(mWind / static_cast<float>(mWindN) >
                  mLee / static_cast<float>(mLeeN),
              "mountain windward precipitation exceeds leeward");

    // Scenario 2: Mediterranean catchment seasonal water scarcity.
    BotanicalEnvironmentalSettings med;
    med.latitudeDegrees = 38.7f;
    med.basePrecipitationMm = 620.0f;
    med.baseTemperatureC = 18.0f;
    med.seasonalPrecipitationAmplitude = 0.55f;
    med.seasonalMoistureAmplitude = 0.35f;
    med.seasonalTemperatureAmplitudeC = 10.0f;
    const BotanicalEnvironmentalField medField(med);
    float medWinterMoist = 0.0f, medSummerMoist = 0.0f;
    float medSummerScarcity = 0.0f;
    for (int i = 0; i < 64; ++i) {
        const float x = static_cast<float>(i) * 111.0f;
        const float z = static_cast<float>((i * 3) % 17) * 151.0f;
        medWinterMoist += medField.sampleAtSeason(x, z, 0.0f).soilMoisture;
        const auto summer = medField.sampleAtSeason(x, z, 0.5f);
        medSummerMoist += summer.soilMoisture;
        medSummerScarcity += summer.waterScarcityStress;
    }
    check(medWinterMoist > medSummerMoist + 0.1f * 64.0f &&
              medSummerScarcity > 0.01f * 64.0f,
          "Mediterranean catchment has stronger summer water scarcity");

    // Scenario 3: river valley riparian vegetation vs surrounding dry sites.
    BotanicalEnvironmentalSettings riverSettings;
    riverSettings.baseElevationMeters = 480.0f;
    riverSettings.waterLevelMeters = 40.0f;
    riverSettings.basePrecipitationMm = 760.0f;
    riverSettings.riverThreshold = 0.14f;
    const BotanicalEnvironmentalField riverField(riverSettings);
    float riparianMoist = 0.0f, dryMoist = 0.0f;
    int riparianN = 0, dryN = 0;
    for (int iz = 0; iz < 40; ++iz) {
        for (int ix = 0; ix < 40; ++ix) {
            const auto e = riverField.sample(
                static_cast<float>(ix) * 137.0f - 2500.0f,
                static_cast<float>(iz) * 137.0f - 2500.0f);
            if (e.riverStrength > 0.10f && e.slope < 0.35f) {
                riparianMoist += e.soilMoisture;
                ++riparianN;
            } else if (e.waterProximity < 0.25f &&
                       e.surfaceWaterFraction < 0.15f) {
                dryMoist += e.soilMoisture;
                ++dryN;
            }
        }
    }
    check(riparianN > 0 && dryN > 0,
          "river valley survey identifies riparian and dry sites");
    if (riparianN > 0 && dryN > 0)
        check(riparianMoist / static_cast<float>(riparianN) >
                  0.9f * dryMoist / static_cast<float>(dryN),
              "riparian sites hold more soil moisture than dry sites");

    // Scenario 4: wetland and surrounding dry terrain.
    BotanicalEnvironmentalSettings wetlandSettings;
    wetlandSettings.baseElevationMeters = 520.0f;
    wetlandSettings.reliefMeters = 340.0f;
    wetlandSettings.waterLevelMeters = 120.0f;
    wetlandSettings.waterProximityRangeMeters = 120.0f;
    wetlandSettings.riverThreshold = 0.22f;
    wetlandSettings.basePrecipitationMm = 820.0f;
    const BotanicalEnvironmentalField wetlandField(wetlandSettings);
    float wetlandWater = 0.0f, dryAdjacentWater = 0.0f;
    float wetlandSaturation = 0.0f;
    int wetlandN = 0, dryAdjacentN = 0;
    for (int iz = 0; iz < 48; ++iz) {
        for (int ix = 0; ix < 48; ++ix) {
            const auto e = wetlandField.sample(
                static_cast<float>(ix) * 131.0f - 2500.0f,
                static_cast<float>(iz) * 131.0f - 2500.0f);
            if (e.wetlandFraction > 0.20f) {
                wetlandWater += e.waterProximity;
                wetlandSaturation += e.saturationStress;
                ++wetlandN;
            } else if (e.surfaceWaterFraction < 0.25f &&
                       e.wetlandFraction < 0.05f) {
                dryAdjacentWater += e.waterProximity;
                ++dryAdjacentN;
            }
        }
    }
    check(wetlandN > 0 && dryAdjacentN > 0,
          "wetland scenario yields wetland and dry surroundings");
    if (wetlandN > 0 && dryAdjacentN > 0) {
        check(wetlandWater / static_cast<float>(wetlandN) >
                      dryAdjacentWater / static_cast<float>(dryAdjacentN) &&
                  wetlandSaturation > 0.0f,
              "wetlands have greater water proximity/saturation than dry ground");
    }

    // Scenario 5: arid sparse vegetation vs scenario 6 moist temperate
    // woodland.
    BotanicalEnvironmentalSettings arid;
    arid.basePrecipitationMm = 140.0f;
    arid.baseTemperatureC = 26.0f;
    arid.weatherIntensity = 0.1f;
    arid.baseSoilType = BotanicalSoilType::SandyLoam;
    arid.latitudeDegrees = 25.0f;
    const BotanicalEnvironmentalField aridField(arid);
    BotanicalEnvironmentalSettings temperate;
    temperate.basePrecipitationMm = 1100.0f;
    temperate.baseTemperatureC = 12.0f;
    temperate.weatherIntensity = 0.45f;
    temperate.latitudeDegrees = 50.0f;
    temperate.baseSoilType = BotanicalSoilType::Loam;
    const BotanicalEnvironmentalField temperateField(temperate);
    float aridSuit = 0.0f, temperateSuit = 0.0f;
    float aridPrecip = 0.0f, temperatePrecip = 0.0f;
    float aridDrought = 0.0f, temperateDrought = 0.0f;
    for (int i = 0; i < 96; ++i) {
        const float x = static_cast<float>(i) * 173.0f - 3000.0f;
        const float z = static_cast<float>((i * 7) % 29) * 151.0f;
        const auto a = aridField.sample(x, z);
        const auto t = temperateField.sample(x, z);
        aridSuit += a.vegetationSuitability;
        temperateSuit += t.vegetationSuitability;
        aridPrecip += a.precipitationMmPerYear;
        temperatePrecip += t.precipitationMmPerYear;
        aridDrought += a.droughtStress;
        temperateDrought += t.droughtStress;
    }
    check(aridPrecip < temperatePrecip && aridDrought > temperateDrought &&
              aridSuit < 0.75f * temperateSuit &&
              temperateSuit / 96.0f > 0.03f,
          "arid climate shows sparser suitability than moist temperate woodland");

    // Scenario 7: soil drainage difference across landscape.
    BotanicalEnvironmentalSettings drained = BotanicalEnvironmentalSettings{};
    drained.baseSoilType = BotanicalSoilType::Sand;
    BotanicalEnvironmentalSettings retained = BotanicalEnvironmentalSettings{};
    retained.baseSoilType = BotanicalSoilType::Clay;
    const BotanicalEnvironmentalField drainedField(drained);
    const BotanicalEnvironmentalField retainedField(retained);
    float drainedRunoff = 0.0f, retainedRunoff = 0.0f;
    for (int i = 0; i < 64; ++i) {
        const float x = static_cast<float>(i) * 191.0f;
        const float z = static_cast<float>((i * 9) % 23) * 127.0f;
        drainedRunoff += drainedField.sample(x, z).runoff;
        retainedRunoff += retainedField.sample(x, z).runoff;
    }
    check(retainedRunoff > drainedRunoff,
          "landscape clay drainage produces more runoff than sandy soil");

    // Disturbance inputs: wind exposure and seasonal flood/drought coupling.
    BotanicalEnvironmentalSettings windy = BotanicalEnvironmentalSettings{};
    windy.windSpeedMps = 14.0f;
    windy.weatherIntensity = 0.8f;
    const BotanicalEnvironmentalField windyField(windy);
    const auto calmSample = calmField.sample(420.0f, 380.0f);
    const auto windySample = windyField.sample(420.0f, 380.0f);
    check(windySample.windStress > calmSample.windStress &&
              windySample.windExposure >= 0.0f &&
              windySample.windExposure <= 1.0f,
          "wind speed increases bounded wind stress");
    BotanicalEnvironmentalSettings monsoon = med;
    monsoon.basePrecipitationMm = 1600.0f;
    monsoon.weatherIntensity = 0.9f;
    const BotanicalEnvironmentalField monsoonField(monsoon);
    float monsoonFlood = 0.0f, monsoonDrought = 0.0f;
    for (int i = 0; i < 48; ++i) {
        const auto e = monsoonField.sampleAtSeason(static_cast<float>(i) * 97.0f,
                                                   300.0f, 0.0f);
        monsoonFlood += e.floodStress;
        monsoonDrought += e.droughtStress;
        check(bounded(e.floodStress, 0, 1) && bounded(e.droughtStress, 0, 1) &&
                  bounded(e.disturbanceStress, 0, 1),
              "disturbance stresses bounded");
    }
    check(monsoonFlood > 0.0f && monsoonDrought < 0.4f * 48.0f,
          "excess rainfall triggers flood stress without drought");
}

void testExistingFieldAdapters() {
    EnvironmentFieldSample env;
    env.elevationMeters = 320.0f;
    env.slope = 0.22f;
    env.aspectRadians = 0.75f;
    env.normal = glm::vec3(0.2f, 0.95f, 0.24f);
    env.rockExposure = 0.30f;
    env.soilDepthMeters = 0.85f;
    env.soilClass = SoilClass::Loam;
    env.moisture = 0.42f;
    env.climateAvailable = true;
    env.climate.seasonPosition = 0.4f;
    env.climate.temperatureC = 19.5f;
    env.climate.meanTemperatureC = 17.0f;
    env.climate.seasonalTemperatureOffsetC = 2.5f;
    env.climate.precipitationMmPerYear = 840.0f;
    env.climate.precipitationMmPerHour = 0.22f;
    env.climate.orographicFactor = 1.2f;
    env.climate.windwardFactor = 0.7f;
    env.climate.rainShadow = 0.1f;
    env.climate.relativeHumidity = 0.62f;
    env.climate.cloudCoverage = 0.35f;
    env.climate.solarExposure = 0.78f;
    env.climate.windSpeedMps = 7.0f;
    env.climate.windExposure = 0.5f;
    env.climate.snowCoverage = 0.0f;
    env.climate.soilMoisture = 0.40f;
    env.climate.surfaceWetness = 0.20f;
    env.climate.rainfallRunoff = 0.18f;
    env.climate.snowmeltRunoff = 0.02f;
    env.hydrologyAvailable = true;
    env.hydrology.waterProximity = 0.55f;
    env.hydrology.hydrologyMoisture = 0.50f;
    env.hydrology.flowAccumulation = 400000.0f;
    env.hydrology.watershedId = 4231u;
    env.hydrology.strahlerOrder = 3u;
    env.hydrology.relativeFlowStrength = 0.42f;
    env.hydrology.wetlandSuitability = 0.35f;
    env.hydrology.wetland = true;
    const auto adapted =
        BotanicalEnvironmentalField::fromEnvironmentField(env);
    check(std::fabs(adapted.temperatureC - 19.5f) < 1e-4f &&
              std::fabs(adapted.meanTemperatureC - 17.0f) < 1e-4f &&
              std::fabs(adapted.seasonalTemperatureOffsetC - 2.5f) < 1e-4f &&
              std::fabs(adapted.precipitationMmPerYear - 840.0f) < 1e-2f &&
              std::fabs(adapted.elevationMeters - 320.0f) < 1e-3f &&
              std::fabs(adapted.slope - 0.22f) < 1e-4f &&
              std::fabs(adapted.rockCoverage - 0.30f) < 1e-4f &&
              std::fabs(adapted.aspectRadians - 0.75f) < 1e-4f &&
              std::fabs(adapted.humidity - 0.62f) < 1e-4f &&
              std::fabs(adapted.orographicFactor - 1.2f) < 1e-4f &&
              std::fabs(adapted.windwardFactor - 0.7f) < 1e-4f &&
              std::fabs(adapted.rainShadow - 0.1f) < 1e-4f &&
              std::fabs(adapted.windSpeedMps - 7.0f) < 1e-4f &&
              adapted.waterProximity >= 0.55f - 1e-4f &&
              adapted.surfaceWaterFraction > 0.2f &&
              adapted.watershedId == 4231u && adapted.streamOrder == 3u &&
              adapted.flowAccumulation > 0.5f &&
              std::fabs(adapted.runoff - 0.20f) < 1e-4f,
          "EnvironmentFieldSample adapter preserves climate/hydrology/terrain");
    check(adapted.soilMoisture > env.moisture &&
              adapted.vegetationSuitability >= 0.0f &&
              adapted.vegetationSuitability <= 1.0f &&
              adapted.soilType == BotanicalSoilType::Loam &&
              bounded(adapted.floodStress, 0, 1),
          "adapter integrates hydrology/soil moisture with suitability");
    const auto habitat =
        BotanicalEnvironmentalField::habitatFromEnvironmentField(env);
    check(habitat.temperatureC == adapted.temperatureC &&
              habitat.annualPrecipitationMm == adapted.precipitationMmPerYear &&
              habitat.soilMoisture == adapted.soilMoisture &&
              habitat.soilDepth == adapted.soilDepth &&
              habitat.disturbance == adapted.disturbanceStress,
          "habitat adapter preserves mapped climate/moisture/soil fields");
    // Environment without climate/hydrology uses safe fallback.
    EnvironmentFieldSample bare;
    bare.elevationMeters = 100.0f;
    bare.slope = 0.1f;
    bare.moisture = 0.35f;
    bare.soilDepthMeters = 0.7f;
    const auto bareAdapted = BotanicalEnvironmentalField::fromEnvironmentField(bare);
    check(bareAdapted.precipitationMmPerYear > 0.0f &&
              bounded(bareAdapted.humidity, 0, 1) &&
              bounded(bareAdapted.soilMoisture, 0, 1) &&
              bareAdapted.surfaceWaterFraction == 0.0f,
          "EnvironmentFieldSample without climate/hydrology uses safe fallback");

    // ClimateSample-only adapter.
    ClimateSample climate;
    climate.temperatureC = 16.0f;
    climate.seasonalTemperatureOffsetC = 2.0f;
    climate.precipitationMmPerYear = 1100.0f;
    climate.soilMoisture = 0.55f;
    climate.moistureAvailability = 0.6f;
    climate.surfaceWetness = 0.4f;
    climate.solarExposure = 0.65f;
    climate.relativeHumidity = 0.7f;
    climate.rainfallRunoff = 0.3f;
    climate.windExposure = 0.5f;
    climate.windSpeedMps = 5.0f;
    climate.seasonPosition = 0.42f;
    const auto adaptedClimate =
        BotanicalEnvironmentalField::fromClimateSample(climate, 150.0f, 0.1f,
                                                       0.1f);
    check(adaptedClimate.temperatureC == 16.0f &&
              adaptedClimate.meanTemperatureC == 14.0f &&
              adaptedClimate.precipitationMmPerYear == 1100.0f &&
              adaptedClimate.soilMoisture == 0.55f &&
              adaptedClimate.runoff == 0.3f &&
              adaptedClimate.elevationMeters == 150.0f &&
              adaptedClimate.humidity == 0.7f &&
              adaptedClimate.waterProximity == 0.6f &&
              adaptedClimate.solarExposure == 0.65f,
          "ClimateSample adapter preserves climate/runoff values");

    // World-generation sample adapter.
    WorldGenerationChunkSample chunk;
    chunk.elevationMeters = 220.0f;
    chunk.slope = 0.2f;
    chunk.temperatureC = 17.5f;
    chunk.precipitationMmPerYear = 760.0f;
    chunk.soilMoisture = 0.4f;
    chunk.organicMatter = 0.6f;
    chunk.waterProximity = 0.3f;
    chunk.forestSoilPotential = 0.7f;
    chunk.canopyCoverage = 0.5f;
    chunk.grassCoverage = 0.4f;
    chunk.waterBody = false;
    chunk.substrate = 2u;
    chunk.watershedId = 77u;
    const auto adaptedChunk =
        BotanicalEnvironmentalField::fromWorldChunk(chunk);
    check(adaptedChunk.temperatureC == 17.5f &&
              adaptedChunk.precipitationMmPerYear == 760.0f &&
              adaptedChunk.soilMoisture == 0.4f &&
              adaptedChunk.waterProximity == 0.3f &&
              adaptedChunk.soilFertility == 0.6f &&
              adaptedChunk.watershedId == 77u &&
              adaptedChunk.soilType == BotanicalSoilType::Clay &&
              adaptedChunk.runoff >= 0.0f,
          "WorldGenerationChunkSample adapter preserves fields");
    const auto chunkHabitat =
        BotanicalEnvironmentalField::habitatFromWorldChunk(chunk);
    check(chunkHabitat.elevationMeters == 220.0f &&
              chunkHabitat.temperatureC == 17.5f &&
              chunkHabitat.soilDepth == adaptedChunk.soilDepth,
          "world chunk habitat adapter preserves mapped values");
}

void testRegionSummarySerialization() {
    BotanicalEnvironmentalSettings s;
    s.baseSoilType = BotanicalSoilType::SiltLoam;
    const BotanicalEnvironmentalField field(s);
    const auto summary =
        field.summarizeRegion(-1000.0f, -800.0f, 1400.0f, 1200.0f, 9, 0.5f);
    check(summary.valid && summary.sampleCount == 81 && summary.maxX == 1400.0f &&
              summary.maxZ == 1200.0f &&
              std::isfinite(summary.meanTemperatureC) &&
              std::isfinite(summary.meanPrecipitationMmPerYear) &&
              bounded(summary.meanHumidity, 0, 1) &&
              bounded(summary.meanSoilMoisture, 0, 1) &&
              bounded(summary.meanVegetationSuitability, 0, 1) &&
              bounded(summary.maxDroughtStress, 0, 1) &&
              bounded(summary.maxFloodStress, 0, 1) &&
              summary.dominantWatershedId != 0u,
          "regional summary aggregates bounded climate/hydrology fields");
    check(summary.dominantSoil == BotanicalSoilType::SiltLoam ||
              summary.dominantSoil == BotanicalSoilType::Rocky,
          "regional summary identifies dominant soil class");
    const std::string json = documentJsonString(summary.toJson());
    BotanicalEnvironmentalRegionSummary loaded;
    std::string error;
    check(loaded.fromJson(documentJsonParseOrNull(json), &error),
          "region summary JSON round-trip: " + error);
    check(loaded.valid && loaded.sampleCount == summary.sampleCount &&
              std::fabs(loaded.meanTemperatureC - summary.meanTemperatureC) < 1e-3f &&
              std::fabs(loaded.meanPrecipitationMmPerYear -
                        summary.meanPrecipitationMmPerYear) < 1e-2f &&
              std::fabs(loaded.meanSoilMoisture - summary.meanSoilMoisture) < 1e-4f &&
              loaded.dominantClimate == summary.dominantClimate &&
              loaded.dominantSoil == summary.dominantSoil &&
              loaded.dominantWatershedId == summary.dominantWatershedId,
          "region summary serialization preserves fields");
    geojson::Value bad;
    bad.type = geojson::Value::Type::Object;
    geojson::Value fmt;
    fmt.type = geojson::Value::Type::String;
    fmt.string = "unsupported-summary-version";
    documentJsonSetMember(bad, "format", fmt);
    BotanicalEnvironmentalRegionSummary rejected;
    check(!rejected.fromJson(bad, &error),
          "region summary with unsupported version rejected");
    geojson::Value badBounds = summary.toJson();
    geojson::Value invalidMinX;
    invalidMinX.type = geojson::Value::Type::Number;
    invalidMinX.number = 5000.0;
    documentJsonSetMember(badBounds, "minX", invalidMinX);
    check(!rejected.fromJson(badBounds, &error),
          "region summary with inverted bounds rejected");
}

void testPerformance() {
    const BotanicalEnvironmentalSettings s;
    const BotanicalEnvironmentalField field(s);
    const auto start = std::chrono::steady_clock::now();
    double checksum = 0.0;
    constexpr int kSamples = 4000;
    for (int i = 0; i < kSamples; ++i) {
        const auto e = field.sample(static_cast<float>(i) * 13.7f,
                                    static_cast<float>(i % 97) * 21.3f);
        checksum += e.soilMoisture + e.runoff + e.vegetationSuitability +
                    e.precipitationMmPerYear * 0.001f + e.humidity +
                    e.flowAccumulation;
    }
    const auto end = std::chrono::steady_clock::now();
    const double ms =
        std::chrono::duration<double, std::milli>(end - start).count();
    check(std::isfinite(checksum), "environment benchmark output");
    std::printf("BENCH environmental field: %d samples in %.3f ms (%.1f us/sample)\n",
                kSamples, ms, ms * 1000.0 / kSamples);
    const auto summerStart = std::chrono::steady_clock::now();
    double seasonalChecksum = 0.0;
    for (int i = 0; i < kSamples; ++i) {
        const auto e = field.sampleAtSeason(static_cast<float>(i) * 13.7f,
                                            static_cast<float>(i % 97) * 21.3f,
                                            0.5f);
        seasonalChecksum += e.soilMoisture + e.droughtStress;
    }
    const auto summerEnd = std::chrono::steady_clock::now();
    const double seasonalMs =
        std::chrono::duration<double, std::milli>(summerEnd - summerStart).count();
    check(std::isfinite(seasonalChecksum), "seasonal benchmark output");
    std::printf("BENCH seasonal environmental field: %d samples in %.3f ms (%.1f us/sample)\n",
                kSamples, seasonalMs, seasonalMs * 1000.0 / kSamples);
    const auto summaryStart = std::chrono::steady_clock::now();
    const auto summary = field.summarizeRegion(-4000.0f, -4000.0f, 4000.0f,
                                               4000.0f, 17, 0.5f);
    const auto summaryEnd = std::chrono::steady_clock::now();
    const double summaryMs =
        std::chrono::duration<double, std::milli>(summaryEnd - summaryStart).count();
    check(summary.valid && summary.sampleCount == 289,
          "regional summary benchmark valid");
    std::printf("BENCH regional summary: 289 samples in %.3f ms (%zu bytes sample)\n",
                summaryMs, sizeof(BotanicalEnvironmentalSample));
    BotanicalEnvironmentalTileCache cache(s, 1024.0f, 9, 16);
    const auto cacheStart = std::chrono::steady_clock::now();
    std::size_t total = 0;
    for (int iz = 0; iz < 8; ++iz)
        for (int ix = 0; ix < 8; ++ix)
            total += cache.acquireTile(ix, iz, 0.5f).size();
    const auto cacheEnd = std::chrono::steady_clock::now();
    const double cacheMs =
        std::chrono::duration<double, std::milli>(cacheEnd - cacheStart).count();
    check(total == 64 * 81 && cache.memoryBytes() > 0,
          "tile cache benchmark valid");
    std::printf("BENCH tile cache: 64 x 9x9 tiles, capacity 16, %.3f ms, %zu bytes resident\n",
                cacheMs, cache.memoryBytes());
    // Increasing world-size evaluation cost (deterministic coordinate field,
    // so per-sample cost stays bounded while world extent grows).
    for (float worldSize : {2048.0f, 4096.0f, 8192.0f, 16384.0f, 32768.0f}) {
        BotanicalEnvironmentalSettings scaled;
        scaled.sizeMeters = worldSize;
        const BotanicalEnvironmentalField scaledField(scaled);
        const auto t0 = std::chrono::steady_clock::now();
        double sum = 0.0;
        constexpr int kCount = 2000;
        for (int i = 0; i < kCount; ++i) {
            const float frac = static_cast<float>(i) / static_cast<float>(kCount);
            const float x = (frac - 0.5f) * worldSize;
            const float z = (static_cast<float>((i * 37) % kCount) /
                                 static_cast<float>(kCount) -
                             0.5f) *
                            worldSize;
            const auto e = scaledField.sample(x, z);
            sum += e.vegetationSuitability + e.soilMoisture;
        }
        const auto t1 = std::chrono::steady_clock::now();
        const double elapsed =
            std::chrono::duration<double, std::milli>(t1 - t0).count();
        check(std::isfinite(sum), "world-size benchmark finite");
        std::printf("BENCH world size %.0f m: %d samples in %.3f ms (%.1f us/sample)\n",
                    worldSize, kCount, elapsed, elapsed * 1000.0 / kCount);
    }
    // Incremental update cost: invalidate two cached tiles and reload them.
    const auto updateStart = std::chrono::steady_clock::now();
    for (int i = 0; i < 2; ++i) {
        cache.invalidateTile(i, 0);
        (void)cache.acquireTile(i, 0, 0.5f);
    }
    const auto updateEnd = std::chrono::steady_clock::now();
    const double updateMs =
        std::chrono::duration<double, std::milli>(updateEnd - updateStart).count();
    std::printf("BENCH tile incremental invalidation/reload (2 tiles): %.3f ms, resident %zu bytes\n",
                updateMs, cache.memoryBytes());
}

} // namespace

int main() {
    testSettingsAndField();
    testSeasonalClimateHydrology();
    testOrographicAndHydrology();
    testSoilsSeasonsScenariosAndDisturbances();
    testExistingFieldAdapters();
    testRegionSummarySerialization();
    testPerformance();
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
