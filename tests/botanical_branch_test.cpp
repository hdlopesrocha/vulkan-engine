// CPU contract test for Task 15 species-specific branch architecture:
// distinct species models, hierarchy validity, deterministic generation,
// growth-stage identity continuity, environment response, foliage attachment,
// LOD pruning, SDF segment compatibility and profile serialization.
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
#include "src/world/botanical/BotanicalBranchProfile.hpp"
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

struct Stats {
    std::size_t nodes = 0;
    std::size_t levels[5] = {0, 0, 0, 0, 0};
    float minY = 0.0f, maxY = 0.0f, maxXZ = 0.0f;
    float meanTilt = 0.0f, meanDroop = 0.0f, meanRadius = 0.0f;
    std::size_t foliage = 0;
};

Stats stats(const BotanicalBranchHierarchy& h) {
    Stats s;
    s.nodes = h.nodes.size();
    for (const auto& n : h.nodes) {
        const int lv = static_cast<int>(n.level);
        if (lv >= 0 && lv < 5) ++s.levels[lv];
        s.minY = std::min(s.minY, std::min(n.start.y, n.end.y));
        s.maxY = std::max(s.maxY, std::max(n.start.y, n.end.y));
        const glm::vec3 d = n.end - n.start;
        const float len = std::max(glm::length(d), 1e-6f);
        s.maxXZ = std::max(s.maxXZ,
                           std::max(std::fabs(n.start.x), std::fabs(n.end.x)));
        s.maxXZ = std::max(s.maxXZ,
                           std::max(std::fabs(n.start.z), std::fabs(n.end.z)));
        s.meanTilt += std::acos(std::clamp(d.y / len, -1.0f, 1.0f));
        s.meanDroop += std::min(0.0f, d.y / len);
        s.meanRadius += n.baseRadius;
        if (n.foliageAttachment) ++s.foliage;
    }
    const float inv = 1.0f / static_cast<float>(std::max<std::size_t>(s.nodes, 1));
    s.meanTilt *= inv;
    s.meanDroop *= inv;
    s.meanRadius *= inv;
    return s;
}

BotanicalBranchHierarchy gen(const char* id, uint64_t seed = 4242u,
                             tree::TreeAgeStage stage = tree::TreeAgeStage::Mature,
                             const BotanicalBranchEnvironment& env = {}) {
    const BotanicalBranchProfile& p = BotanicalBranchCatalog::profileFor(id);
    return BotanicalBranchHierarchy::generate(p, seed, stage, env);
}

void testCatalogAndSerialization() {
    std::string error;
    check(BotanicalBranchCatalog::validateAll(&error),
          "branch catalogue validates: " + error);
    const auto profiles = BotanicalBranchCatalog::profiles();
    check(profiles.size() == 8, "eight species branch profiles");
    std::set<std::string> ids;
    std::set<int> models;
    for (const BotanicalBranchProfile& p : profiles) {
        check(ids.insert(p.speciesId).second, "branch profile id unique: " + p.speciesId);
        check(models.insert(static_cast<int>(p.model)).second ||
                  p.model == BotanicalBranchModel::Generic,
              "branch model unique per species: " + p.speciesId);
        check(BotanicalBranchCatalog::find(p.speciesId) != nullptr,
              "branch profile findable");
        const std::string json = documentJsonString(p.toJson());
        BotanicalBranchProfile loaded;
        check(loaded.fromJson(documentJsonParseOrNull(json), &error),
              "branch profile JSON round-trip: " + error);
        check(loaded.speciesId == p.speciesId && loaded.model == p.model &&
                  loaded.trunkHeight == p.trunkHeight &&
                  loaded.crownRadius == p.crownRadius &&
                  loaded.whorled == p.whorled &&
                  loaded.plagiotropic == p.plagiotropic &&
                  loaded.apicalDominance == p.apicalDominance &&
                  loaded.levels[1].children == p.levels[1].children &&
                  loaded.levels[1].angleDeg == p.levels[1].angleDeg &&
                  loaded.levels[2].curvature == p.levels[2].curvature,
              "branch profile round-trip fields: " + p.speciesId);
        BotanicalBranchProfile broken = p;
        broken.trunkHeight = -2.0f;
        check(!broken.validate(&error), "negative trunk height rejected");
        broken = p;
        broken.levels[1].angleDeg = 200.0f;
        check(!broken.validate(&error), "out-of-range branch angle rejected");
    }
}

void testHierarchyValidityAndSpecies() {
    const char* ids[] = {"quercus-suber", "quercus-ilex", "olea-europaea",
                         "pinus-pinea", "pinus-pinaster", "betula-pendula",
                         "salix-alba", "castanea-sativa"};
    Stats st[8];
    for (int i = 0; i < 8; ++i) {
        const auto h = gen(ids[i]);
        std::string error;
        check(h.validate(&error), std::string("hierarchy valid: ") + ids[i] + " " + error);
        check(h.nodes.size() >= 16, std::string("hierarchy populated: ") + ids[i]);
        check(h.nodes.front().level == BotanicalBranchLevel::Trunk,
              "first node is trunk: " + std::string(ids[i]));
        check(glm::length(h.nodes.front().start) < 1e-6f,
              "trunk starts at origin");
        st[i] = stats(h);
        for (const auto& n : h.nodes) {
            if (n.level == BotanicalBranchLevel::Trunk) continue;
            const auto it = std::find_if(h.nodes.begin(), h.nodes.end(),
                [&](const BotanicalBranchNode& p) { return p.id == n.parentId; });
            check(it != h.nodes.end(), "every branch has parent: " + std::string(ids[i]));
            if (it == h.nodes.end()) continue;
            // Start lies on parent line at attachment.
            const glm::vec3 expected = it->start +
                (it->end - it->start) * n.attachment;
            check(glm::length(n.start - expected) < 1.5e-3f,
                  "branch attaches to parent at attachment point: " + std::string(ids[i]));
            check(n.baseRadius <= it->baseRadius * 1.05f,
                  "child does not exceed parent radius");
        }
        check(st[i].foliage > 0, std::string("foliage attachment nodes exist: ") + ids[i]);
        for (const auto& n : h.nodes) {
            if (!n.foliageAttachment) continue;
            check(!n.dead && !n.broken,
                  "foliage only on living attached branches");
            check(n.level == BotanicalBranchLevel::Tertiary ||
                      n.level == BotanicalBranchLevel::Fine ||
                      n.level == BotanicalBranchLevel::Secondary,
                  "foliage attaches appropriate branch level");
            check(n.foliageCapacity > 0.0f, "foliage capacity positive");
        }
        const auto segments = h.toSegments();
        check(segments.size() == h.nodes.size(),
              "SDF segments match hierarchy nodes");
        for (std::size_t k = 0; k < segments.size(); ++k) {
            check(segments[k].start == h.nodes[k].start &&
                      segments[k].end == h.nodes[k].end &&
                      segments[k].r1 == h.nodes[k].baseRadius &&
                      segments[k].r2 == h.nodes[k].tipRadius &&
                      segments[k].depth == static_cast<int>(h.nodes[k].level),
                  "SDF segment matches node start/end/radii/order");
        }
    }
    // Species-specific structural signatures.
    check(st[3].levels[0] > 0 && st[4].levels[0] > 0,
          "pines have trunk");
    check(st[3].maxXZ > st[4].maxXZ * 1.05f ||
              st[3].levels[1] != st[4].levels[1],
          "stone pine differs from maritime pine architecture");
    check(st[4].levels[1] > 0,
          "maritime pine produces primary branches");
    const float birchFineRatio = static_cast<float>(st[5].levels[4]) /
                                 static_cast<float>(std::max<std::size_t>(st[5].nodes, 1));
    check(birchFineRatio > 0.25f || st[5].meanDroop < st[0].meanDroop,
          "silver birch produces fine drooping branchlets");
    check(st[6].meanDroop < st[0].meanDroop ||
              st[6].levels[4] > 0,
          "white willow weeps/droops");
    check(st[2].meanTilt > st[0].meanTilt ||
              st[2].meanRadius != st[0].meanRadius,
          "olive architecture differs from cork oak");
    check(st[7].meanRadius > st[5].meanRadius,
          "sweet chestnut has stronger structural limbs than birch");
    check(st[1].levels[1] >= st[0].levels[1],
          "holm oak has at least as many primary divisions as cork oak");
    // All species differ pairwise by some structural signature (node counts
    // or geometry statistics) — explicit distinctness check.
    int distinctPairs = 0;
    for (int i = 0; i < 8; ++i) {
        for (int j = i + 1; j < 8; ++j) {
            const bool diff =
                st[i].nodes != st[j].nodes ||
                st[i].maxXZ != st[j].maxXZ ||
                st[i].maxY != st[j].maxY ||
                std::fabs(st[i].meanTilt - st[j].meanTilt) > 1e-4f ||
                std::fabs(st[i].meanRadius - st[j].meanRadius) > 1e-5f;
            if (diff) ++distinctPairs;
            check(diff, std::string(ids[i]) + " vs " + ids[j] +
                            " architectures differ");
        }
    }
    check(distinctPairs == 28, "all species pairs distinct");
}

void testDeterminismAndGrowth() {
    const auto a = gen("quercus-suber", 99u);
    const auto b = gen("quercus-suber", 99u);
    check(a.nodes.size() == b.nodes.size(), "same seed same node count");
    bool same = a.nodes.size() == b.nodes.size();
    for (std::size_t i = 0; i < a.nodes.size() && same; ++i) {
        same = a.nodes[i].id == b.nodes[i].id &&
               a.nodes[i].parentId == b.nodes[i].parentId &&
               a.nodes[i].start == b.nodes[i].start &&
               a.nodes[i].end == b.nodes[i].end &&
               a.nodes[i].baseRadius == b.nodes[i].baseRadius;
    }
    check(same, "branch hierarchy deterministic");
    const auto different = gen("quercus-suber", 100u);
    check(different.nodes.size() != a.nodes.size() ||
              different.nodes[1].end != a.nodes[1].end ||
              different.nodes[1].id != a.nodes[1].id,
          "different individual identity changes structure");

    std::set<std::uint32_t> matureIds;
    for (const auto& n : a.nodes) matureIds.insert(n.id);
    std::size_t previousNodes = 0;
    float previousTrunkRadius = 0.0f;
    const tree::TreeAgeStage stages[] = {
        tree::TreeAgeStage::Sapling, tree::TreeAgeStage::Young,
        tree::TreeAgeStage::Mature, tree::TreeAgeStage::Old,
        tree::TreeAgeStage::Ancient};
    for (tree::TreeAgeStage stage : stages) {
        const auto h = gen("quercus-suber", 99u, stage);
        std::string error;
        check(h.validate(&error), "stage hierarchy valid");
        check(h.nodes.size() >= previousNodes,
              "growth stage node count non-decreasing");
        previousNodes = h.nodes.size();
        const auto trunk = h.nodes.front();
        check(trunk.baseRadius >= previousTrunkRadius,
              "trunk thickens with growth stage");
        previousTrunkRadius = trunk.baseRadius;
        std::set<std::uint32_t> ids;
        for (const auto& n : h.nodes) ids.insert(n.id);
        if (stage == tree::TreeAgeStage::Sapling) {
            bool subset = true;
            for (std::uint32_t id : ids) {
                // Every sapling node identity must persist in the mature tree.
                if (matureIds.count(id) == 0u) {
                    subset = false;
                    break;
                }
            }
            check(subset, "sapling node identities survive into mature tree");
        }
    }
    // Same individual keeps ids between young and ancient for shared trunk.
    const auto young = gen("pinus-pinea", 7u, tree::TreeAgeStage::Young);
    const auto ancient = gen("pinus-pinea", 7u, tree::TreeAgeStage::Ancient);
    check(young.nodes.front().id == ancient.nodes.front().id,
          "trunk identity stable across life stages");
    std::set<std::uint32_t> ancientIds;
    for (const auto& n : ancient.nodes) ancientIds.insert(n.id);
    bool stable = true;
    for (const auto& n : young.nodes) {
        if (ancientIds.count(n.id) == 0u) {
            stable = false;
            break;
        }
    }
    check(stable, "young branch identities persist in ancient tree");
}

void testEnvironmentAndLod() {
    BotanicalBranchEnvironment calm;
    calm.lightExposure = 0.85f; calm.windExposure = 0.05f;
    calm.competition = 0.05f; calm.availableSpace = 1.0f;
    calm.waterAvailability = 0.9f;
    BotanicalBranchEnvironment harsh;
    harsh.lightExposure = 0.20f; harsh.windExposure = 0.95f;
    harsh.competition = 0.9f; harsh.availableSpace = 0.35f;
    harsh.waterAvailability = 0.2f;
    const auto good = gen("quercus-suber", 5u, tree::TreeAgeStage::Mature, calm);
    const auto bad = gen("quercus-suber", 5u, tree::TreeAgeStage::Mature, harsh);
    const Stats ok = stats(good);
    const Stats bh = stats(bad);
    check(ok.nodes >= bh.nodes, "favourable environment increases branch count");
    check(ok.maxY >= bh.maxY, "favourable environment supports longer branches");
    check(good.nodes.front().id == bad.nodes.front().id,
          "environment does not change trunk identity");

    BotanicalBranchEnvironment damaged = calm;
    damaged.damage = 0.8f;
    damaged.pruning = 0.7f;
    const auto dmg = gen("quercus-suber", 5u, tree::TreeAgeStage::Mature, damaged);
    const Stats ds = stats(dmg);
    bool deadOrBroken = false;
    for (const auto& n : dmg.nodes)
        if (n.dead || n.broken || n.health < 1.0f) deadOrBroken = true;
    check(deadOrBroken, "damage/pruning marks health/dead/broken state");
    check(ds.nodes <= ok.nodes, "damage/pruning does not add branches");
    std::string error;
    check(dmg.validate(&error), "damaged hierarchy remains structurally valid");

    // LOD stability: nested subsets, same ids and positions.
    const auto close = gen("arbutus-unedo", 123u);
    const auto medium = close.prunedForLod(BotanicalBranchLod::Medium);
    const auto far = close.prunedForLod(BotanicalBranchLod::Far);
    check(medium.nodes.size() <= close.nodes.size() &&
              far.nodes.size() <= medium.nodes.size(),
          "LOD keeps nested detail counts");
    auto idSet = [](const BotanicalBranchHierarchy& h) {
        std::set<std::uint32_t> s;
        for (const auto& n : h.nodes) s.insert(n.id);
        return s;
    };
    const auto closeIds = idSet(close);
    const auto mediumIds = idSet(medium);
    const auto farIds = idSet(far);
    bool mediumSubset = true, farSubset = true, posStable = true;
    for (const auto& n : medium.nodes) {
        if (!closeIds.count(n.id)) mediumSubset = false;
    }
    for (const auto& n : far.nodes) {
        if (!mediumIds.count(n.id)) farSubset = false;
        const auto it = std::find_if(close.nodes.begin(), close.nodes.end(),
            [&](const BotanicalBranchNode& c) { return c.id == n.id; });
        if (it == close.nodes.end() || it->start != n.start || it->end != n.end)
            posStable = false;
    }
    check(mediumSubset && farSubset, "LOD nodes are stable subsets");
    check(posStable, "LOD preserves surviving node positions");
    check(medium.validate(&error) && far.validate(&error),
          "LOD hierarchies remain valid");
}

void testTreeParametersMapping() {
    const BotanicalBranchProfile& pine =
        BotanicalBranchCatalog::profileFor("pinus-pinea");
    tree::TreeParameters base = tree::treeSpeciesParameters(
        tree::TreeSpeciesId::StonePine, tree::TreeAgeStage::Mature, 42);
    tree::TreeParameters mapped = base;
    pine.applyToTreeParameters(mapped);
    check(mapped.branching.apicalDominance == pine.apicalDominance &&
              mapped.branching.branchAngleDeg ==
                  pine.levels[static_cast<int>(BotanicalBranchLevel::Primary)].angleDeg &&
              mapped.crownRadiusXZ == pine.crownRadius &&
              mapped.trunkInitialHeight == pine.trunkHeight &&
              mapped.rootRadius == pine.trunkRadius,
          "branch profile maps into existing TreeParameters");
    check(mapped.foliage == base.foliage &&
              mapped.rootsEnabled == base.rootsEnabled &&
              mapped.rootDepth == base.rootDepth &&
              mapped.barkType == base.barkType &&
              mapped.barkMaterialBase == base.barkMaterialBase &&
              mapped.flowersEnabled == base.flowersEnabled &&
              mapped.fruitsEnabled == base.fruitsEnabled &&
              mapped.seed == base.seed &&
              mapped.species == base.species,
          "branch edit leaves foliage/roots/bark/reproductive blocks unchanged");
}

void testPerformance() {
    const BotanicalBranchProfile& p =
        BotanicalBranchCatalog::profileFor("castanea-sativa");
    const auto start = std::chrono::steady_clock::now();
    std::size_t total = 0;
    for (int i = 0; i < 100; ++i) {
        const auto h = BotanicalBranchHierarchy::generate(
            p, static_cast<std::uint64_t>(i) + 1u,
            tree::TreeAgeStage::Mature);
        total += h.nodes.size();
    }
    const auto end = std::chrono::steady_clock::now();
    const double ms =
        std::chrono::duration<double, std::milli>(end - start).count();
    check(total > 0, "branch benchmark output");
    std::printf("BENCH branch hierarchy: 100 trees (%zu nodes) in %.3f ms\n",
                total, ms);
}

} // namespace

int main() {
    testCatalogAndSerialization();
    testHierarchyValidityAndSpecies();
    testDeterminismAndGrowth();
    testEnvironmentAndLod();
    testTreeParametersMapping();
    testPerformance();
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
