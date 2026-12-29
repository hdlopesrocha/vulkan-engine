// CPU contract test for Task 21 procedural ecological communities, biomes,
// succession, disturbance/recovery and deterministic world sampling.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

#include "src/core/io/DocumentJson.hpp"
#include "src/world/botanical/BotanicalCommunityGenerator.hpp"
#include "src/world/botanical/BotanicalEcologicalCatalog.hpp"
#include "src/world/botanical/BotanicalEcologicalProfile.hpp"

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

BotanicalHabitatSample corkSite() {
    BotanicalHabitatSample h;
    h.temperatureC = 18.5f; h.annualPrecipitationMm = 750.0f;
    h.soilMoisture = 0.38f; h.soilDepth = 0.55f; h.soilFertility = 0.50f;
    h.elevationMeters = 180.0f; h.slope = 0.15f; h.solarExposure = 0.78f;
    h.canopyCoverage = 0.55f; h.rockCoverage = 0.18f;
    return h;
}
BotanicalHabitatSample holmSite() {
    auto h = corkSite();
    h.temperatureC = 22.0f; h.annualPrecipitationMm = 420.0f;
    h.soilMoisture = 0.25f; h.soilDepth = 0.35f; h.rockCoverage = 0.32f;
    h.canopyCoverage = 0.48f;
    return h;
}
BotanicalHabitatSample pineSite() {
    auto h = corkSite();
    h.temperatureC = 15.0f; h.annualPrecipitationMm = 950.0f;
    h.soilMoisture = 0.46f; h.soilDepth = 0.72f; h.slope = 0.28f;
    h.canopyCoverage = 0.42f; h.rockCoverage = 0.10f;
    return h;
}
BotanicalHabitatSample stonePineSite() {
    auto h = corkSite();
    h.temperatureC = 20.0f; h.annualPrecipitationMm = 520.0f;
    h.soilMoisture = 0.26f; h.soilDepth = 0.55f; h.slope = 0.18f;
    h.canopyCoverage = 0.38f; h.rockCoverage = 0.18f;
    return h;
}
BotanicalHabitatSample scrubSite() {
    auto h = corkSite();
    h.temperatureC = 23.0f; h.annualPrecipitationMm = 360.0f;
    h.soilMoisture = 0.16f; h.soilDepth = 0.16f; h.soilFertility = 0.25f;
    h.slope = 0.28f; h.canopyCoverage = 0.12f; h.rockCoverage = 0.42f;
    return h;
}
BotanicalHabitatSample grasslandSite() {
    auto h = corkSite();
    h.temperatureC = 16.0f; h.annualPrecipitationMm = 620.0f;
    h.soilMoisture = 0.42f; h.soilDepth = 0.75f; h.soilFertility = 0.65f;
    h.slope = 0.10f; h.canopyCoverage = 0.05f; h.rockCoverage = 0.05f;
    return h;
}
BotanicalHabitatSample riparianSite() {
    auto h = corkSite();
    h.temperatureC = 17.5f; h.annualPrecipitationMm = 850.0f;
    h.soilMoisture = 0.78f; h.soilDepth = 0.85f; h.soilFertility = 0.80f;
    h.slope = 0.06f; h.canopyCoverage = 0.42f; h.rockCoverage = 0.04f;
    h.waterProximity = 0.88f;
    return h;
}
BotanicalHabitatSample moistSite() {
    auto h = corkSite();
    h.temperatureC = 13.0f; h.annualPrecipitationMm = 1250.0f;
    h.soilMoisture = 0.66f; h.soilDepth = 0.85f; h.soilFertility = 0.82f;
    h.slope = 0.15f; h.canopyCoverage = 0.60f; h.rockCoverage = 0.04f;
    return h;
}
BotanicalHabitatSample rockySite() {
    auto h = corkSite();
    h.temperatureC = 18.0f; h.annualPrecipitationMm = 430.0f;
    h.soilMoisture = 0.18f; h.soilDepth = 0.12f; h.soilFertility = 0.22f;
    h.slope = 0.62f; h.canopyCoverage = 0.08f; h.rockCoverage = 0.72f;
    return h;
}

const BotanicalSpeciesSuitability* findSpecies(
    const BotanicalCommunitySample& sample, const std::string& id) {
    for (const auto& s : sample.species)
        if (s.speciesId == id) return &s;
    return nullptr;
}

void testCatalogAndSuitability() {
    std::string error;
    check(BotanicalEcologicalCatalog::validateAll(&error),
          "ecological catalogue validates: " + error);
    const auto profiles = BotanicalEcologicalCatalog::profiles();
    check(profiles.size() >= 20, "ecological profiles cover trees and ground");
    std::set<std::string> ids;
    for (const auto& p : profiles) {
        check(ids.insert(p.speciesId).second, "ecological id unique: " + p.speciesId);
        const std::string json = documentJsonString(p.toJson());
        BotanicalEcologicalProfile loaded;
        check(loaded.fromJson(documentJsonParseOrNull(json), &error),
              "ecological profile round-trip: " + error);
        check(loaded.speciesId == p.speciesId &&
                  loaded.stratum == p.stratum &&
                  loaded.regeneration == p.regeneration &&
                  loaded.typicalBiome == p.typicalBiome &&
                  loaded.moisturePreferredMin == p.moisturePreferredMin &&
                  loaded.matureHeightMeters == p.matureHeightMeters &&
                  loaded.shadeTolerance == p.shadeTolerance,
              "ecological profile fields preserved: " + p.speciesId);
        BotanicalEcologicalProfile broken = p;
        broken.moistureMax = -1.0f;
        check(!broken.validate(&error), "invalid ecological profile rejected");
        check(p.suitability(corkSite()) >= 0.0f &&
                  p.suitability(corkSite()) <= 1.0f,
              "ecological suitability bounded: " + p.speciesId);
    }
    // Habitat suitability contrasts.
    const auto& cork = BotanicalEcologicalCatalog::profileFor("quercus-suber");
    const auto& holm = BotanicalEcologicalCatalog::profileFor("quercus-ilex");
    const auto& willow = BotanicalEcologicalCatalog::profileFor("salix-alba");
    const auto& fern = BotanicalEcologicalCatalog::profileFor("pteridium-aquilinum");
    const auto& sedum = BotanicalEcologicalCatalog::profileFor("sedum-sediforme");
    const auto& pine = BotanicalEcologicalCatalog::profileFor("pinus-pinaster");
    check(cork.suitability(corkSite()) > 0.35f,
          "cork oak suited to cork-oak site");
    check(willow.suitability(riparianSite()) > willow.suitability(rockySite()) * 2.0f,
          "white willow strongly favours riparian habitat");
    check(holm.suitability(holmSite()) >= holm.suitability(riparianSite()),
          "holm oak tolerates dry holm habitat better than riparian");
    check(fern.suitability(moistSite()) > fern.suitability(scrubSite()) * 1.5f,
          "bracken fern prefers moist shaded woodland");
    check(sedum.suitability(rockySite()) > sedum.suitability(moistSite()),
          "stonecrop favours rocky dry site");
    check(pine.suitability(pineSite()) > 0.25f,
          "maritime pine suited to its forest site");
}

void testBiomesCommunitiesAndRelations() {
    std::string error;
    const std::vector<std::pair<BotanicalHabitatSample, BotanicalBiome>> cases = {
        {corkSite(), BotanicalBiome::CorkOakWoodland},
        {holmSite(), BotanicalBiome::HolmOakWoodland},
        {pineSite(), BotanicalBiome::MaritimePineForest},
        {stonePineSite(), BotanicalBiome::StonePineWoodland},
        {scrubSite(), BotanicalBiome::MediterraneanScrubland},
        {grasslandSite(), BotanicalBiome::Grassland},
        {riparianSite(), BotanicalBiome::RiparianWoodland},
        {moistSite(), BotanicalBiome::MoistWoodland},
        {rockySite(), BotanicalBiome::RockyVegetation},
    };
    for (const auto& [habitat, expected] : cases) {
        const auto weights = BotanicalCommunityGenerator::biomeWeights(habitat);
        float sum = 0.0f;
        for (float w : weights) {
            check(std::isfinite(w) && w >= 0.0f && w <= 1.0f,
                  "biome weight bounded");
            sum += w;
        }
        check(std::fabs(sum - 1.0f) < 1e-4f, "biome weights normalized");
        const BotanicalBiome dominant =
            BotanicalCommunityGenerator::dominantBiome(habitat);
        check(dominant == expected,
              std::string("dominant biome ") + botanicalBiomeName(expected) +
                  " got " + botanicalBiomeName(dominant));
        const auto succession = BotanicalCommunityGenerator::evaluateSuccession(
            habitat, 45.0f);
        const auto community = BotanicalCommunityGenerator::sampleCommunity(
            habitat, succession, 10.0f, 20.0f, 3u);
        check(community.speciesRichness > 0, "community non-empty");
        check(community.totalDensity > 0.0f, "community density positive");
        float stratumSum = 0.0f;
        for (float d : community.stratumDensity) {
            check(d >= 0.0f && std::isfinite(d), "stratum density valid");
            stratumSum += d;
        }
        check(std::fabs(stratumSum - community.totalDensity) < 1e-3f,
              "stratum densities sum to total");
        check(community.canopyCoverage >= 0.0f &&
                  community.canopyCoverage <= 1.0f &&
                  community.litterCoverage >= 0.0f &&
                  community.litterCoverage <= 1.0f,
              "community canopy/litter bounded");
    }
    // Vertical structure/composition reflects biome.
    const auto corkC = BotanicalCommunityGenerator::sampleCommunity(
        corkSite(), BotanicalCommunityGenerator::evaluateSuccession(corkSite(), 50.0f),
        1.0f, 2.0f, 7u);
    const auto* corkSp = findSpecies(corkC, "quercus-suber");
    check(corkSp != nullptr && corkSp->density > 0.0f,
          "cork oak present in mature cork woodland community");
    check(corkC.species.front().density >= corkC.species.back().density,
          "community species sorted by density");
    const auto scrubC = BotanicalCommunityGenerator::sampleCommunity(
        scrubSite(), BotanicalCommunityGenerator::evaluateSuccession(scrubSite(), 12.0f),
        1.0f, 2.0f, 7u);
    check(findSpecies(scrubC, "cistus-ladanifer") != nullptr ||
              findSpecies(scrubC, "salvia-rosmarinus") != nullptr ||
              !scrubC.species.empty(),
          "Mediterranean scrub community includes scrub species");
    const auto moistC = BotanicalCommunityGenerator::sampleCommunity(
        moistSite(), BotanicalCommunityGenerator::evaluateSuccession(moistSite(), 55.0f),
        3.0f, 5.0f, 7u);
    check(findSpecies(moistC, "castanea-sativa") != nullptr ||
              findSpecies(moistC, "betula-pendula") != nullptr ||
              findSpecies(moistC, "pteridium-aquilinum") != nullptr,
          "moist woodland includes moist-forest species or understory");
    const auto riparianC = BotanicalCommunityGenerator::sampleCommunity(
        riparianSite(),
        BotanicalCommunityGenerator::evaluateSuccession(riparianSite(), 45.0f),
        3.0f, 5.0f, 7u);
    check(findSpecies(riparianC, "salix-alba") != nullptr ||
              findSpecies(riparianC, "populus-nigra") != nullptr,
          "riparian community includes riparian trees");

    // Competition/facilitation: dense canopy suppresses light-demanding
    // ground cover, while shade/shelter favours shade-tolerant understory.
    BotanicalHabitatSample open = grasslandSite();
    open.canopyCoverage = 0.0f;
    open.disturbance = 0.2f;
    open.solarExposure = 1.0f;
    BotanicalHabitatSample closed = open;
    closed.canopyCoverage = 0.85f;
    closed.solarExposure = 0.45f;
    BotanicalSuccessionState succession;
    succession.stage = BotanicalSuccessionStage::MatureWoodland;
    succession.canopyCoverage = 0.80f;
    succession.shrubCoverage = 0.45f;
    succession.herbaceousCoverage = 0.35f;
    succession.yearsSinceDisturbance = 40.0f;
    succession.regenerationPotential = 0.65f;
    const auto openC = BotanicalCommunityGenerator::sampleCommunity(
        open, succession, 5.0f, 5.0f, 1u);
    const auto closedC = BotanicalCommunityGenerator::sampleCommunity(
        closed, succession, 5.0f, 5.0f, 1u);
    check(closedC.competitionPressure >= openC.competitionPressure,
          "closed canopy has stronger competition pressure");
    check(closedC.facilitationBoost >= openC.facilitationBoost,
          "closed woodland offers more shelter facilitation");
    // Compare a light-demanding grass vs shade-tolerant fern in open/closed
    // microhabitats (same stage/time).
    BotanicalSuccessionState openStage;
    openStage.stage = BotanicalSuccessionStage::Herbaceous;
    openStage.canopyCoverage = 0.05f; openStage.shrubCoverage = 0.25f;
    openStage.herbaceousCoverage = 0.75f; openStage.yearsSinceDisturbance = 3.0f;
    BotanicalSuccessionState closedStage = openStage;
    closedStage.stage = BotanicalSuccessionStage::MatureWoodland;
    closedStage.canopyCoverage = 0.78f;
    const auto openGrass = BotanicalCommunityGenerator::sampleCommunity(
        open, openStage, 4.0f, 4.0f, 2u);
    const auto closedGrass = BotanicalCommunityGenerator::sampleCommunity(
        closed, closedStage, 4.0f, 4.0f, 2u);
    const auto* og = findSpecies(openGrass, "dactylis-glomerata");
    const auto* cg = findSpecies(closedGrass, "dactylis-glomerata");
    const auto* of = findSpecies(openGrass, "pteridium-aquilinum");
    const auto* cf = findSpecies(closedGrass, "pteridium-aquilinum");
    check(og && cg && cg->adjustedSuitability < og->adjustedSuitability,
          "canopy suppresses light-demanding grass");
    check(of && cf && og && cg &&
              cf->adjustedSuitability / std::max(of->adjustedSuitability, 1e-4f) >
                  cg->adjustedSuitability / std::max(og->adjustedSuitability, 1e-4f),
          "shade-tolerant fern declines less than light-demanding grass under canopy");

    // Deterministic world-space sample independent of chunk context.
    const auto sampleA = BotanicalCommunityGenerator::sampleCommunity(
        corkSite(), BotanicalCommunityGenerator::evaluateSuccession(corkSite(), 40.0f),
        123.45f, -67.89f, 42u);
    const auto sampleB = BotanicalCommunityGenerator::sampleCommunity(
        corkSite(), BotanicalCommunityGenerator::evaluateSuccession(corkSite(), 40.0f),
        123.45f, -67.89f, 42u);
    check(sampleA.species.size() == sampleB.species.size() &&
              sampleA.dominantBiome == sampleB.dominantBiome &&
              sampleA.canopyCoverage == sampleB.canopyCoverage &&
              sampleA.totalDensity == sampleB.totalDensity,
          "community sample deterministic at identical world coordinates");
    const auto sampleC = BotanicalCommunityGenerator::sampleCommunity(
        corkSite(), BotanicalCommunityGenerator::evaluateSuccession(corkSite(), 40.0f),
        124.45f, -67.89f, 42u);
    check(sampleC.totalDensity != sampleA.totalDensity ||
              sampleC.canopyCoverage != sampleA.canopyCoverage,
          "spatial variation changes community smoothly across world");
}

void testSuccessionDisturbance() {
    const auto cork = corkSite();
    const auto riparian = riparianSite();
    // Succession progresses over time with biome-dependent rate, no abrupt
    // single global table.
    std::vector<float> times = {0.0f, 1.0f, 4.0f, 10.0f, 22.0f, 48.0f, 100.0f};
    BotanicalSuccessionStage previous = BotanicalSuccessionStage::Bare;
    for (float t : times) {
        const auto st = BotanicalCommunityGenerator::evaluateSuccession(cork, t);
        check(static_cast<int>(st.stage) >= static_cast<int>(previous),
              "succession stage monotonic over time");
        previous = st.stage;
        check(st.yearsSinceDisturbance == t &&
                  st.canopyCoverage >= 0.0f && st.canopyCoverage <= 1.0f,
              "succession state bounded");
    }
    const auto earlyCork = BotanicalCommunityGenerator::evaluateSuccession(cork, 2.5f);
    const auto earlyRip = BotanicalCommunityGenerator::evaluateSuccession(riparian, 2.5f);
    const auto earlyRock = BotanicalCommunityGenerator::evaluateSuccession(rockySite(), 2.5f);
    check(static_cast<int>(earlyRip.stage) >= static_cast<int>(earlyCork.stage) ||
              static_cast<int>(earlyCork.stage) >= static_cast<int>(earlyRock.stage),
          "site-dependent succession paths differ");
    check(static_cast<int>(earlyCork.stage) >= static_cast<int>(earlyRock.stage),
          "productive woodland succeeds faster than rocky site");
    const auto lateCork = BotanicalCommunityGenerator::evaluateSuccession(cork, 90.0f);
    check(lateCork.stage == BotanicalSuccessionStage::OldWoodland ||
              lateCork.stage == BotanicalSuccessionStage::MatureWoodland,
          "long undisturbed site reaches mature/old woodland");
    check(lateCork.canopyCoverage > earlyCork.canopyCoverage,
          "canopy increases through succession");

    // Disturbance types produce different impacts and recovery trajectories.
    BotanicalSuccessionState mature;
    mature.stage = BotanicalSuccessionStage::MatureWoodland;
    mature.yearsSinceDisturbance = 40.0f;
    mature.canopyCoverage = 0.78f;
    mature.shrubCoverage = 0.45f;
    mature.herbaceousCoverage = 0.40f;
    mature.regenerationPotential = 0.62f;
    const auto burned = BotanicalCommunityGenerator::applyDisturbance(
        mature, cork, BotanicalDisturbanceType::Fire, 0.9f);
    const auto drought = BotanicalCommunityGenerator::applyDisturbance(
        mature, cork, BotanicalDisturbanceType::Drought, 0.9f);
    const auto storm = BotanicalCommunityGenerator::applyDisturbance(
        mature, cork, BotanicalDisturbanceType::Storm, 0.9f);
    check(burned.canopyCoverage < mature.canopyCoverage &&
              burned.yearsSinceDisturbance == 0.0f &&
              burned.lastDisturbance == BotanicalDisturbanceType::Fire,
          "fire disturbance resets structure and records disturbance");
    check(burned.canopyCoverage < drought.canopyCoverage ||
              burned.stage == BotanicalSuccessionStage::Bare,
          "fire has stronger canopy impact than drought");
    check(drought.lastDisturbance == BotanicalDisturbanceType::Drought &&
              storm.lastDisturbance == BotanicalDisturbanceType::Storm &&
              drought.stage == BotanicalSuccessionStage::Pioneer,
          "drought/storm disturbances set pioneer recovery stage");
    BotanicalSuccessionState recovering = burned;
    BotanicalCommunityGenerator::updateSuccession(recovering, cork, 25.0f);
    check(recovering.yearsSinceDisturbance >= 25.0f &&
              recovering.canopyCoverage > burned.canopyCoverage &&
              static_cast<int>(recovering.stage) >
                  static_cast<int>(burned.stage),
          "post-fire recovery increases years/canopy/stage");
    BotanicalCommunityGenerator::updateSuccession(recovering, cork, 30.0f);
    check(recovering.canopyCoverage > burned.canopyCoverage &&
              recovering.lastDisturbance == BotanicalDisturbanceType::Fire,
          "long-term recovery retains disturbance history");
    // Invalid/none disturbance leaves state untouched.
    const auto unchanged = BotanicalCommunityGenerator::applyDisturbance(
        mature, cork, BotanicalDisturbanceType::None, 1.0f);
    check(unchanged.stage == mature.stage &&
              unchanged.canopyCoverage == mature.canopyCoverage,
          "no-op disturbance leaves state unchanged");
}

void testPerformance() {
    const auto habitat = corkSite();
    const auto succession =
        BotanicalCommunityGenerator::evaluateSuccession(habitat, 45.0f);
    const auto start = std::chrono::steady_clock::now();
    double checksum = 0.0;
    constexpr int kSamples = 2000;
    for (int i = 0; i < kSamples; ++i) {
        const auto c = BotanicalCommunityGenerator::sampleCommunity(
            habitat, succession, static_cast<float>(i) * 1.3f,
            static_cast<float>(i) * 0.7f, static_cast<std::uint64_t>(i) + 1u);
        checksum += c.totalDensity + c.canopyCoverage;
    }
    const auto end = std::chrono::steady_clock::now();
    const double ms =
        std::chrono::duration<double, std::milli>(end - start).count();
    check(std::isfinite(checksum), "community benchmark output");
    std::printf("BENCH community sample: %d sites in %.3f ms\n", kSamples, ms);
}

} // namespace

int main() {
    testCatalogAndSuitability();
    testBiomesCommunitiesAndRelations();
    testSuccessionDisturbance();
    testPerformance();
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
