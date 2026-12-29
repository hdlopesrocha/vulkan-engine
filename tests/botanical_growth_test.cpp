// CPU contract test for Task 18 deterministic botanical growth animation and
// life-cycle simulation: curves, arbitrary-time evaluation, layer invalidation,
// stable structural identities, environment response, playback and restore.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

#include "src/core/io/DocumentJson.hpp"
#include "src/world/botanical/BotanicalBranchCatalog.hpp"
#include "src/world/botanical/BotanicalBranchHierarchy.hpp"
#include "src/world/botanical/BotanicalGrowthCatalog.hpp"
#include "src/world/botanical/BotanicalGrowthPlayer.hpp"
#include "src/world/botanical/BotanicalGrowthTimeline.hpp"
#include "src/world/botanical/BotanicalReproductiveCatalog.hpp"
#include "src/world/botanical/BotanicalReproductiveSystem.hpp"
#include "src/world/botanical/BotanicalRootCatalog.hpp"
#include "src/world/botanical/BotanicalRootSystem.hpp"
#include "src/world/botanical/BotanicalSeed.hpp"
#include "src/world/botanical/BotanicalSpeciesCatalog.hpp"
#include "src/world/trees/TreeParametersValidator.hpp"
#include "src/world/trees/species/TreeSpeciesPresets.hpp"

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

void testCatalogAndCurves() {
    std::string error;
    check(BotanicalGrowthCatalog::validateAll(&error),
          "growth catalogue validates: " + error);
    const auto profiles = BotanicalGrowthCatalog::profiles();
    check(profiles.size() == 8, "eight species growth profiles");
    std::set<std::string> ids;
    std::set<int> legacies;
    for (const BotanicalGrowthProfile& p : profiles) {
        check(ids.insert(p.speciesId).second, "growth profile id unique");
        check(legacies.insert(static_cast<int>(p.legacySpecies)).second,
              "growth profile species unique: " + p.speciesId);
        check(p.stageStart[0] == 0.0f &&
                  p.stageStart[static_cast<int>(BotanicalLifeStage::Ancient)] < 1.0f,
              "stage boundaries valid: " + p.speciesId);
        check(p.lifeStageAt(0.0f) == BotanicalLifeStage::Seedling &&
                  p.lifeStageAt(0.5f) != BotanicalLifeStage::Seedling,
              "life stage mapping progresses");
        check(p.lifeStageAt(1.0f) == BotanicalLifeStage::Ancient,
              "full development reaches Ancient");
        check(p.lifeStageAt(0.05f) == BotanicalLifeStage::Seedling,
              "early development is Seedling");
        const std::string json = documentJsonString(p.toJson());
        BotanicalGrowthProfile loaded;
        check(loaded.fromJson(documentJsonParseOrNull(json), &error),
              "growth profile round-trip: " + error);
        check(loaded.speciesId == p.speciesId &&
                  loaded.legacySpecies == p.legacySpecies &&
                  loaded.previewDurationSeconds == p.previewDurationSeconds &&
                  loaded.stageStart == p.stageStart &&
                  loaded.heightCurve.midpoint == p.heightCurve.midpoint &&
                  loaded.heightCurve.rate == p.heightCurve.rate &&
                  loaded.heightCurve.type == p.heightCurve.type &&
                  loaded.reproductiveMatureAt == p.reproductiveMatureAt,
              "growth profile round-trip fields: " + p.speciesId);
        BotanicalGrowthProfile broken = p;
        broken.stageStart[2] = 0.10f;
        check(!broken.validate(&error), "unordered stage boundary rejected");
        broken = p;
        broken.heightCurve.maxValue = -1.0f;
        check(!broken.validate(&error), "invalid curve rejected");
        // Curves monotonic and endpoint-bound.
        for (const BotanicalGrowthCurve* c :
             {&p.heightCurve, &p.diameterCurve, &p.structureCurve,
              &p.rootCurve, &p.foliageCurve, &p.reproductiveCurve}) {
            float prev = -1e9f;
            for (int i = 0; i <= 20; ++i) {
                const float v = c->evaluate(static_cast<float>(i) / 20.0f);
                check(std::isfinite(v) && v >= c->minValue - 1e-5f &&
                          v <= c->maxValue + 1e-5f,
                      "growth curve bounded");
                check(v >= prev - 1e-4f, "growth curve monotonic");
                prev = v;
            }
        }
        // Species differences in relative growth profile.
        check(p.referenceYearsAt(1.0f) > 0.0f,
              "reference chronological years derived from existing lifespan");
    }
    // Distinct species growth signatures.
    const auto& oak = BotanicalGrowthCatalog::profileFor("quercus-suber");
    const auto& pine = BotanicalGrowthCatalog::profileFor("pinus-pinaster");
    const auto& almond = BotanicalGrowthCatalog::profileFor("prunus-dulcis");
    check(pine.heightCurve.evaluate(0.25f) > oak.heightCurve.evaluate(0.25f) ||
              pine.heightCurve.rate > oak.heightCurve.rate,
          "maritime pine establishes height faster than cork oak");
    check(almond.reproductiveCurve.evaluate(0.35f) >
              oak.reproductiveCurve.evaluate(0.35f),
          "almond reaches reproductive maturity earlier than cork oak");
    check(almond.previewDurationSeconds < oak.previewDurationSeconds,
          "faster species preview duration differs");
    check(almond.seasonalAmplitude > pine.seasonalAmplitude,
          "deciduous almond has stronger seasonal foliage amplitude than pine");
}

void testTimelineEvaluationAndEnvironment() {
    const auto& oak = BotanicalGrowthCatalog::profileFor("quercus-suber");
    BotanicalGrowthTimeline timeline(oak, 31415u);
    check(timeline.configured(), "timeline configured");
    check(timeline.seed() == 31415u, "timeline seed stored");

    const auto s0 = timeline.evaluateAtTime(0.0f);
    const auto sMid = timeline.evaluateAtTime(oak.previewDurationSeconds * 0.5f);
    const auto s1 = timeline.evaluateAtTime(oak.previewDurationSeconds);
    check(s0.development == 0.0f && s1.development == 1.0f,
          "preview time normalizes to [0,1]");
    check(s0.lifeStage == BotanicalLifeStage::Seedling &&
              s0.heightScale < sMid.heightScale &&
              sMid.heightScale < s1.heightScale,
          "height develops continuously over time");
    check(s0.diameterScale < sMid.diameterScale &&
              sMid.diameterScale < s1.diameterScale,
          "diameter develops continuously");
    check(s0.foliageDensityScale < sMid.foliageDensityScale &&
              sMid.foliageDensityScale > 0.0f,
          "foliage develops then matures");
    check(s0.reproductiveMaturity < sMid.reproductiveMaturity &&
              sMid.reproductiveMaturity < s1.reproductiveMaturity,
          "reproductive maturity progresses");
    check(s0.branchEmergence < s1.branchEmergence,
          "branch emergence increases with development");
    check(s1.referenceYears > sMid.referenceYears &&
              sMid.referenceYears > s0.referenceYears,
          "reference chronological years progress independently of preview time");

    // Arbitrary-time deterministic evaluation (same t always same state).
    const auto a = timeline.evaluateAtTime(23.0f);
    const auto b = timeline.evaluateAtTime(23.0f);
    check(a.development == b.development &&
              a.heightScale == b.heightScale &&
              a.diameterScale == b.diameterScale &&
              a.foliageDensityScale == b.foliageDensityScale &&
              a.reproductiveMaturity == b.reproductiveMaturity &&
              a.lifeStage == b.lifeStage,
          "evaluation deterministic at arbitrary preview timestamp");
    // Continuity: small time delta gives small state change.
    const auto near = timeline.evaluateAtTime(23.0f + 0.05f);
    check(std::fabs(near.heightScale - a.heightScale) < 0.05f &&
              std::fabs(near.diameterScale - a.diameterScale) < 0.05f &&
              std::fabs(near.foliageDensityScale - a.foliageDensityScale) < 0.08f,
          "growth state continuous across nearby timestamps");
    // No statefulness: evaluating later then earlier returns original state.
    (void)timeline.evaluateAtTime(50.0f);
    const auto again = timeline.evaluateAtTime(23.0f);
    check(again.heightScale == a.heightScale &&
              again.foliageDensityScale == a.foliageDensityScale,
          "arbitrary-time evaluation independent of evaluation order");

    // Environment effects are bounded and plausible.
    BotanicalGrowthEnvironment rich;
    rich.waterAvailability = 0.95f; rich.lightExposure = 0.9f;
    rich.soilQuality = 0.9f; rich.temperatureSuitability = 0.9f;
    rich.slope = 0.05f;
    BotanicalGrowthEnvironment poor;
    poor.waterAvailability = 0.1f; poor.lightExposure = 0.2f;
    poor.soilQuality = 0.15f; poor.temperatureSuitability = 0.2f;
    poor.slope = 0.8f;
    BotanicalGrowthTimeline tRich(oak, 31415u, rich);
    BotanicalGrowthTimeline tPoor(oak, 31415u, poor);
    const auto richState = tRich.evaluateAtDevelopment(0.5f);
    const auto poorState = tPoor.evaluateAtDevelopment(0.5f);
    check(richState.environmentFactor >= poorState.environmentFactor &&
              richState.heightScale >= poorState.heightScale &&
              richState.foliageDensityScale >= poorState.foliageDensityScale &&
              richState.rootSpreadScale >= poorState.rootSpreadScale,
          "favourable environment increases growth factors");
    check(richState.environmentFactor >= 0.5f &&
              richState.environmentFactor <= 1.15f &&
              poorState.environmentFactor >= 0.5f &&
              poorState.environmentFactor <= 1.15f,
          "environment factors bounded");
    BotanicalGrowthEnvironment damaged = rich;
    damaged.damage = 0.9f;
    damaged.pruning = 0.8f;
    BotanicalGrowthTimeline tDamaged(oak, 31415u, damaged);
    const auto dmg = tDamaged.evaluateAtDevelopment(0.5f);
    check(dmg.integrity < richState.integrity &&
              dmg.foliageDensityScale <= richState.foliageDensityScale &&
              dmg.rootSpreadScale <= richState.rootSpreadScale,
          "damage/pruning reduces growth integrity and layer scales");
    // Seasonal modulation changes only foliage/reproductive appearance.
    BotanicalGrowthEnvironment spring = rich;
    spring.seasonProgress = 0.25f;
    BotanicalGrowthEnvironment winter = rich;
    winter.seasonProgress = 0.85f;
    const auto springState = BotanicalGrowthTimeline(oak, 1u, spring)
                                 .evaluateAtDevelopment(0.6f);
    const auto winterState = BotanicalGrowthTimeline(oak, 1u, winter)
                                 .evaluateAtDevelopment(0.6f);
    check(springState.foliageSeasonScale > winterState.foliageSeasonScale,
          "seasonal foliage factor peaks in growing season");
    check(springState.rootScale == winterState.rootScale &&
              springState.diameterScale == winterState.diameterScale,
          "seasonal change does not alter structural/root development curves");
}

void testLayerInvalidationAndStableStructures() {
    const auto& oak = BotanicalGrowthCatalog::profileFor("quercus-suber");
    BotanicalGrowthTimeline timeline(oak, 2024u);
    BotanicalGrowthEnvironment spring;
    spring.seasonProgress = 0.24f;
    spring.seasonStrength = 0.9f;
    BotanicalGrowthEnvironment summer = spring;
    summer.seasonProgress = 0.27f;
    const auto sSpring =
        BotanicalGrowthTimeline(oak, 2024u, spring).evaluateAtDevelopment(0.7f);
    const auto sSummer =
        BotanicalGrowthTimeline(oak, 2024u, summer).evaluateAtDevelopment(0.7f);
    // Same development, small seasonal change: only foliage/reproductive
    // material should change unless seasonal foliage factor differs; check
    // maturity/root/structure untouched.
    check(sSpring.rootScale == sSummer.rootScale &&
              sSpring.structureScale == sSummer.structureScale &&
              sSpring.heightScale == sSummer.heightScale &&
              sSpring.diameterScale == sSummer.diameterScale,
          "season-only environment leaves structure/root continuous inputs");
    // Different growth times: structural geometry should invalidate layers.
    const auto early = timeline.evaluateAtDevelopment(0.20f);
    const auto mature = timeline.evaluateAtDevelopment(0.65f);
    const BotanicalInvalidation inv = timeline.changesBetween(early, mature);
    check(inv.invalidatesGeometry(BotanicalLayerType::StructuralSystem) &&
              inv.invalidatesGeometry(BotanicalLayerType::Foliage) &&
              inv.invalidatesGeometry(BotanicalLayerType::Roots) &&
              inv.invalidatesGeometry(BotanicalLayerType::BarkSurface) &&
              inv.invalidatesGeometry(BotanicalLayerType::Reproductive),
          "growth stage changes invalidate structural and dependent geometry");
    // Material-only seasonal step at fixed development.
    BotanicalGrowthEnvironment fixedA;
    fixedA.seasonProgress = 0.30f; fixedA.seasonStrength = 0.5f;
    BotanicalGrowthEnvironment fixedB = fixedA;
    fixedB.seasonProgress = 0.75f;
    const auto a = BotanicalGrowthTimeline(oak, 2024u, fixedA)
                       .evaluateAtDevelopment(0.65f);
    const auto b = BotanicalGrowthTimeline(oak, 2024u, fixedB)
                       .evaluateAtDevelopment(0.65f);
    const BotanicalInvalidation seasonInv = timeline.changesBetween(a, b);
    check(seasonInv.geometryMask == 0u,
          "season-only state change causes no geometry invalidation");
    check(seasonInv.invalidatesMaterial(BotanicalLayerType::Foliage) ||
              seasonInv.invalidatesMaterial(BotanicalLayerType::Reproductive),
          "season-only state change targets foliage/reproductive material");

    // Stable structural identities across development via shared generators.
    BotanicalBranchEnvironment benv;
    const auto branchProfile =
        BotanicalBranchCatalog::profileFor("quercus-suber");
    std::set<std::uint32_t> matureBranchIds;
    std::set<std::uint32_t> saplingBranchIds;
    for (int i = 0; i < 2; ++i) {
        const auto h = BotanicalBranchHierarchy::generate(
            branchProfile, 88u,
            i == 0 ? tree::TreeAgeStage::Sapling : tree::TreeAgeStage::Mature,
            benv);
        if (i == 0)
            for (const auto& n : h.nodes) saplingBranchIds.insert(n.id);
        else
            for (const auto& n : h.nodes) matureBranchIds.insert(n.id);
    }
    bool branchIdsStable = true;
    for (std::uint32_t id : saplingBranchIds)
        if (!matureBranchIds.count(id)) branchIdsStable = false;
    check(branchIdsStable, "branch identities persist across growth stages");

    const BotanicalRootProfile& rootProfile =
        BotanicalRootCatalog::profileFor("quercus-suber");
    BotanicalRootTerrain terrain;
    const auto rootYoung = BotanicalRootSystem::generate(
        rootProfile, 88u, 0.04f, tree::TreeAgeStage::Young, terrain);
    const auto rootOld = BotanicalRootSystem::generate(
        rootProfile, 88u, 0.08f, tree::TreeAgeStage::Old, terrain);
    std::set<std::uint32_t> oldRootIds;
    for (const auto& n : rootOld.underground) oldRootIds.insert(n.id);
    bool rootIdsStable = true;
    for (const auto& n : rootYoung.underground)
        if (!oldRootIds.count(n.id)) rootIdsStable = false;
    check(rootIdsStable, "root identities persist across growth stages");

    const auto& repro = BotanicalReproductiveCatalog::profileFor("quercus-suber");
    const auto reproYoung = BotanicalReproductiveSystem::generate(
        repro, 88u, tree::TreeAgeStage::Young, nullptr);
    const auto reproOld = BotanicalReproductiveSystem::generate(
        repro, 88u, tree::TreeAgeStage::Old, nullptr);
    std::set<std::uint32_t> oldReproIds;
    for (const auto& s : reproOld.structures) oldReproIds.insert(s.id);
    bool reproStable = true;
    for (const auto& s : reproYoung.structures)
        if (!oldReproIds.count(s.id)) reproStable = false;
    check(reproStable, "reproductive identities persist across growth stages");

    // Continuous TreeParameters keep the same individual seed and layer
    // independence while scaling with development.
    const BotanicalSpeciesDefinition* species =
        BotanicalSpeciesCatalog::findById("quercus-suber");
    check(species != nullptr, "botanical species exists");
    if (!species) return;
    BotanicalPlant plant = BotanicalPlant::create(*species, "growth-tree", 555u);
    const auto pEarly = timeline.makeTreeParameters(early, plant, *species);
    const auto pMature = timeline.makeTreeParameters(mature, plant, *species);
    check(pEarly.seed == pMature.seed &&
              pEarly.seed == BotanicalSeed::toTreeSeed(555u),
          "growth stages preserve individual seed identity");
    check(pEarly.crownRadiusXZ < pMature.crownRadiusXZ &&
              pEarly.crownRadiusY < pMature.crownRadiusY &&
              pEarly.rootRadius < pMature.rootRadius &&
              pEarly.rootSpread < pMature.rootSpread &&
              pEarly.foliage.density <= pMature.foliage.density,
          "TreeParameters layers grow continuously with development");
    check(pEarly.barkMaterialBase == pMature.barkMaterialBase &&
              pEarly.barkType == pMature.barkType,
          "growth does not rewrite unrelated bark configuration");
    check(tree::TreeParametersValidator::validate(pEarly) &&
              tree::TreeParametersValidator::validate(pMature),
          "growth-generated TreeParameters remain valid");
}

void testPlaybackSerialization() {
    const auto& oak = BotanicalGrowthCatalog::profileFor("quercus-suber");
    BotanicalGrowthTimeline timeline(oak, 9u);
    const float duration = oak.previewDurationSeconds;
    BotanicalGrowthPlayer player;
    check(player.timeSeconds == 0.0f && !player.playing,
          "player starts stopped at zero");
    player.play();
    player.speed = 2.0f;
    player.advance(5.0f, duration);
    check(player.playing && std::fabs(player.timeSeconds - 10.0f) < 1e-4f,
          "playback speed scales advance");
    player.pause();
    const float pausedTime = player.timeSeconds;
    player.advance(10.0f, duration);
    check(player.timeSeconds == pausedTime, "paused playback does not advance");
    player.play();
    player.loop = true;
    player.seek(duration * 0.95f, duration);
    player.advance(duration * 0.10f, duration);
    check(player.timeSeconds >= 0.0f && player.timeSeconds <= duration,
          "looping playback wraps into duration");
    player.seek(12.5f, duration);
    const auto state = player.evaluate(timeline);
    check(state.previewSeconds == 12.5f ||
              std::fabs(state.development - 12.5f / duration) < 1e-5f,
          "player evaluates growth at scrubbed time");
    player.reset();
    check(player.timeSeconds == 0.0f && !player.playing,
          "reset returns to beginning/stopped");

    player.seek(17.0f, duration);
    player.speed = 1.5f;
    player.loop = true;
    const std::string json = player.serialize();
    BotanicalGrowthPlayer restored;
    std::string error;
    check(restored.deserialize(json, &error),
          "growth playback round-trip: " + error);
    check(restored.timeSeconds == player.timeSeconds &&
              restored.speed == player.speed &&
              restored.playing == player.playing &&
              restored.loop == player.loop,
          "playback serialization preserves controls");
    BotanicalGrowthPlayer future;
    geojson::Value bad = documentJsonParseOrNull(json);
    geojson::Value version;
    version.type = geojson::Value::Type::Number;
    version.number = 2;
    documentJsonSetMember(bad, "version", version);
    check(!future.deserialize(documentJsonString(bad), &error),
          "future playback version rejected");
}

void testPerformance() {
    const auto& oak = BotanicalGrowthCatalog::profileFor("quercus-suber");
    BotanicalGrowthTimeline timeline(oak, 99u);
    const auto start = std::chrono::steady_clock::now();
    double checksum = 0.0;
    constexpr int kEvaluations = 20000;
    for (int i = 0; i < kEvaluations; ++i) {
        const auto s = timeline.evaluateAtDevelopment(
            static_cast<float>(i % 1000) / 999.0f);
        checksum += s.heightScale + s.diameterScale + s.foliageDensityScale +
                    s.reproductiveMaturity;
    }
    const auto end = std::chrono::steady_clock::now();
    const double ms =
        std::chrono::duration<double, std::milli>(end - start).count();
    check(std::isfinite(checksum), "growth benchmark output");
    std::printf("BENCH growth state eval: %d evaluations in %.3f ms (%.2f us/eval)\n",
                kEvaluations, ms, ms * 1000.0 / kEvaluations);
}

} // namespace

int main() {
    testCatalogAndCurves();
    testTimelineEvaluationAndEnvironment();
    testLayerInvalidationAndStableStructures();
    testPlaybackSerialization();
    testPerformance();
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
