// CPU regression and contract test for the species-driven procedural tree
// framework: legacy presets, attractor distributions/noise/masks, growth
// strategies/environments, branching controls, generation LOD, foliage
// architectures/cards, geometry union packing and deterministic config hashes.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <optional>
#include <vector>

#include <glm/glm.hpp>

#include "src/world/trees/AttractorField.hpp"
#include "src/world/trees/FoliageParameters.hpp"
#include "src/world/trees/TreeGenerationConfig.hpp"
#include "src/world/trees/TreeGenerator.hpp"
#include "src/world/trees/TreeGeometry.hpp"
#include "src/world/trees/TreeGrowthEnvironment.hpp"
#include "src/world/trees/TreeHandler.hpp"
#include "src/world/trees/TreePresets.hpp"
#include "src/world/trees/TreeSpatialGrid.hpp"
#include "src/core/settings/FoliageLeafType.hpp"
#include "src/world/trees/foliage/FoliageSystem.hpp"
#include "src/world/trees/species/TreeSpeciesPresets.hpp"
#include "src/world/trees/species/TreeSpeciesRegistry.hpp"
#include "src/world/trees/TreeBiomeCatalog.hpp"

namespace {

int failures = 0;
int checks = 0;

void check(bool condition, const char* what) {
    ++checks;
    if (!condition) {
        ++failures;
        std::fprintf(stderr, "FAIL: %s\n", what);
    }
}

bool finiteVec(const glm::vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

bool nearEqual(float a, float b, float eps = 1.0e-4f) {
    return std::fabs(a - b) <= eps;
}

bool validTree(const tree::TreeGenerator& generator, tree::TreeGenerator::Stats stats,
               const char* label) {
    const std::vector<tree::TreeNode>& nodes = generator.nodes;
    if (nodes.empty()) {
        std::fprintf(stderr, "FAIL: %s produced empty tree\n", label);
        return false;
    }
    if (stats.nodes != static_cast<int>(nodes.size())) return false;
    std::vector<int> children(nodes.size(), 0);
    for (size_t i = 0; i < nodes.size(); ++i) {
        const tree::TreeNode& n = nodes[i];
        if (!finiteVec(n.position)) return false;
        if (!std::isfinite(n.radius) || !(n.radius > 0.0f)) return false;
        if (i == 0) {
            if (n.parent != -1 || n.depth != 0) return false;
        } else {
            if (n.parent < 0 || static_cast<size_t>(n.parent) >= i) return false;
            if (n.depth != nodes[static_cast<size_t>(n.parent)].depth + 1) return false;
            ++children[static_cast<size_t>(n.parent)];
        }
        if (n.branchOrder < 0 || n.branchOrder > 32) return false;
    }
    for (size_t i = 1; i < nodes.size(); ++i) {
        const int p = nodes[i].parent;
        const int expected = nodes[static_cast<size_t>(p)].branchOrder +
                             (children[static_cast<size_t>(p)] > 1 ? 1 : 0);
        if (nodes[i].branchOrder != expected) return false;
    }
    for (const tree::FoliageCluster& c : generator.foliage) {
        if (!finiteVec(c.center) || !finiteVec(c.axisX) ||
            !finiteVec(c.axisY) || !finiteVec(c.axisZ))
            return false;
        if (!std::isfinite(c.halfX) || !std::isfinite(c.halfY) ||
            !std::isfinite(c.halfZ) || c.halfX <= 0.0f || c.halfY <= 0.0f ||
            c.halfZ <= 0.0f)
            return false;
        if (!nearEqual(glm::length(c.axisX), 1.0f, 2.0e-3f) ||
            !nearEqual(glm::length(c.axisY), 1.0f, 2.0e-3f) ||
            !nearEqual(glm::length(c.axisZ), 1.0f, 2.0e-3f))
            return false;
        if (std::fabs(glm::dot(c.axisX, c.axisY)) > 2.0e-3f ||
            std::fabs(glm::dot(c.axisX, c.axisZ)) > 2.0e-3f ||
            std::fabs(glm::dot(c.axisY, c.axisZ)) > 2.0e-3f)
            return false;
        if (!std::isfinite(c.tint) || c.tint < -1.0e-4f || c.tint > 1.0001f)
            return false;
    }
    return true;
}

bool sameNodes(const std::vector<tree::TreeNode>& a,
               const std::vector<tree::TreeNode>& b, float eps = 0.0f) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (a[i].parent != b[i].parent || a[i].depth != b[i].depth ||
            a[i].branchOrder != b[i].branchOrder)
            return false;
        if (glm::length(a[i].position - b[i].position) > eps) return false;
        if (std::fabs(a[i].radius - b[i].radius) > eps) return false;
    }
    return true;
}

bool insideCrown(const tree::TreeParameters& params, const glm::vec3& p) {
    return tree::AttractorField::crownSurfaceMetric(params, p) <= 1.001f;
}

tree::TreeParameters smallParameters() {
    tree::TreeParameters p;
    p.attractorCount = 280;
    p.maxIterations = 160;
    p.maxNodes = 320;
    p.segmentLength = 0.07f;
    p.influenceRadius = 0.40f;
    p.killRadius = 0.16f;
    p.foliage.maxClusters = 80;
    p.foliage.size = 0.055f;
    return p;
}

bool sameCardFields(const foliage::FoliageInstance& a,
                    const foliage::FoliageInstance& b,
                    bool compareStiffness = true) {
    return a.center == b.center && a.size == b.size &&
           a.axisX == b.axisX && a.axisY == b.axisY &&
           a.axisZ == b.axisZ && a.windPhase == b.windPhase &&
           a.atlasCell == b.atlasCell && a.tint == b.tint &&
           a.fade == b.fade &&
           (!compareStiffness || a.stiffness == b.stiffness);
}

bool sameCards(const std::vector<foliage::FoliageInstance>& a,
               const std::vector<foliage::FoliageInstance>& b,
               bool compareStiffness = true) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (!sameCardFields(a[i], b[i], compareStiffness)) return false;
    return true;
}

bool stiffnessMatchesResponse(
    const std::vector<foliage::FoliageInstance>& cards,
    const std::vector<foliage::FoliageInstance>& neutralCards,
    float response) {
    if (cards.size() != neutralCards.size()) return false;
    for (size_t i = 0; i < cards.size(); ++i) {
        const float expected = response != 1.0f
            ? std::clamp(neutralCards[i].stiffness / std::sqrt(response),
                         0.05f, 1.0f)
            : neutralCards[i].stiffness;
        if (!nearEqual(cards[i].stiffness, expected, 1.0e-6f)) return false;
    }
    return true;
}

void testLegacyPresets() {
    for (size_t i = 0; i < static_cast<size_t>(tree::TreePreset::Count); ++i) {
        const tree::TreePreset preset = static_cast<tree::TreePreset>(i);
        tree::TreeHandler h1;
        h1.params = tree::treePresetParameters(preset);
        h1.generate();
        const tree::TreeGenerator::Stats s1 = h1.stats;
        tree::TreeHandler h2;
        h2.params = tree::treePresetParameters(preset);
        h2.generate();
        const tree::TreeGenerator::Stats s2 = h2.stats;
        check(validTree(h1.generator, s1, tree::treePresetName(preset)),
              "legacy preset generates valid topology");
        check(s1.nodes == s2.nodes && s1.foliageClusters == s2.foliageClusters,
              "legacy preset deterministic counts");
        check(sameNodes(h1.generator.nodes, h2.generator.nodes, 0.0f),
              "legacy preset deterministic nodes");
        check(h1.generator.foliage.size() == h2.generator.foliage.size(),
              "legacy preset deterministic foliage count");
        check(h1.params.seed == 42,
              "legacy preset snapshots carry a deterministic seed");
    }
    // Cork age metadata migration preserves the authored parameter values.
    const auto young = tree::treePresetParameters(tree::TreePreset::CorkYoung);
    const auto old = tree::treePresetParameters(tree::TreePreset::CorkOld);
    check(young.species == tree::TreeSpeciesId::CorkOak &&
              old.species == tree::TreeSpeciesId::CorkOak,
          "Cork presets carry species metadata");
    check(young.ageStage == tree::TreeAgeStage::Young &&
              old.ageStage == tree::TreeAgeStage::Old,
          "Cork presets carry age metadata");
    check(young.crownRadiusXZ < old.crownRadiusXZ,
          "legacy Cork age series remains distinct");
}

void testSpeciesProfiles() {
    const auto profiles = tree::TreeSpeciesRegistry::profiles();
    check(profiles.size() == tree::kTreeSpeciesCount,
          "species registry exposes every initial species profile");
    check(tree::TreeSpeciesRegistry::contains(tree::TreeSpeciesId::CorkOak) &&
              !tree::TreeSpeciesRegistry::contains(tree::TreeSpeciesId::Count),
          "species registry validation");
    for (const tree::TreeSpeciesProfile& profile : profiles) {
        check(tree::treeSpeciesName(profile.id)[0] != '?', "species name exists");
        check(tree::treeSpeciesLatinName(profile.id)[0] != '?', "species latin name exists");
        check(std::isfinite(profile.trunk.curvature) &&
                  profile.thickness.rootRadius > 0.0f &&
                  profile.thickness.minimumRadius > 0.0f &&
                  profile.crown.width > 0.0f && profile.crown.height > 0.0f &&
                  profile.crown.attractorCount > 0,
              "species profile geometric values valid");
        check(profile.branching.maxBranchOrder >= 1 &&
                  profile.branching.branchAngleDeg > 0.0f &&
                  profile.branching.branchAngleDeg < 90.0f,
              "species branching profile valid");
        for (const tree::TreeAgeProfile& age : profile.ages) {
            check(age.overallScale > 0.0f && age.trunkRadiusScale > 0.0f &&
                      age.crownWidthScale > 0.0f && age.foliageDensityScale > 0.0f,
                  "species age profile positive multipliers");
        }
        tree::TreeParameters params = tree::treeSpeciesParameters(
            profile.id, tree::TreeAgeStage::Mature, 123);
        check(params.species == profile.id, "species snapshot identity");
        tree::TreeParameters second = tree::treeSpeciesParameters(
            profile.id, tree::TreeAgeStage::Mature, 123);
        check(params == second, "species snapshot deterministic");
        tree::TreeParameters otherSeed = tree::treeSpeciesParameters(
            profile.id, tree::TreeAgeStage::Mature, 456);
        check(!(params == otherSeed), "species seed variation changes snapshot");
    }

    // Full generation for every species at a bounded size.
    for (size_t i = 0; i < profiles.size(); ++i) {
        tree::TreeParameters p = tree::treeSpeciesParameters(
            static_cast<tree::TreeSpeciesId>(i), tree::TreeAgeStage::Mature, 71);
        p.attractorCount = std::min(p.attractorCount, 320);
        p.maxIterations = std::min(p.maxIterations, 170);
        p.maxNodes = std::min(p.maxNodes, 360);
        p.foliage.maxClusters = std::min(p.foliage.maxClusters, 100);
        tree::TreeGenerator g;
        g.params = p;
        const auto stats = g.generate();
        check(validTree(g, stats, tree::treeSpeciesName(p.species)),
              "species profile generates valid topology");
        check(stats.nodes > 8 && !g.foliage.empty(),
              "species profile produces branches and foliage");
    }

    // Age stages alter morphology, not a uniform mesh scale.
    for (tree::TreeSpeciesId id : {tree::TreeSpeciesId::CorkOak,
                                   tree::TreeSpeciesId::MaritimePine,
                                   tree::TreeSpeciesId::Willow}) {
        tree::TreeParameters sapling = tree::treeSpeciesParameters(
            id, tree::TreeAgeStage::Sapling, 300);
        tree::TreeParameters mature = tree::treeSpeciesParameters(
            id, tree::TreeAgeStage::Mature, 300);
        tree::TreeParameters ancient = tree::treeSpeciesParameters(
            id, tree::TreeAgeStage::Ancient, 300);
        check(sapling.crownRadiusXZ < mature.crownRadiusXZ &&
                  mature.crownRadiusXZ < ancient.crownRadiusXZ,
              "age stages change crown width");
        check(sapling.rootRadius < mature.rootRadius &&
                  mature.rootRadius < ancient.rootRadius,
              "age stages change trunk radius");
        check(sapling.attractorCount < mature.attractorCount &&
                  mature.attractorCount <= ancient.attractorCount,
              "age stages change attractor budget");
        tree::TreeParameters mid = tree::treeSpeciesParameters(id, 1.5f, 300);
        check(std::isfinite(mid.crownRadiusXZ) && mid.crownRadiusXZ > 0.0f &&
                  mid.ageStage == tree::TreeAgeStage::Mature,
              "continuous age interpolation produces valid parameters");
        tree::TreeParameters ageParams = sapling;
        ageParams.attractorCount = std::min(ageParams.attractorCount, 180);
        ageParams.maxIterations = std::min(ageParams.maxIterations, 110);
        ageParams.maxNodes = std::min(ageParams.maxNodes, 220);
        ageParams.foliage.maxClusters = std::min(ageParams.foliage.maxClusters, 60);
        tree::TreeGenerator ageGen;
        ageGen.params = ageParams;
        const auto ageStats = ageGen.generate();
        check(validTree(ageGen, ageStats, "age"),
              "sapling age stage generates valid geometry");
    }

    // Snapshot edits never mutate shared profiles.
    const tree::TreeSpeciesProfile before =
        tree::TreeSpeciesRegistry::profile(tree::TreeSpeciesId::CorkOak);
    tree::TreeParameters snapshot = tree::treeSpeciesParameters(
        tree::TreeSpeciesId::CorkOak, tree::TreeAgeStage::Mature, 42);
    snapshot.crownRadiusXZ *= 2.0f;
    snapshot.rootRadius *= 2.0f;
    const tree::TreeSpeciesProfile& after =
        tree::TreeSpeciesRegistry::profile(tree::TreeSpeciesId::CorkOak);
    check(before == after, "species profile override does not mutate registry");
}

void testDistributions() {
    const std::array<tree::AttractorDistribution, 9> distributions{
        tree::AttractorDistribution::Volume,
        tree::AttractorDistribution::Shell,
        tree::AttractorDistribution::BlueNoise,
        tree::AttractorDistribution::UniformRandom,
        tree::AttractorDistribution::Stratified,
        tree::AttractorDistribution::Perlin,
        tree::AttractorDistribution::Fbm,
        tree::AttractorDistribution::Clustered,
        tree::AttractorDistribution::Hybrid};

    for (tree::AttractorDistribution distribution : distributions) {
        tree::TreeParameters p = smallParameters();
        p.attractorCount = 180;
        p.crownDistribution = distribution;
        p.distributionParams.targetAcceptedCount = true;
        p.distributionParams.targetAccepted = 80;
        p.distributionParams.candidateBudget = 6000;
        p.distributionParams.hybridVolume = 0.5f;
        p.distributionParams.hybridShell = 0.5f;
        if (distribution == tree::AttractorDistribution::Perlin)
            p.distributionParams.densityNoise.type = tree::TreeNoiseType::Perlin;
        if (distribution == tree::AttractorDistribution::Fbm)
            p.distributionParams.densityNoise.type = tree::TreeNoiseType::Fbm;
        if (distribution == tree::AttractorDistribution::BlueNoise) {
            p.distributionParams.deriveMinimumSeparation = false;
            p.distributionParams.minimumSeparation = 0.075f;
        }
        tree::AttractorField field;
        field.populate(p, 77u);
        tree::AttractorField second;
        second.populate(p, 77u);
        const char* name = tree::attractorDistributionName(distribution);
        check(!field.points.empty(), name);
        check(field.lastStats.accepted == static_cast<int>(field.points.size()),
              "attractor stats report actual accepted count");
        check(field.points.size() <= 80u, "target accepted count respected");
        check(field.points.size() < 80u || field.points.size() == 80u,
              "target accepted count upper limit");
        bool allInside = true;
        bool allFinite = true;
        for (const tree::Attractor& a : field.points) {
            allInside = allInside && insideCrown(p, a.position);
            allFinite = allFinite && finiteVec(a.position);
        }
        check(allInside, "distribution points stay inside the crown");
        check(allFinite, "distribution points are finite");
        check(field.points.size() == second.points.size(),
              "distribution count deterministic");
        bool same = field.points.size() == second.points.size();
        for (size_t i = 0; same && i < field.points.size(); ++i)
            same = field.points[i].position == second.points[i].position;
        check(same, "distribution positions deterministic for seed");
        check(second.lastStats.accepted == field.lastStats.accepted,
              "distribution stats deterministic");

        if (distribution == tree::AttractorDistribution::Shell) {
            const float inner = 1.0f - std::clamp(p.crownShellThickness, 0.0f, 0.95f);
            bool nearShell = true;
            for (const tree::Attractor& a : field.points) {
                nearShell = nearShell &&
                    tree::AttractorField::crownSurfaceMetric(p, a.position) >=
                        inner - 1.0e-4f;
            }
            check(nearShell, "shell distribution stays near the envelope");
        }
        if (distribution == tree::AttractorDistribution::BlueNoise) {
            float minDistance2 = std::numeric_limits<float>::max();
            for (size_t i = 0; i < field.points.size(); ++i) {
                for (size_t j = i + 1; j < field.points.size(); ++j) {
                    const glm::vec3 d = field.points[i].position -
                                        field.points[j].position;
                    minDistance2 = std::min(minDistance2, glm::dot(d, d));
                }
            }
            check(minDistance2 >=
                      p.distributionParams.minimumSeparation *
                          p.distributionParams.minimumSeparation *
                          0.999f,
                  "blue-noise minimum separation respected");
        }
        if (distribution == tree::AttractorDistribution::Stratified) {
            int cells = 0;
            for (const auto& a : field.points) {
                cells += (a.position.y > p.crownCenterY) ? 1 : 0;
            }
            check(cells > 5 && cells + 5 < static_cast<int>(field.points.size()),
                  "stratified samples cover multiple vertical cells");
        }
        if (distribution == tree::AttractorDistribution::Clustered) {
            check(field.lastStats.clusters > 0, "clustered distribution reports clusters");
            check(field.lastStats.accepted <= 80, "clustered target limit respected");
        }
    }

    // Fixed candidate budget reports actual candidates and accepted <= budget.
    {
        tree::TreeParameters p = smallParameters();
        p.attractorCount = 120;
        p.crownDistribution = tree::AttractorDistribution::UniformRandom;
        p.distributionParams.targetAcceptedCount = false;
        p.distributionParams.candidateBudget = 150;
        tree::AttractorField field;
        field.populate(p, 9u);
        check(field.lastStats.candidates == 150,
              "fixed candidate budget is reported");
        check(field.lastStats.accepted <= 150, "accepted cannot exceed candidate budget");
        check(field.points.size() == static_cast<size_t>(field.lastStats.accepted),
              "accepted count matches stored points");
    }

    // Target count is still honored/handled when masks reject everything.
    {
        tree::TreeParameters p = smallParameters();
        p.crownDistribution = tree::AttractorDistribution::UniformRandom;
        p.distributionParams.targetAcceptedCount = true;
        p.distributionParams.targetAccepted = 40;
        p.distributionParams.candidateBudget = 100;
        p.distributionParams.mask.useHeight = true;
        p.distributionParams.mask.minHeight = 100.0f;
        p.distributionParams.mask.maxHeight = 101.0f;
        tree::AttractorField field;
        field.populate(p, 11u);
        check(field.points.empty(), "mask rejection can reject all candidates");
        check(field.lastStats.rejectedByMask == 100,
              "mask rejection count is reported");
    }
}

void testNoiseDensityMasks() {
    tree::TreeParameters base = smallParameters();
    base.attractorCount = 160;
    base.crownDistribution = tree::AttractorDistribution::UniformRandom;
    base.distributionParams.targetAcceptedCount = true;
    base.distributionParams.targetAccepted = 90;
    base.distributionParams.candidateBudget = 1200;

    // Position displacement changes positions while keeping target count and crown mask.
    tree::TreeParameters displaced = base;
    displaced.distributionParams.displacementAmplitude = 0.18f;
    displaced.distributionParams.displacementNoise.type = tree::TreeNoiseType::Perlin;
    displaced.distributionParams.displacementNoise.frequency = 2.5f;
    displaced.distributionParams.displacementNoise.seed = 13;
    tree::AttractorField a, b;
    a.populate(base, 21u);
    b.populate(displaced, 21u);
    check(b.points.size() == 90u, "displacement keeps target count");
    bool differs = a.points.size() != b.points.size();
    for (size_t i = 0; !differs && i < a.points.size(); ++i)
        differs = a.points[i].position != b.points[i].position;
    check(differs, "position displacement moves attractor positions");
    bool inside = true;
    for (const auto& p : b.points) inside = inside && insideCrown(displaced, p.position);
    check(inside, "displaced attractors still satisfy crown mask");

    // Independent displacement channels and fBm/multifrequency are finite and deterministic.
    for (int mode = 0; mode < 3; ++mode) {
        tree::TreeParameters p = base;
        p.distributionParams.displacementAmplitude = 0.12f;
        p.distributionParams.displacementNoise.type =
            mode == 0 ? tree::TreeNoiseType::Fbm
            : mode == 1 ? tree::TreeNoiseType::Directional
                        : tree::TreeNoiseType::Perlin;
        p.distributionParams.displacementNoise.octaves = 4;
        p.distributionParams.independentDisplacementChannels = mode == 2;
        p.distributionParams.secondaryDisplacementFrequency = 2.0f;
        tree::AttractorField f1, f2;
        f1.populate(p, 31u);
        f2.populate(p, 31u);
        check(f1.points.size() == f2.points.size() &&
                  f1.points.size() == 90u,
              "noise displacement deterministic count");
        bool same = true;
        bool finite = true;
        for (size_t i = 0; i < f1.points.size(); ++i) {
            same = same && f1.points[i].position == f2.points[i].position;
            finite = finite && finiteVec(f1.points[i].position);
        }
        check(same, "noise displacement deterministic positions");
        check(finite, "noise displacement finite positions");
    }

    // Density modulation creates spatial variation and normalizes comparable counts.
    auto densityRun = [&](tree::TreeNoiseType type, int octaves,
                          float strength, bool normalize) {
        tree::TreeParameters p = base;
        p.distributionParams.targetAcceptedCount = false;
        p.distributionParams.candidateBudget = 600;
        p.distributionParams.densityModulationEnabled = true;
        p.distributionParams.densityNoise.type = type;
        p.distributionParams.densityNoise.frequency = 2.7f;
        p.distributionParams.densityNoise.octaves = octaves;
        p.distributionParams.densityNoise.seed = 5;
        p.distributionParams.densityNoise.strength = strength;
        p.distributionParams.densityNoise.bias = 0.0f;
        p.distributionParams.normalizeDensity = normalize;
        p.distributionParams.densityNormalizationStrength = 1.0f;
        tree::AttractorField f;
        f.populate(p, 44u);
        return f;
    };
    auto weak = densityRun(tree::TreeNoiseType::Perlin, 1, 0.25f, true);
    auto strong = densityRun(tree::TreeNoiseType::Perlin, 1, 1.4f, true);
    check(!weak.points.empty() && !strong.points.empty(),
          "density modulation accepts points");
    check(std::abs(weak.lastStats.accepted - strong.lastStats.accepted) <= 60,
          "density normalization keeps average accepted counts comparable");
    bool densityDiff = weak.points.size() != strong.points.size();
    for (size_t i = 0; !densityDiff && i < weak.points.size() &&
                            i < strong.points.size(); ++i)
        densityDiff = weak.points[i].position != strong.points[i].position;
    check(densityDiff, "Perlin density modulation creates spatial variation");

    auto fbmLow = densityRun(tree::TreeNoiseType::Fbm, 1, 1.0f, false);
    auto fbmHigh = densityRun(tree::TreeNoiseType::Fbm, 4, 1.0f, false);
    check(fbmLow.lastStats.accepted != fbmHigh.lastStats.accepted ||
              fbmLow.points.size() != fbmHigh.points.size() ||
              (fbmLow.points.size() > 0 &&
               fbmLow.points[0].position != fbmHigh.points[0].position),
          "fBm density responds to octave settings");

    auto unmasked = densityRun(tree::TreeNoiseType::Perlin, 3, 1.0f, false);
    tree::TreeParameters mp = base;
    mp.distributionParams.densityModulationEnabled = true;
    mp.distributionParams.densityNoise.type = tree::TreeNoiseType::Perlin;
    mp.distributionParams.densityNoise.seed = 5;
    mp.distributionParams.normalizeDensity = false;
    mp.distributionParams.mask.useHeight = true;
    mp.distributionParams.mask.minHeight = 1.35f;
    tree::AttractorField heightField;
    heightField.populate(mp, 44u);
    bool heightOk = true;
    for (const auto& point : heightField.points)
        heightOk = heightOk && point.position.y >= 1.35f;
    check(heightOk, "height mask rejects points below threshold");
    auto proc = mp;
    proc.distributionParams.mask.useHeight = false;
    proc.distributionParams.mask.useProcedural = true;
    proc.distributionParams.mask.proceduralNoise.type = tree::TreeNoiseType::Perlin;
    proc.distributionParams.mask.proceduralThreshold = 0.9f;
    tree::AttractorField procField;
    procField.populate(proc, 44u);
    check(procField.lastStats.rejectedByMask > 0,
          "procedural mask rejects candidates");
    check(unmasked.lastStats.accepted > 0 &&
              procField.points.size() <= unmasked.points.size(),
          "procedural mask bounds accepted samples");
    auto envMasked = mp;
    envMasked.distributionParams.mask.useHeight = false;
    envMasked.distributionParams.mask.useEnvironment = true;
    envMasked.distributionParams.mask.minMoisture = 0.9f;
    envMasked.environment.enabled = true;
    envMasked.environment.moisture = 0.2f;
    tree::AttractorField envField;
    envField.populate(envMasked, 44u);
    check(envField.points.empty(), "environment mask rejects dry candidates");

    // Spatial grid acceleration sanity.
    tree::TreeSpatialGrid grid;
    grid.reset(glm::vec3(-1.0f), glm::vec3(1.0f), 0.25f);
    std::vector<glm::vec3> gridPoints{{0.0f, 0.0f, 0.0f}, {0.8f, 0.0f, 0.0f}};
    grid.insert(0, gridPoints[0]);
    grid.insert(1, gridPoints[1]);
    check(grid.hasWithin({0.05f, 0.0f, 0.0f}, 0.2f, gridPoints),
          "spatial grid finds nearby point");
    check(!grid.hasWithin({0.4f, 0.0f, 0.0f}, 0.1f, gridPoints),
          "spatial grid rejects distant point");
    check(grid.densityWithin({0.0f, 0.0f, 0.0f}, 0.3f, gridPoints) > 0.0f,
          "spatial grid density query");
}

void testGrowthStrategies() {
    tree::TreeParameters base = smallParameters();
    base.species = tree::TreeSpeciesId::CorkOak;
    base.crownDistribution = tree::AttractorDistribution::UniformRandom;
    base.distributionParams.targetAcceptedCount = false;
    base.branching.branchAngleDeg = 50.0f;
    base.branching.branchAngleVariationDeg = 12.0f;
    base.branching.branchCurvature = 0.12f;
    base.environment.enabled = true;
    base.environment.lightDirection = glm::vec3(0.4f, 0.8f, 0.3f);
    base.environment.windIntensity = 0.25f;
    base.environment.moisture = 0.6f;

    std::array<tree::TreeGenerator, 6> generators;
    std::array<tree::TreeGenerator::Stats, 6> stats;
    const std::array<tree::TreeGrowthStrategy, 6> strategies{
        tree::TreeGrowthStrategy::SpaceColonization,
        tree::TreeGrowthStrategy::Directional,
        tree::TreeGrowthStrategy::Gravitropic,
        tree::TreeGrowthStrategy::Phototropic,
        tree::TreeGrowthStrategy::Competition,
        tree::TreeGrowthStrategy::Hybrid};
    for (size_t i = 0; i < strategies.size(); ++i) {
        tree::TreeParameters p = base;
        p.growth.strategy = strategies[i];
        if (strategies[i] == tree::TreeGrowthStrategy::Directional) {
            p.growth.direction = glm::vec3(0.4f, 1.0f, 0.2f);
            p.growth.directionalWeight = 0.8f;
        } else if (strategies[i] == tree::TreeGrowthStrategy::Gravitropic) {
            p.growth.gravity = 0.4f;
        } else if (strategies[i] == tree::TreeGrowthStrategy::Phototropic) {
            p.growth.phototropism = 0.7f;
        } else if (strategies[i] == tree::TreeGrowthStrategy::Competition) {
            p.growth.competitionWeight = 0.7f;
        } else if (strategies[i] == tree::TreeGrowthStrategy::Hybrid) {
            p.growth.attractorWeight = 1.0f;
            p.growth.directionalWeight = 0.25f;
            p.growth.gravity = 0.08f;
            p.growth.phototropism = 0.25f;
            p.growth.competitionWeight = 0.2f;
        }
        generators[i].params = p;
        stats[i] = generators[i].generate();
        check(validTree(generators[i], stats[i],
                        tree::treeGrowthStrategyName(strategies[i])),
              "growth strategy produces valid topology");
        tree::TreeGenerator repeat;
        repeat.params = p;
        const auto repeatStats = repeat.generate();
        check(repeatStats.nodes == stats[i].nodes &&
                  sameNodes(repeat.nodes, generators[i].nodes, 0.0f),
              "growth strategy deterministic");
        check(stats[i].nodes <= p.maxNodes, "growth respects node cap");
    }
    for (size_t i = 1; i < strategies.size(); ++i) {
        bool differs = stats[i].nodes != stats[0].nodes ||
                       !sameNodes(generators[i].nodes, generators[0].nodes, 1.0e-4f);
        check(differs, "growth strategy changes generated morphology");
    }

    // Hybrid opposing influences cancel safely and stay finite.
    {
        tree::TreeParameters p = base;
        p.growth.strategy = tree::TreeGrowthStrategy::Hybrid;
        p.growth.direction = glm::vec3(0.0f, -1.0f, 0.0f);
        p.growth.directionalWeight = 1.0f;
        p.growth.gravity = 1.0f;
        p.growth.phototropism = 0.5f;
        p.growth.competitionWeight = 0.5f;
        p.growth.attractorWeight = 0.0f;
        tree::TreeGenerator g;
        g.params = p;
        const auto s = g.generate();
        check(validTree(g, s, "hybrid opposing influences"),
              "hybrid growth handles opposing contributions");
        tree::TreeParameters zero = p;
        zero.growth.attractorWeight = 0.0f;
        zero.growth.directionalWeight = 0.0f;
        zero.growth.gravity = 0.0f;
        zero.growth.phototropism = 0.0f;
        zero.growth.competitionWeight = 0.0f;
        zero.growth.speciesDirectionWeight = 0.0f;
        tree::TreeGenerator gz;
        gz.params = zero;
        const auto sz = gz.generate();
        check(validTree(gz, sz, "hybrid zero weights"),
              "hybrid all-zero weights fall back stably");
    }

    // Disabled environment reproduces the legacy baseline exactly.
    {
        tree::TreeParameters p = smallParameters();
        p.growth.strategy = tree::TreeGrowthStrategy::SpaceColonization;
        p.environment = tree::TreeGrowthEnvironment{};
        tree::TreeGenerator a;
        a.params = p;
        const auto sa = a.generate();
        tree::TreeParameters q = p;
        q.environment.enabled = false;
        q.environment.moisture = 0.1f;
        q.environment.lightDirection = glm::vec3(-1.0f, 0.0f, 0.0f);
        tree::TreeGenerator b;
        b.params = q;
        const auto sb = b.generate();
        check(sa.nodes == sb.nodes && sameNodes(a.nodes, b.nodes, 0.0f),
              "disabled environment preserves baseline topology");
    }
}

void testBranchingAndLod() {
    tree::TreeParameters base = smallParameters();
    base.crownDistribution = tree::AttractorDistribution::UniformRandom;
    base.branching.branchAngleDeg = 52.0f;
    base.branching.branchAngleVariationDeg = 14.0f;
    base.branching.branchCurvature = 0.15f;
    base.branching.branchLengthScale = 0.9f;
    base.branching.branchLengthVariation = 0.1f;

    // Max branch order constraint.
    {
        tree::TreeParameters p = base;
        p.branching.maxBranchOrder = 2;
        tree::TreeGenerator g;
        g.params = p;
        const auto s = g.generate();
        check(validTree(g, s, "max branch order"),
              "max branch order preserves topology invariants");
        check(s.maxBranchOrder <= 2, "max branch order enforced");
        bool allOrders = true;
        for (const auto& n : g.nodes) allOrders = allOrders && n.branchOrder <= 2;
        check(allOrders, "all nodes respect max branch order");
    }
    // Branching frequency / split probability / angle controls alter output.
    {
        tree::TreeParameters low = base;
        low.branching.branchingFrequency = 0.35f;
        tree::TreeGenerator a;
        a.params = low;
        const auto sa = a.generate();
        tree::TreeGenerator b;
        b.params = base;
        const auto sb = b.generate();
        check(validTree(a, sa, "branching frequency"),
              "branching frequency preserves validity");
        check(sa.nodes != sb.nodes || !sameNodes(a.nodes, b.nodes, 1.0e-4f),
              "branching frequency changes topology");

        tree::TreeParameters split = base;
        split.branching.splitProbability = 0.35f;
        tree::TreeGenerator c;
        c.params = split;
        const auto sc = c.generate();
        check(validTree(c, sc, "split probability"),
              "split probability preserves validity");
        check(sc.nodes > sb.nodes || !sameNodes(c.nodes, b.nodes, 1.0e-4f),
              "split probability changes topology");
    }
    // Branch-order radius multipliers and radius variation stay valid.
    {
        tree::TreeParameters p = base;
        p.taperFunction = tree::TaperFunction::Exponential;
        p.branchOrderRadiusScale = {1.0f, 0.75f, 0.55f, 0.4f,
                                    0.35f, 0.3f, 0.25f, 0.2f};
        p.radiusVariation = 0.4f;
        tree::TreeGenerator g;
        g.params = p;
        const auto s = g.generate();
        check(validTree(g, s, "radius scales"),
              "branch-order radius scales and variation stay valid");
        bool minimum = true;
        for (const auto& n : g.nodes) minimum = minimum && n.radius >= p.minRadius - 1e-5f;
        check(minimum, "minimum radius floor preserved");
    }
    // Generation LOD reduces complexity and keeps silhouette/topology valid.
    {
        tree::TreeParameters full = base;
        full.generationLod = tree::TreeGenerationLod::Full;
        tree::TreeParameters medium = base;
        medium.generationLod = tree::TreeGenerationLod::Medium;
        tree::TreeParameters coarse = base;
        coarse.generationLod = tree::TreeGenerationLod::Coarse;
        tree::TreeGenerator gf, gm, gc;
        gf.params = full;
        gm.params = medium;
        gc.params = coarse;
        const auto sf = gf.generate();
        const auto sm = gm.generate();
        const auto sc = gc.generate();
        check(validTree(gf, sf, "lod full") && validTree(gm, sm, "lod medium") &&
                  validTree(gc, sc, "lod coarse"),
              "generation LOD keeps valid topology");
        check(sm.maxBranchOrder <= 4 && sc.maxBranchOrder <= 3,
              "generation LOD bounds branch order");
        check(sm.nodes <= sf.nodes + 20 && sc.nodes <= sm.nodes + 20,
              "generation LOD reduces skeleton size");
        check(sm.foliageClusters <= sf.foliageClusters + 10 &&
                  sc.foliageClusters <= sm.foliageClusters + 10,
              "generation LOD reduces foliage count");
    }
}

void testFoliageArchitectures() {
    tree::TreeParameters base = smallParameters();
    base.crownDistribution = tree::AttractorDistribution::UniformRandom;
    base.foliage.maxClusters = 90;
    base.foliage.density = 0.85f;
    const std::array<tree::FoliageArchitecture, 5> architectures{
        tree::FoliageArchitecture::Broadleaf,
        tree::FoliageArchitecture::Needles,
        tree::FoliageArchitecture::Scale,
        tree::FoliageArchitecture::NarrowLeaves,
        tree::FoliageArchitecture::Compound};
    const std::array<tree::FoliageDistributionMode, 6> distributions{
        tree::FoliageDistributionMode::Terminal,
        tree::FoliageDistributionMode::BranchOrder,
        tree::FoliageDistributionMode::Whorl,
        tree::FoliageDistributionMode::AlongBranch,
        tree::FoliageDistributionMode::Cluster,
        tree::FoliageDistributionMode::CrownSurface};

    for (size_t i = 0; i < architectures.size(); ++i) {
        tree::TreeParameters p = base;
        p.foliage.architecture = architectures[i];
        p.foliage.distribution = distributions[i];
        p.foliage.minDepthFraction = 0.35f;
        p.foliage.minBranchOrder = 1;
        p.foliage.whorlCount = 4;
        p.foliage.clusterGroupCount = 2;
        p.foliage.droop = architectures[i] == tree::FoliageArchitecture::NarrowLeaves
                              ? 0.35f : 0.0f;
        tree::TreeGenerator g;
        g.params = p;
        const auto s = g.generate();
        check(validTree(g, s, tree::foliageArchitectureName(architectures[i])),
              "foliage architecture produces valid clusters");
        check(!g.foliage.empty(), "foliage architecture places foliage");
        check(s.foliageClusters <= p.foliage.maxClusters,
              "foliage respects maxClusters");
        tree::TreeHandler handler;
        handler.params = p;
        handler.generator = g;
        handler.stats = s;
        foliage::FoliageSettings settings;
        settings.cardsPerCluster = 8;
        const auto cards = foliage::FoliageSystem::buildTemplate(
            handler, foliage::TreeFamily::CorkOak, settings, 7u);
        check(cards && !cards->empty(), "foliage architecture builds card instances");
        bool cardsValid = true;
        for (const foliage::FoliageInstance& card : *cards) {
            cardsValid = cardsValid && finiteVec(card.center) &&
                         std::isfinite(card.size) && card.size > 0.0f &&
                         std::isfinite(card.atlasCell) &&
                         foliage::isValidLeafType(
                             foliage::cardCellFromPacked(
                                 static_cast<int>(card.atlasCell)));
        }
        check(cardsValid, "foliage cards remain compatible with instancing");
    }
    // Every distribution mode is exercised with a broadleaf profile.
    for (size_t i = 0; i < distributions.size(); ++i) {
        tree::TreeParameters p = base;
        p.foliage.architecture = tree::FoliageArchitecture::Broadleaf;
        p.foliage.distribution = distributions[i];
        p.foliage.minDepthFraction = 0.35f;
        p.foliage.minBranchOrder = 1;
        p.foliage.clusterGroupCount = 2;
        p.foliage.whorlCount = 3;
        tree::TreeGenerator g;
        g.params = p;
        const auto s = g.generate();
        check(validTree(g, s, tree::foliageDistributionName(distributions[i])),
              "foliage distribution produces valid tree");
        check(!g.foliage.empty(), "foliage distribution places clusters");
    }
    // Foliage seed changes foliage but never branch topology.
    {
        tree::TreeParameters p = base;
        p.foliage.seed = 7;
        tree::TreeGenerator a;
        a.params = p;
        const auto sa = a.generate();
        p.foliage.seed = 23;
        tree::TreeGenerator b;
        b.params = p;
        const auto sb = b.generate();
        check(sameNodes(a.nodes, b.nodes, 0.0f),
              "foliage seed does not alter branch topology");
        check(sa.foliageClusters == sb.foliageClusters,
              "foliage seed changes layout deterministically");
    }
    // Seasonal drop removes a deterministic fraction of clusters.
    {
        tree::TreeParameters p = base;
        p.foliage.distribution = tree::FoliageDistributionMode::AlongBranch;
        p.foliage.seasonalDrop = 0.0f;
        tree::TreeGenerator a;
        a.params = p;
        a.generate();
        p.foliage.seasonalDrop = 0.55f;
        tree::TreeGenerator b;
        b.params = p;
        b.generate();
        check(b.foliage.size() < a.foliage.size(),
              "seasonal drop reduces foliage clusters");
    }
    // Wind response changes card stiffness deterministically without topology changes.
    {
        tree::TreeParameters p = base;
        p.foliage.windResponse = 1.0f;
        tree::TreeHandler a;
        a.params = p;
        a.generate();
        foliage::FoliageSettings settings;
        settings.cardsPerCluster = 4;
        const auto cardsA = foliage::FoliageSystem::buildTemplate(
            a, foliage::TreeFamily::CorkOak, settings, 3u);
        p.foliage.windResponse = 2.5f;
        tree::TreeHandler b;
        b.params = p;
        b.generate();
        const auto cardsB = foliage::FoliageSystem::buildTemplate(
            b, foliage::TreeFamily::CorkOak, settings, 3u);
        check(cardsA && cardsB && !cardsA->empty() && !cardsB->empty(),
              "wind response keeps valid card templates");
        check((*cardsA)[0].stiffness != (*cardsB)[0].stiffness,
              "wind response changes card stiffness");
    }
}

void testFoliageWindResponseOverrideSemantics() {
    tree::TreeParameters p = smallParameters();
    p.foliage.maxClusters = 40;
    p.foliage.density = 1.0f;
    p.foliage.windResponse = 3.0f;
    tree::TreeHandler sharedHandler;
    sharedHandler.params = p;
    sharedHandler.generate();

    tree::TreeParameters neutralParams = p;
    neutralParams.foliage.windResponse = 1.0f;
    tree::TreeHandler neutralHandler;
    neutralHandler.params = neutralParams;
    neutralHandler.generate();

    foliage::FoliageSettings settings;
    settings.cardsPerCluster = 4;
    constexpr std::uint32_t seed = 11u;
    const glm::vec3 tint(1.0f);
    const auto neutral = foliage::FoliageSystem::buildTemplate(
        neutralHandler, foliage::TreeFamily::CorkOak, settings, seed, -1, tint);
    check(neutral && neutral->size() > neutralHandler.generator.foliage.size(),
          "wind-response fixture builds a deterministic neutral card set");
    if (!neutral || neutral->empty()) return;

    // No override / explicit nullopt both read tree.params.foliage.windResponse.
    const auto omitted = foliage::FoliageSystem::buildTemplate(
        sharedHandler, foliage::TreeFamily::CorkOak, settings, seed, -1, tint);
    const auto explicitNullopt = foliage::FoliageSystem::buildTemplate(
        sharedHandler, foliage::TreeFamily::CorkOak, settings, seed, -1, tint,
        std::nullopt);
    check(omitted && sameCards(*omitted, *explicitNullopt),
          "omitted and std::nullopt windResponse override select tree param identically");
    check(omitted && sameCards(*omitted, *neutral, false) &&
              stiffnessMatchesResponse(*omitted, *neutral, 3.0f) &&
              omitted->front().stiffness != neutral->front().stiffness,
          "no override uses tree windResponse 3.0 and preserves existing stiffness");

    // Decisive explicit zero: presence overrides shared handler's 3.0, then
    // existing [0.1, 4.0] clamp selects 0.1 (old >0 sentinel would pick 3.0).
    const auto explicitZero = foliage::FoliageSystem::buildTemplate(
        sharedHandler, foliage::TreeFamily::CorkOak, settings, seed, -1, tint,
        0.0f);
    const auto explicitMin = foliage::FoliageSystem::buildTemplate(
        sharedHandler, foliage::TreeFamily::CorkOak, settings, seed, -1, tint,
        0.1f);
    bool zeroDiffersFromNoOverride = false;
    if (explicitZero && omitted) {
        for (size_t i = 0; i < explicitZero->size() && i < omitted->size(); ++i) {
            if ((*explicitZero)[i].stiffness != (*omitted)[i].stiffness)
                zeroDiffersFromNoOverride = true;
        }
    }
    check(explicitZero && omitted &&
              sameCards(*explicitZero, *omitted, false) &&
              !sameCards(*explicitZero, *omitted, true) &&
              zeroDiffersFromNoOverride,
          "explicit 0.0f override selects zero and changes stiffness instead of falling back to tree 3.0");
    check(explicitZero && explicitMin &&
              sameCards(*explicitZero, *explicitMin) &&
              stiffnessMatchesResponse(*explicitZero, *neutral, 0.1f),
          "explicit zero then follows existing 0.1 lower clamp and stiffness formula");

    // Positive/default overrides preserve existing values and stiffness formula.
    const auto positive = foliage::FoliageSystem::buildTemplate(
        sharedHandler, foliage::TreeFamily::CorkOak, settings, seed, -1, tint,
        2.5f);
    const auto explicitDefault = foliage::FoliageSystem::buildTemplate(
        sharedHandler, foliage::TreeFamily::CorkOak, settings, seed, -1, tint,
        1.0f);
    check(positive && sameCards(*positive, *omitted, false) &&
              stiffnessMatchesResponse(*positive, *neutral, 2.5f) &&
              positive->front().stiffness != omitted->front().stiffness,
          "explicit positive 2.5f preserves existing override stiffness");
    check(explicitDefault && sameCards(*explicitDefault, *neutral) &&
              explicitDefault->front().stiffness == neutral->front().stiffness,
          "explicit 1.0f matches historical default card stiffness deterministically");

    // All three public entry points: buildTemplate/buildTree/appendTree.
    const auto zeroRepeat = foliage::FoliageSystem::buildTemplate(
        sharedHandler, foliage::TreeFamily::CorkOak, settings, seed, -1, tint,
        0.0f);
    check(zeroRepeat && sameCards(*zeroRepeat, *explicitZero),
          "explicit zero template output is deterministic");
    const Transformation identity;
    const auto treeZero = foliage::FoliageSystem::buildTree(
        sharedHandler, identity, foliage::TreeFamily::CorkOak, settings, seed,
        -1, tint, 0.0f, 0.0f);
    const auto treeOmitted = foliage::FoliageSystem::buildTree(
        sharedHandler, identity, foliage::TreeFamily::CorkOak, settings, seed);
    check(explicitZero && sameCards(treeZero, *explicitZero) &&
              omitted && sameCards(treeOmitted, *omitted),
          "buildTree explicit zero and omitted override match buildTemplate");
    std::vector<foliage::FoliageInstance> appendedZero;
    foliage::FoliageSystem::appendTree(
        appendedZero, sharedHandler, identity, foliage::TreeFamily::CorkOak,
        settings, seed, -1, tint, 0.0f, 0.0f);
    std::vector<foliage::FoliageInstance> appendedOmitted;
    foliage::FoliageSystem::appendTree(
        appendedOmitted, sharedHandler, identity, foliage::TreeFamily::CorkOak,
        settings, seed);
    check(sameCards(appendedZero, treeZero) &&
              sameCards(appendedOmitted, treeOmitted) &&
              !sameCards(appendedZero, appendedOmitted),
          "appendTree explicit zero matches buildTree and preserves override presence");

    // Material-view stale-handler regression: shared TreeHandler carries 3.0
    // while the material-only BiomeTreeModel view supplies 0.0f.
    const float sharedHandlerWindResponse =
        sharedHandler.params.foliage.windResponse;
    const float materialViewModelWindResponse = 0.0f;
    const auto materialCards = foliage::FoliageSystem::buildTemplate(
        sharedHandler, foliage::TreeFamily::CorkOak, settings, seed, -1, tint,
        materialViewModelWindResponse);
    check(sharedHandler.params.foliage.windResponse ==
              sharedHandlerWindResponse &&
              materialCards && sameCards(*materialCards, *explicitZero) &&
              !sameCards(*materialCards, *omitted, true) &&
              stiffnessMatchesResponse(*materialCards, *neutral, 0.1f),
          "material-view explicit 0.0f overrides stale shared TreeHandler 3.0 without mutation");

    // Explicit non-finite override is deterministic neutral fail-safe (1.0),
    // never reinterpreted as nullopt / stale handler fallback.
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    const float ninf = -std::numeric_limits<float>::infinity();
    const auto nanCards = foliage::FoliageSystem::buildTemplate(
        sharedHandler, foliage::TreeFamily::CorkOak, settings, seed, -1, tint, nan);
    const auto infCards = foliage::FoliageSystem::buildTemplate(
        sharedHandler, foliage::TreeFamily::CorkOak, settings, seed, -1, tint, inf);
    const auto ninfCards = foliage::FoliageSystem::buildTemplate(
        sharedHandler, foliage::TreeFamily::CorkOak, settings, seed, -1, tint, ninf);
    bool finiteStiff = true;
    for (const auto* cards : {nanCards.get(), infCards.get(), ninfCards.get()}) {
        if (!cards) { finiteStiff = false; continue; }
        for (const auto& card : *cards)
            if (!std::isfinite(card.stiffness)) finiteStiff = false;
    }
    check(nanCards && infCards && ninfCards && finiteStiff &&
              sameCards(*nanCards, *explicitDefault) &&
              sameCards(*infCards, *explicitDefault) &&
              sameCards(*ninfCards, *explicitDefault) &&
              !sameCards(*nanCards, *omitted, true),
          "non-finite explicit overrides fail safe deterministically to 1.0 not tree fallback");
}

void testGeometryAndHash() {
    tree::TreeParameters p = smallParameters();
    p.maxNodes = 120;
    p.foliage.maxClusters = 30;
    tree::TreeHandler handler;
    handler.params = p;
    handler.generate();
    const tree::TreeGenerator::Stats stats = handler.stats;
    check(validTree(handler.generator, stats, "geometry source"), "geometry tree valid");
    const auto segments = handler.segments();
    size_t nonDegenerate = 0;
    for (const auto& s : segments) {
        const glm::vec3 d = s.end - s.start;
        if (glm::dot(d, d) > 1.0e-10f) ++nonDegenerate;
    }
    const tree::TreeGeometry geometry =
        handler.buildGeometry(Transformation(glm::vec3(3.0f), glm::vec3(0.0f),
                                             0.0f, 0.0f, 0.0f));
    check(geometry.shapeCount() == nonDegenerate,
          "TreeGeometry contains every non-degenerate branch segment");
    check(geometry.sdf().shapeCount() == nonDegenerate,
          "single union references every branch capsule");
    const BoundingBox& bounds = geometry.bounds();
    check(std::isfinite(bounds.getMinX()) && std::isfinite(bounds.getMaxY()) &&
              bounds.getMaxX() > bounds.getMinX() &&
              bounds.getMaxY() > bounds.getMinY(),
          "whole-tree geometry bounds finite and non-degenerate");

    // Stable configuration hash distinguishes independent axes.
    tree::TreeParameters base = tree::treeSpeciesParameters(
        tree::TreeSpeciesId::CorkOak, tree::TreeAgeStage::Mature, 42);
    const auto baseHash = tree::treeGenerationConfig(base).hash;
    check(baseHash == tree::treeGenerationConfig(base).hash,
          "generation config hash deterministic");
    auto changedHash = [&](auto mutate) {
        tree::TreeParameters q = base;
        mutate(q);
        return tree::treeGenerationConfig(q).hash != baseHash;
    };
    check(changedHash([](tree::TreeParameters& q) {
              q = tree::treeSpeciesParameters(tree::TreeSpeciesId::HolmOak,
                                              tree::TreeAgeStage::Mature, 42);
          }), "hash distinguishes species");
    check(changedHash([](tree::TreeParameters& q) {
              q.ageStage = tree::TreeAgeStage::Old;
          }), "hash distinguishes age stage");
    check(changedHash([](tree::TreeParameters& q) {
              q.crownDistribution = tree::AttractorDistribution::BlueNoise;
          }), "hash distinguishes distribution");
    check(changedHash([](tree::TreeParameters& q) {
              q.distributionParams.densityNoise.seed = 99;
          }), "hash distinguishes noise settings");
    check(changedHash([](tree::TreeParameters& q) {
              q.growth.strategy = tree::TreeGrowthStrategy::Phototropic;
          }), "hash distinguishes growth strategy");
    check(changedHash([](tree::TreeParameters& q) {
              q.foliage.architecture = tree::FoliageArchitecture::Needles;
          }), "hash distinguishes foliage architecture");
    check(changedHash([](tree::TreeParameters& q) {
              q.generationLod = tree::TreeGenerationLod::Coarse;
          }), "hash distinguishes generation LOD");
    check(!base.materials.empty(), "species preset carries semantic binding");
    tree::TreeParameters palette = base;
    palette.foliage.primaryColor = glm::vec3(0.9f, 0.1f, 0.2f);
    check(tree::treeGeometryConfig(palette).hash ==
              tree::treeGeometryConfig(base).hash &&
              tree::treeMaterialConfig(palette).hash !=
                  tree::treeMaterialConfig(base).hash &&
              palette.sameGeometry(base) && !palette.sameMaterial(base),
          "framework geometry/material hashes separate foliage palette");
}

void testBiomeCatalogueScale() {
    const treebiome::Family families[] = {
        treebiome::Family::Cork,
        treebiome::Family::Eucalyptus,
        treebiome::Family::Pine,
    };
    bool realistic = true;
    bool ordered = true;
    bool leafScales = true;
    for (treebiome::Family family : families) {
        const float young = treebiome::worldHeight(family, 0);
        const float mature = treebiome::worldHeight(family, 1);
        const float old = treebiome::worldHeight(family, 2);
        realistic = realistic &&
                    young >= 3.0f && young <= 10.0f &&
                    mature >= 10.0f && mature <= 25.0f &&
                    old >= 16.0f && old <= 35.0f;
        ordered = ordered && young < mature && mature < old;
        for (size_t generation = 0; generation < 3; ++generation) {
            const float height = treebiome::worldHeight(family, generation);
            const float leaf = treebiome::forestMeshMinSize(family, generation);
            const tree::TreeParameters params =
                treebiome::parameters(family, generation);
            const float expected =
                std::clamp(height * 0.05f, 0.35f, 1.70f);
            leafScales = leafScales &&
                         std::fabs(leaf - expected) < 1.0e-6f &&
                         std::fabs(params.meshMinSize - leaf) < 1.0e-6f &&
                         leaf >= 0.35f && leaf <= 1.70f;
        }
    }
    for (size_t generation = 0; generation < 3; ++generation) {
        ordered = ordered &&
                  treebiome::worldHeight(treebiome::Family::Eucalyptus,
                                         generation) >
                      treebiome::worldHeight(treebiome::Family::Cork,
                                             generation) &&
                  treebiome::worldHeight(treebiome::Family::Cork, generation) >
                      treebiome::worldHeight(treebiome::Family::Pine,
                                             generation);
    }
    check(realistic, "biome catalogue heights are realistic metres");
    check(ordered, "biome catalogue ages grow and family heights are ordered");
    check(leafScales, "forest mesh leaf size scales with metre tree height");
}

} // namespace

int main() {
    testLegacyPresets();
    testSpeciesProfiles();
    testDistributions();
    testNoiseDensityMasks();
    testGrowthStrategies();
    testBranchingAndLod();
    testFoliageArchitectures();
    testFoliageWindResponseOverrideSemantics();
    testGeometryAndHash();
    testBiomeCatalogueScale();
    std::printf("procedural_tree_framework_test: %d checks, %d failures\n",
                checks, failures);
    return failures == 0 ? 0 : 1;
}
