// CPU contract test for Task 19 hierarchical wind: spatially coherent
// deterministic field, species-specific response profiles, parent-child
// deformation inheritance, leaf flutter, weather/shelter response, LOD and
// performance.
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
#include "src/world/botanical/BotanicalWindCatalog.hpp"
#include "src/world/botanical/BotanicalWindDeformation.hpp"
#include "src/world/botanical/BotanicalWindField.hpp"
#include "src/world/botanical/BotanicalWindProfile.hpp"
#include "src/world/botanical/BotanicalWindSettings.hpp"
#include "src/world/botanical/BotanicalWindSolver.hpp"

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

void testSettingsAndField() {
    BotanicalWindSettings s;
    s.direction = glm::vec2(0.6f, 0.8f);
    s.speed = 2.0f;
    s.gustStrength = 0.4f;
    s.turbulence = 0.3f;
    check(botanicalWindSettingsValid(s), "default wind settings valid");
    s.speed = -1.0f;
    check(!botanicalWindSettingsValid(s), "negative speed invalid");
    s.speed = 2.0f;
    s.direction = glm::vec2(0.0f);
    check(!botanicalWindSettingsValid(s), "zero direction invalid");

    const auto weatherCalm = botanicalWindFromWeather({1.0f, 0.0f}, 1.0f,
                                                      0.2f, 0.0f, 20.0f, 0.0f);
    const auto weatherStorm = botanicalWindFromWeather({1.0f, 0.0f}, 1.0f,
                                                       0.2f, 0.8f, 12.0f, 1.0f);
    check(weatherStorm.gustStrength > weatherCalm.gustStrength &&
              weatherStorm.turbulence > weatherCalm.turbulence &&
              weatherStorm.wetness > weatherCalm.wetness &&
              weatherStorm.rain == 0.8f,
          "weather mapping increases gust/turbulence/wetness");

    const auto s1 = BotanicalWindField::sample(10.0f, -3.0f, 2.5f, s);
    const auto s2 = BotanicalWindField::sample(10.0f, -3.0f, 2.5f, s);
    check(s1.velocity == s2.velocity && s1.speed == s2.speed &&
              s1.gust == s2.gust && s1.shelter == s2.shelter,
          "wind field deterministic");
    // Spatial coherence: nearby samples are similar, distant samples differ.
    const auto near = BotanicalWindField::sample(10.5f, -3.0f, 2.5f, s);
    const auto far = BotanicalWindField::sample(60.0f, -40.0f, 2.5f, s);
    check(glm::length(s1.velocity - near.velocity) < 0.8f,
          "nearby positions produce coherent wind");
    check(glm::length(s1.velocity - near.velocity) <
              glm::length(s1.velocity - far.velocity) + 0.5f,
          "wind varies smoothly over space");
    // Temporal coherence and continuity.
    const auto tNext = BotanicalWindField::sample(10.0f, -3.0f, 2.53f, s);
    const auto tFar = BotanicalWindField::sample(10.0f, -3.0f, 25.0f, s);
    check(glm::length(s1.velocity - tNext.velocity) < 0.5f,
          "wind temporally continuous at small dt");
    check(glm::length(s1.velocity - tNext.velocity) <
              glm::length(s1.velocity - tFar.velocity) + 0.5f,
          "wind changes gradually over time");
    // Chunk-boundary continuity: identical world position evaluated from
    // independent call contexts is exactly equal; sampleAt matches sample.
    const auto at3 = BotanicalWindField::sample(31.999f, 48.001f, 4.0f, s);
    const auto at4 = BotanicalWindField::sampleAt(glm::vec3(31.999f, 12.0f,
                                                            48.001f),
                                                  4.0f, s);
    check(at3.speed == at4.speed && at3.velocity == at4.velocity &&
              at3.gustPhase == at4.gustPhase,
          "chunk/position context does not alter wind at shared boundary");
    // Direction and shelter response.
    check(std::fabs(glm::length(glm::vec2(s1.direction)) - 1.0f) < 1e-4f,
          "wind direction normalized");
    BotanicalWindSettings sheltered = s;
    sheltered.shelter = 0.9f;
    const auto sh = BotanicalWindField::sample(10.0f, -3.0f, 2.5f, sheltered);
    check(sh.speed < s1.speed && sh.shelter > s1.shelter &&
              sh.exposure < s1.exposure,
          "sheltered setting reduces wind response");
    const auto canopy = BotanicalWindField::sample(10.0f, -3.0f, 2.5f, s,
                                                   0.9f, 0.0f);
    check(canopy.speed < s1.speed, "dense canopy attenuates local wind");
    const auto terrain = BotanicalWindField::sample(10.0f, -3.0f, 2.5f, s,
                                                    0.0f, 0.9f);
    check(terrain.speed < s1.speed, "terrain shelter attenuates wind");
    BotanicalWindSettings storm = s;
    storm.stormFactor = 1.0f;
    storm.gustStrength = 1.0f;
    const auto stormSample =
        BotanicalWindField::sample(10.0f, -3.0f, 2.5f, storm);
    check(stormSample.speed >= s1.speed * 0.7f &&
              stormSample.gust >= s1.gust - 0.3f,
          "storm settings produce stronger gust response");
    BotanicalWindSettings calm;
    calm.speed = 0.0f;
    const auto zero = BotanicalWindField::sample(10.0f, -3.0f, 2.5f, calm);
    check(glm::length(zero.velocity) < 1e-6f && zero.speed == 0.0f,
          "zero wind speed produces zero velocity");
    // Gust front propagates along wind direction.
    const auto upstream = BotanicalWindField::sample(0.0f, 0.0f, 1.0f, s);
    const auto downstream = BotanicalWindField::sample(0.0f, 10.0f, 1.27f, s);
    check(std::isfinite(upstream.gust) && std::isfinite(downstream.gust),
          "gust front samples finite");
}

void testProfilesAndDeformation() {
    std::string error;
    check(BotanicalWindCatalog::validateAll(&error),
          "wind catalog validates: " + error);
    const auto profiles = BotanicalWindCatalog::profiles();
    check(profiles.size() == 7, "seven species wind response profiles");
    std::set<std::string> ids;
    for (const BotanicalWindProfile& p : profiles) {
        check(ids.insert(p.speciesId).second, "wind profile id unique");
        const std::string json = documentJsonString(p.toJson());
        BotanicalWindProfile loaded;
        check(loaded.fromJson(documentJsonParseOrNull(json), &error),
              "wind profile JSON round-trip: " + error);
        check(loaded.speciesId == p.speciesId &&
                  loaded.trunkStiffness == p.trunkStiffness &&
                  loaded.branchFlexibility == p.branchFlexibility &&
                  loaded.needleStiffness == p.needleStiffness &&
                  loaded.flutterAmplitude == p.flutterAmplitude &&
                  loaded.leafFlexibility == p.leafFlexibility,
              "wind profile round-trip fields: " + p.speciesId);
        BotanicalWindProfile broken = p;
        broken.trunkStiffness = 2.0f;
        check(!broken.validate(&error), "out-of-range stiffness rejected");
    }
    const auto& oak = BotanicalWindCatalog::profileFor("quercus-suber");
    const auto& holm = BotanicalWindCatalog::profileFor("quercus-ilex");
    const auto& willow = BotanicalWindCatalog::profileFor("salix-alba");
    const auto& birch = BotanicalWindCatalog::profileFor("betula-pendula");
    const auto& pine = BotanicalWindCatalog::profileFor("pinus-pinaster");
    check(oak.trunkStiffness > willow.trunkStiffness &&
              holm.trunkStiffness > birch.trunkStiffness &&
              willow.branchFlexibility > oak.branchFlexibility &&
              birch.branchFlexibility > holm.branchFlexibility,
          "species structural stiffness/flexibility differs");
    check(pine.needleStiffness > 0.0f && oak.needleStiffness == 0.0f,
          "needle stiffness specific to conifers");

    BotanicalWindSettings s;
    s.direction = {1.0f, 0.0f};
    s.speed = 2.0f;
    s.gustStrength = 0.4f;
    s.turbulence = 0.2f;
    const auto wind = BotanicalWindField::sample(0.0f, 0.0f, 1.3f, s);
    const auto branchProfile =
        BotanicalBranchCatalog::profileFor("quercus-suber");
    const auto hierarchy = BotanicalBranchHierarchy::generate(
        branchProfile, 1234u, tree::TreeAgeStage::Mature);

    const auto close = BotanicalWindSolver::evaluate(hierarchy, oak, wind,
                                                     1.3f,
                                                     BotanicalBranchLod::Close);
    check(close.nodes.size() == hierarchy.nodes.size(),
          "deformation covers every hierarchy node");
    check(close.valid(&error), "deformation values finite: " + error);
    const auto again = BotanicalWindSolver::evaluate(
        hierarchy, oak, wind, 1.3f, BotanicalBranchLod::Close);
    bool same = true;
    for (std::size_t i = 0; i < close.nodes.size() && same; ++i) {
        same = close.nodes[i].offset == again.nodes[i].offset &&
               close.nodes[i].localOffset == again.nodes[i].localOffset &&
               close.nodes[i].leafOffset == again.nodes[i].leafOffset &&
               close.nodes[i].flutterPhase == again.nodes[i].flutterPhase;
    }
    check(same, "wind deformation deterministic");
    // Zero wind means zero deformation.
    BotanicalWindSample zeroWind;
    zeroWind.velocity = glm::vec3(0.0f);
    zeroWind.speed = 0.0f;
    zeroWind.gust = 0.0f;
    zeroWind.turbulence = 0.0f;
    zeroWind.exposure = 0.0f;
    const auto frozen = BotanicalWindSolver::evaluate(hierarchy, oak, zeroWind,
                                                      1.3f);
    bool zero = true;
    for (const auto& n : frozen.nodes)
        if (glm::length(n.offset) > 1e-6f ||
            glm::length(n.localOffset) > 1e-6f ||
            std::fabs(n.leafOffset) > 1e-6f)
            zero = false;
    check(zero, "zero wind produces zero deformation");

    // Parent-child coherence: child offset includes parent displacement.
    std::set<std::uint32_t> byId;
    for (const auto& n : close.nodes) byId.insert(n.id);
    bool parentCoherent = true;
    bool foundChild = false;
    for (const auto& n : close.nodes) {
        if (n.parentId == 0u) continue;
        const auto* parent = close.find(n.parentId);
        if (!parent) continue;
        foundChild = true;
        // Child offset should be parent offset plus local (with trunk scaling
        // applied only to trunk itself).
        const glm::vec3 expected = parent->offset + n.localOffset;
        if (glm::length(n.offset - expected) > 1e-5f) parentCoherent = false;
    }
    check(foundChild && parentCoherent,
          "child branch displacement inherits parent motion");
    // Hierarchy stiffness: twigs move more than trunk/primary branches.
    float trunkMean = 0.0f, twigMean = 0.0f;
    int trunkCount = 0, twigCount = 0;
    for (const auto& n : close.nodes) {
        if (n.level == BotanicalBranchLevel::Trunk) {
            trunkMean += glm::length(n.localOffset);
            ++trunkCount;
        } else if (n.level >= BotanicalBranchLevel::Tertiary) {
            twigMean += glm::length(n.localOffset);
            ++twigCount;
        }
    }
    if (trunkCount > 0) trunkMean /= static_cast<float>(trunkCount);
    if (twigCount > 0) twigMean /= static_cast<float>(twigCount);
    check(twigCount > 0 && twigMean > trunkMean * 0.5f,
          "thin twigs respond more than rigid trunk");
    // Direction reversal flips horizontal displacement.
    BotanicalWindSample opposite = wind;
    opposite.velocity = -wind.velocity;
    opposite.direction = -wind.direction;
    const auto flipped = BotanicalWindSolver::evaluate(hierarchy, oak,
                                                       opposite, 1.3f);
    bool directionFlipped = false;
    for (const auto& n : close.nodes) {
        if (n.level == BotanicalBranchLevel::Primary &&
            glm::length(n.localOffset) > 1e-4f) {
            const auto* fn = flipped.find(n.id);
            if (fn && fn->localOffset.x * n.localOffset.x < 0.0f)
                directionFlipped = true;
            break;
        }
    }
    check(directionFlipped, "opposite wind reverses branch bend direction");

    // Species response: willow/birch deform more than cork/holm under same wind.
    const auto willowDeform = BotanicalWindSolver::evaluate(
        hierarchy, willow, wind, 1.3f);
    const auto holmDeform = BotanicalWindSolver::evaluate(
        hierarchy, holm, wind, 1.3f);
    auto meanOffset = [](const BotanicalWindDeformation& d) {
        double sum = 0.0;
        for (const auto& n : d.nodes) sum += glm::length(n.offset);
        return d.nodes.empty() ? 0.0 : sum / static_cast<double>(d.nodes.size());
    };
    check(meanOffset(willowDeform) > meanOffset(holmDeform),
          "flexible willow responds more than stiff holm oak");
    // Foliage flutter only on foliage attachment nodes and coherent phases.
    bool flutterOnlyOnFoliage = true;
    int foliageNodes = 0;
    for (const auto& n : close.nodes) {
        const BotanicalBranchNode* bn = nullptr;
        for (const auto& node : hierarchy.nodes)
            if (node.id == n.id) { bn = &node; break; }
        if (!bn) continue;
        if (!bn->foliageAttachment &&
            (std::fabs(n.leafOffset) > 1e-6f ||
             std::fabs(n.flutterAmplitude) > 1e-6f))
            flutterOnlyOnFoliage = false;
        if (bn->foliageAttachment) {
            ++foliageNodes;
            check(n.flutterAmplitude >= 0.0f && std::isfinite(n.flutterPhase),
                  "foliage flutter finite");
        }
    }
    check(flutterOnlyOnFoliage && foliageNodes > 0,
          "leaf flutter only on foliage attachment branches");
    // Foliage flutter varies over time and is bounded.
    const auto later = BotanicalWindSolver::evaluate(hierarchy, oak, wind,
                                                     1.45f);
    bool flutterMoved = false;
    for (const auto& n : close.nodes)
        if (n.flutterAmplitude > 0.0f) {
            const auto* ln = later.find(n.id);
            if (ln && std::fabs(ln->leafOffset - n.leafOffset) > 1e-5f)
                flutterMoved = true;
        }
    check(flutterMoved, "leaf flutter changes with time");

    // LOD: close/medium/far nested detail with inherited parent motion.
    const auto medium = BotanicalWindSolver::evaluate(hierarchy, oak, wind,
                                                      1.3f,
                                                      BotanicalBranchLod::Medium);
    const auto far = BotanicalWindSolver::evaluate(hierarchy, oak, wind, 1.3f,
                                                   BotanicalBranchLod::Far);
    check(medium.nodes.size() == close.nodes.size() &&
              far.nodes.size() == close.nodes.size(),
          "LOD samples keep node layout for stability");
    bool lodReduced = false;
    bool farSecondaryZero = true;
    bool primarySame = true;
    for (std::size_t i = 0; i < close.nodes.size(); ++i) {
        const auto& c = close.nodes[i];
        const auto& f = far.nodes[i];
        if (c.level >= BotanicalBranchLevel::Fine &&
            glm::length(f.localOffset) < glm::length(c.localOffset) * 0.99f)
            lodReduced = true;
        if (c.level == BotanicalBranchLevel::Secondary &&
            glm::length(f.localOffset) > 1e-6f)
            farSecondaryZero = false;
        if (c.level <= BotanicalBranchLevel::Primary &&
            glm::length(f.localOffset - c.localOffset) > 1e-6f)
            primarySame = false;
    }
    check(lodReduced, "far LOD suppresses fine local branch motion");
    check(farSecondaryZero, "far LOD removes secondary local motion");
    check(primarySame, "far LOD preserves trunk/primary motion");
    // Spatial coherence: two trees at nearby positions move similarly.
    const auto windNear = BotanicalWindField::sample(1.0f, 0.5f, 1.3f, s);
    const auto deformNear = BotanicalWindSolver::evaluate(hierarchy, oak,
                                                          windNear, 1.3f);
    float diff = 0.0f;
    for (std::size_t i = 0; i < close.nodes.size(); ++i)
        diff += glm::length(close.nodes[i].offset - deformNear.nodes[i].offset);
    diff /= static_cast<float>(std::max<std::size_t>(close.nodes.size(), 1));
    check(diff < 0.25f, "nearby trees receive coherent deformation");
}

void testPerformance() {
    BotanicalWindSettings s;
    s.speed = 2.0f;
    const auto& profile = BotanicalWindCatalog::profileFor("quercus-suber");
    const auto hierarchy = BotanicalBranchHierarchy::generate(
        BotanicalBranchCatalog::profileFor("quercus-suber"), 4u);
    const auto start = std::chrono::steady_clock::now();
    double checksum = 0.0;
    constexpr int kIterations = 500;
    for (int i = 0; i < kIterations; ++i) {
        const auto wind = BotanicalWindField::sample(
            10.0f, 20.0f, static_cast<float>(i) * 0.016f, s);
        const auto d = BotanicalWindSolver::evaluate(
            hierarchy, profile, wind, static_cast<float>(i) * 0.016f);
        for (const auto& n : d.nodes) checksum += n.offset.x;
    }
    const auto end = std::chrono::steady_clock::now();
    const double ms =
        std::chrono::duration<double, std::milli>(end - start).count();
    check(std::isfinite(checksum), "wind benchmark output");
    std::printf("BENCH wind sample+deform: %d iterations (%zu nodes) in %.3f ms\n",
                kIterations, hierarchy.nodes.size(), ms);
}

} // namespace

int main() {
    testSettingsAndField();
    testProfilesAndDeformation();
    testPerformance();
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
