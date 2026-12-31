// CPU contract test for the Tree Lab botanical evolution: expanded species
// library (including Madeira/tropical profiles), five-stage non-scalar age
// progression, trunk/bark/damage, root generation modes, foliage morphology
// and seasons, flowers/fruits, deterministic variation, SDF packing with
// roots/details, validation catalogue and legacy compatibility.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/geometry/Transformation.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "src/core/settings/FoliageLeafType.hpp"
#include "src/core/settings/FoliageSettings.hpp"
#include "src/world/trees/FoliageParameters.hpp"
#include "src/world/trees/FoliageShape.hpp"
#include "src/world/trees/TreeBiomeCatalog.hpp"
#include "src/world/trees/TreeGenerationConfig.hpp"
#include "src/world/trees/TreeGenerator.hpp"
#include "src/world/trees/TreeGeometry.hpp"
#include "src/world/trees/TreeHandler.hpp"
#include "src/world/trees/TreeParameters.hpp"
#include "src/world/trees/TreeParametersValidator.hpp"
#include "src/world/trees/TreePresets.hpp"
#include "src/world/trees/TreeSeason.hpp"
#include "src/world/trees/TreeValidationCatalog.hpp"
#include "src/world/trees/foliage/FoliageSystem.hpp"
#include "src/world/trees/species/TreeSpeciesPresets.hpp"
#include "src/world/trees/species/TreeSpeciesRegistry.hpp"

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

bool finiteVec(const glm::vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

bool near(float a, float b, float eps = 1.0e-4f) {
    return std::fabs(a - b) <= eps;
}

bool validGeneratedTree(const tree::TreeGenerator& g,
                        const tree::TreeGenerator::Stats& stats,
                        const std::string& label) {
    if (g.nodes.empty()) {
        std::fprintf(stderr, "FAIL: %s generated no nodes\n", label.c_str());
        return false;
    }
    if (stats.nodes != static_cast<int>(g.nodes.size())) return false;
    std::vector<int> children(g.nodes.size(), 0);
    bool ok = true;
    for (size_t i = 0; i < g.nodes.size(); ++i) {
        const tree::TreeNode& n = g.nodes[i];
        if (!finiteVec(n.position) || !std::isfinite(n.radius) || n.radius <= 0.0f) {
            std::fprintf(stderr, "FAIL: %s invalid node %zu\n", label.c_str(), i);
            return false;
        }
        if (i == 0) {
            if (n.parent != -1 || n.depth != 0) return false;
        } else {
            if (n.parent < 0 || static_cast<size_t>(n.parent) >= i) return false;
            if (n.depth != g.nodes[static_cast<size_t>(n.parent)].depth + 1)
                return false;
            ++children[static_cast<size_t>(n.parent)];
        }
    }
    for (size_t i = 1; i < g.nodes.size(); ++i) {
        const int p = g.nodes[i].parent;
        const int expected = g.nodes[static_cast<size_t>(p)].branchOrder +
                             (children[static_cast<size_t>(p)] > 1 ? 1 : 0);
        if (g.nodes[i].branchOrder != expected) {
            std::fprintf(stderr, "FAIL: %s branch order invariant at %zu\n",
                         label.c_str(), i);
            ok = false;
            break;
        }
    }
    for (size_t i = 0; i < g.roots.size(); ++i) {
        const tree::RootNode& r = g.roots[i];
        if (!finiteVec(r.position) || !std::isfinite(r.radius) || r.radius <= 0.0f)
            return false;
        if (i == 0) {
            if (r.parent != -1 || r.depth != 0) return false;
        } else if (r.parent < 0 || static_cast<size_t>(r.parent) >= i) {
            return false;
        }
    }
    for (const tree::FoliageCluster& c : g.foliage) {
        if (!finiteVec(c.center) || !finiteVec(c.axisX) ||
            !finiteVec(c.axisY) || !finiteVec(c.axisZ))
            return false;
        if (!std::isfinite(c.halfX) || c.halfX <= 0.0f ||
            !std::isfinite(c.halfY) || c.halfY <= 0.0f ||
            !std::isfinite(c.halfZ) || c.halfZ <= 0.0f)
            return false;
        if (std::fabs(glm::length(c.axisX) - 1.0f) > 2.0e-3f ||
            std::fabs(glm::length(c.axisY) - 1.0f) > 2.0e-3f ||
            std::fabs(glm::length(c.axisZ) - 1.0f) > 2.0e-3f)
            return false;
        if (std::fabs(glm::dot(c.axisX, c.axisY)) > 2.0e-3f ||
            std::fabs(glm::dot(c.axisX, c.axisZ)) > 2.0e-3f ||
            std::fabs(glm::dot(c.axisY, c.axisZ)) > 2.0e-3f)
            return false;
        if (!std::isfinite(c.tint) || c.tint < -1.0e-4f || c.tint > 1.0001f)
            return false;
        if (!finiteVec(c.color)) return false;
    }
    for (const tree::BotanicalFeature& f : g.features) {
        if (!finiteVec(f.center) || !finiteVec(f.axisX) ||
            !finiteVec(f.axisY) || !finiteVec(f.axisZ))
            return false;
        if (!(f.halfX > 0.0f) || !(f.halfY > 0.0f) || !(f.halfZ > 0.0f))
            return false;
        if (!finiteVec(f.color)) return false;
        if (static_cast<int>(f.type) < 0 ||
            static_cast<int>(f.type) >= static_cast<int>(tree::BotanicalFeatureType::Count))
            return false;
    }
    for (const tree::TreeCavity& c : g.cavities) {
        if (!finiteVec(c.center) || !finiteVec(c.radii) ||
            !(c.radii.x > 0.0f) || !(c.radii.y > 0.0f) || !(c.radii.z > 0.0f))
            return false;
        if (c.trunkNode < 0 ||
            static_cast<size_t>(c.trunkNode) >= g.nodes.size())
            return false;
    }
    for (const tree::TreeSegment& d : g.detailSegments) {
        if (!finiteVec(d.start) || !finiteVec(d.end) ||
            !std::isfinite(d.r1) || !std::isfinite(d.r2))
            return false;
    }
    return ok;
}

tree::TreeParameters smallSpecimen(tree::TreeSpeciesId id,
                                   tree::TreeAgeStage stage,
                                   tree::TreeSeason season = tree::TreeSeason::Summer,
                                   int seed = 2026,
                                   float variation = 1.0f) {
    tree::TreeParameters p = tree::treeSpecimenParameters(id, stage, seed,
                                                          season, variation);
    p.attractorCount = std::min(p.attractorCount, 140);
    p.maxIterations = std::min(p.maxIterations, 80);
    p.maxNodes = std::min(p.maxNodes, 180);
    p.foliage.maxClusters = std::min(p.foliage.maxClusters, 45);
    p.maxFeatures = std::min(p.maxFeatures, 10);
    return p;
}

tree::TreeGenerator::Stats generate(const tree::TreeParameters& p,
                                    tree::TreeGenerator& g,
                                    tree::TreeHandler* handler = nullptr) {
    if (handler) {
        handler->params = p;
        handler->generate();
        g = handler->generator;
        return handler->stats;
    }
    g.params = p;
    return g.generate();
}

void testRegistryAndProfiles() {
    check(tree::kTreeSpeciesCount == 30, "registry has 30 species entries");
    check(tree::kBotanicalSpeciesCount == 27,
          "27 distinct botanical species profiles");
    check(static_cast<int>(tree::TreeSpeciesId::CorkOak) == 0 &&
              static_cast<int>(tree::TreeSpeciesId::HolmOak) == 1 &&
              static_cast<int>(tree::TreeSpeciesId::PedunculateOak) == 2 &&
              static_cast<int>(tree::TreeSpeciesId::MaritimePine) == 3 &&
              static_cast<int>(tree::TreeSpeciesId::StonePine) == 4 &&
              static_cast<int>(tree::TreeSpeciesId::Cypress) == 5 &&
              static_cast<int>(tree::TreeSpeciesId::Willow) == 6 &&
              static_cast<int>(tree::TreeSpeciesId::Birch) == 7 &&
              static_cast<int>(tree::TreeSpeciesId::Poplar) == 8 &&
              static_cast<int>(tree::TreeSpeciesId::Olive) == 9 &&
              static_cast<int>(tree::TreeSpeciesId::GenericBroadleaf) == 10 &&
              static_cast<int>(tree::TreeSpeciesId::GenericConifer) == 11 &&
              static_cast<int>(tree::TreeSpeciesId::GenericShrub) == 12,
          "historical species enum values 0..12 preserved");
    check(static_cast<int>(tree::TreeSpeciesId::StrawberryTree) == 13 &&
              static_cast<int>(tree::TreeSpeciesId::Eucalyptus) == 19 &&
              static_cast<int>(tree::TreeSpeciesId::Linden) == 23 &&
              static_cast<int>(tree::TreeSpeciesId::Banana) == 24 &&
              static_cast<int>(tree::TreeSpeciesId::CanaryLaurel) == 25 &&
              static_cast<int>(tree::TreeSpeciesId::MadeiraMahogany) == 26 &&
              static_cast<int>(tree::TreeSpeciesId::MadeiraTil) == 27 &&
              static_cast<int>(tree::TreeSpeciesId::MadeiraHeather) == 28 &&
              static_cast<int>(tree::TreeSpeciesId::MadeiraJuniper) == 29,
          "appended botanical/Madeira species values are stable");
    check(tree::EnglishOak == tree::TreeSpeciesId::PedunculateOak &&
              tree::WhiteWillow == tree::TreeSpeciesId::Willow &&
              tree::SilverBirch == tree::TreeSpeciesId::Birch &&
              tree::BlackPoplar == tree::TreeSpeciesId::Poplar,
          "compatibility aliases resolve to historical ids");

    const char* expectedNames[] = {
        "Cork Oak", "Holm Oak", "English Oak", "Maritime Pine", "Stone Pine",
        "Cypress", "White Willow", "Silver Birch", "Black Poplar", "Olive",
        "Strawberry Tree", "Portuguese Oak", "Chestnut", "Carob", "Almond",
        "Fig", "Eucalyptus", "European Beech", "European Ash",
        "European Sycamore", "European Linden", "Banana Plant",
        "Canary Laurel", "Madeira Mahogany", "Madeira Til",
        "Madeira Heather", "Madeira Juniper"};
    for (const char* name : expectedNames) {
        bool found = false;
        for (size_t i = 0; i < tree::kTreeSpeciesCount; ++i) {
            if (std::string(tree::treeSpeciesName(
                    static_cast<tree::TreeSpeciesId>(i))) == name)
                found = true;
        }
        check(found, std::string("species name present: ") + name);
    }
    const char* expectedLatin[] = {
        "Quercus suber", "Quercus ilex", "Quercus robur", "Pinus pinaster",
        "Pinus pinea", "Cupressus sempervirens", "Salix alba",
        "Betula pendula", "Populus nigra", "Olea europaea", "Arbutus unedo",
        "Quercus faginea", "Castanea sativa", "Ceratonia siliqua",
        "Prunus dulcis", "Ficus carica", "Eucalyptus globulus",
        "Fagus sylvatica", "Fraxinus excelsior", "Acer pseudoplatanus",
        "Tilia europaea", "Musa acuminata", "Laurus novocanariensis",
        "Persea indica", "Ocotea foetens", "Erica arborea",
        "Juniperus cedrus"};
    for (const char* latin : expectedLatin) {
        bool found = false;
        for (size_t i = 0; i < tree::kTreeSpeciesCount; ++i) {
            if (std::string(tree::treeSpeciesLatinName(
                    static_cast<tree::TreeSpeciesId>(i))) == latin)
                found = true;
        }
        check(found, std::string("species latin name present: ") + latin);
    }

    const auto profiles = tree::TreeSpeciesRegistry::profiles();
    check(profiles.size() == tree::kTreeSpeciesCount,
          "registry exposes every profile");
    int botanical = 0;
    for (const tree::TreeSpeciesProfile& p : profiles) {
        const bool generic = p.id == tree::TreeSpeciesId::GenericBroadleaf ||
                             p.id == tree::TreeSpeciesId::GenericConifer ||
                             p.id == tree::TreeSpeciesId::GenericShrub;
        if (!generic) ++botanical;
        check(std::string(tree::treeSpeciesName(p.id))[0] != '?' &&
                  std::string(tree::treeSpeciesLatinName(p.id))[0] != '?',
              "species names exist");
        check(p.ages.size() == tree::kTreeAgeStageCount,
              "five age stages per species");
        check(p.roots.architecture != tree::RootArchitecture::Count &&
                  static_cast<int>(p.bark.type) >= 0 &&
                  static_cast<int>(p.bark.type) < static_cast<int>(tree::BarkType::Count),
              "bark/root profile blocks valid");
        check(p.features.flowersEnabled || p.features.fruitsEnabled,
              "species has flower or fruit phenology");
        check(p.features.matureAgeStage >= 0 &&
                  p.features.matureAgeStage < static_cast<int>(tree::kTreeAgeStageCount),
              "feature maturity stage valid");
        const tree::TreeAgeProfile& sapling = p.ages[0];
        const tree::TreeAgeProfile& ancient = p.ages[4];
        check(ancient.trunkFlareScale > sapling.trunkFlareScale &&
                  ancient.rootExposureScale > sapling.rootExposureScale &&
                  ancient.deadBranchScale > sapling.deadBranchScale &&
                  ancient.brokenBranchScale > sapling.brokenBranchScale &&
                  ancient.hollowScale > sapling.hollowScale &&
                  ancient.cavityScale > sapling.cavityScale,
              "age stages encode non-scalar botanical progression");
    }
    check(botanical == static_cast<int>(tree::kBotanicalSpeciesCount),
          "botanical profile count matches constant");
    check(tree::TreeSpeciesRegistry::contains(tree::TreeSpeciesId::Banana) &&
              tree::TreeSpeciesRegistry::contains(tree::TreeSpeciesId::MadeiraJuniper) &&
              !tree::TreeSpeciesRegistry::contains(tree::TreeSpeciesId::Count),
          "registry contains checks");

    // Distinct architectural signatures, not colour renames.
    const auto signature = [](const tree::TreeSpeciesProfile& p) {
        std::ostringstream s;
        s << static_cast<int>(p.trunk.buttressCount) << "|"
          << static_cast<int>(p.bark.type) << "|"
          << static_cast<int>(p.roots.architecture) << "|"
          << static_cast<int>(p.foliage.shape) << "|"
          << static_cast<int>(p.foliage.architecture) << "|"
          << static_cast<int>(p.foliage.distribution) << "|"
          << (p.botanical.evergreen ? 1 : 0) << "|"
          << static_cast<int>(p.features.flowerType) << "|"
          << static_cast<int>(p.features.fruitType) << "|"
          << static_cast<int>(p.crown.shape) << "|"
          << static_cast<int>(p.trunk.clusteredStems);
        return s.str();
    };
    int distinct = 0;
    for (size_t i = 0; i < profiles.size(); ++i) {
        if (profiles[i].id == tree::TreeSpeciesId::GenericBroadleaf ||
            profiles[i].id == tree::TreeSpeciesId::GenericConifer ||
            profiles[i].id == tree::TreeSpeciesId::GenericShrub)
            continue;
        bool unique = true;
        for (size_t j = 0; j < profiles.size(); ++j) {
            if (i == j) continue;
            if (profiles[j].id == tree::TreeSpeciesId::GenericBroadleaf ||
                profiles[j].id == tree::TreeSpeciesId::GenericConifer ||
                profiles[j].id == tree::TreeSpeciesId::GenericShrub)
                continue;
            if (signature(profiles[i]) == signature(profiles[j])) unique = false;
        }
        if (unique) ++distinct;
    }
    check(distinct >= 20, "at least 20 species have distinct architectural signatures");

    const auto& cork = tree::TreeSpeciesRegistry::profile(tree::TreeSpeciesId::CorkOak);
    check(cork.bark.type == tree::BarkType::Cork && cork.bark.corkThickness > 0.5f,
          "cork oak has thick cork bark profile");
    const auto& olive = tree::TreeSpeciesRegistry::profile(tree::TreeSpeciesId::Olive);
    check(olive.roots.architecture == tree::RootArchitecture::Surface &&
              olive.trunk.twist > 0.3f,
          "olive has twisted trunk and surface roots");
    const auto& euc = tree::TreeSpeciesRegistry::profile(tree::TreeSpeciesId::Eucalyptus);
    check(euc.bark.type == tree::BarkType::Peeling && euc.botanical.evergreen,
          "eucalyptus has peeling evergreen profile");
    const auto& pine = tree::TreeSpeciesRegistry::profile(tree::TreeSpeciesId::MaritimePine);
    check(pine.features.fruitType == tree::BotanicalFeatureType::PineCone &&
              pine.roots.architecture == tree::RootArchitecture::Taproot,
          "maritime pine has cones and taproot architecture");
    const auto& banana = tree::TreeSpeciesRegistry::profile(tree::TreeSpeciesId::Banana);
    check(banana.trunk.clusteredStems > 1 &&
              banana.foliage.shape == tree::FoliageShape::Paddle &&
              banana.foliage.size > 0.08f,
          "banana has clustered pseudostems and large paddle leaves");
    const auto& heather = tree::TreeSpeciesRegistry::profile(tree::TreeSpeciesId::MadeiraHeather);
    check(heather.features.flowerType == tree::BotanicalFeatureType::Blossom &&
              heather.foliage.shape == tree::FoliageShape::Needle,
          "Madeira heather has needle foliage and blossom profile");
    const auto& juniper = tree::TreeSpeciesRegistry::profile(tree::TreeSpeciesId::MadeiraJuniper);
    check(juniper.botanical.evergreen && juniper.features.fruitPersists &&
              juniper.foliage.architecture == tree::FoliageArchitecture::Scale,
          "Madeira juniper has evergreen scale foliage and persistent cones");
    const auto& til = tree::TreeSpeciesRegistry::profile(tree::TreeSpeciesId::MadeiraTil);
    check(til.botanical.evergreen && til.roots.architecture == tree::RootArchitecture::Heart,
          "Madeira til is a heart-rooted laurissilva evergreen");
}

void testAgesAndGeneratedGeometry() {
    // Every botanical species generates a valid tiny tree at Mature, including
    // connected roots and profile-specific foliage.
    for (size_t i = 0; i < tree::kTreeSpeciesCount; ++i) {
        const auto id = static_cast<tree::TreeSpeciesId>(i);
        if (id == tree::TreeSpeciesId::GenericBroadleaf ||
            id == tree::TreeSpeciesId::GenericConifer ||
            id == tree::TreeSpeciesId::GenericShrub)
            continue;
        const tree::TreeParameters p = smallSpecimen(
            id, tree::TreeAgeStage::Mature, tree::TreeSeason::Summer, 2026, 0.8f);
        std::string error;
        check(tree::TreeParametersValidator::validate(p, &error),
              std::string("specimen validates: ") + tree::treeSpeciesName(id) + " " + error);
        tree::TreeGenerator g;
        const auto stats = generate(p, g);
        check(validGeneratedTree(g, stats, tree::treeSpeciesName(id)),
              std::string("species generates valid topology/roots: ") +
                  tree::treeSpeciesName(id));
        check(stats.nodes >= 4 && stats.foliageClusters > 0,
              std::string("species produces branch/foliage geometry: ") +
                  tree::treeSpeciesName(id));
        if (p.rootsEnabled)
            check(stats.rootNodes >= 2 && stats.rootSegments >= 1,
                  std::string("species generates connected roots: ") +
                      tree::treeSpeciesName(id));
    }

    // Five stages change morphology, roots, damage and exportable snapshot
    // parameters (not a uniform scale) for representative species.
    const tree::TreeSpeciesId ageSpecies[] = {
        tree::TreeSpeciesId::CorkOak, tree::TreeSpeciesId::Eucalyptus,
        tree::TreeSpeciesId::Olive, tree::TreeSpeciesId::Willow,
        tree::TreeSpeciesId::Banana, tree::TreeSpeciesId::MadeiraJuniper,
        tree::TreeSpeciesId::MadeiraHeather};
    for (tree::TreeSpeciesId id : ageSpecies) {
        const auto& profile = tree::TreeSpeciesRegistry::profile(id);
        std::array<tree::TreeParameters, tree::kTreeAgeStageCount> params;
        std::array<int, tree::kTreeAgeStageCount> nodes{};
        for (size_t i = 0; i < tree::kTreeAgeStageCount; ++i) {
            params[i] = smallSpecimen(id, static_cast<tree::TreeAgeStage>(i),
                                      tree::TreeSeason::Autumn, 77, 0.9f);
            tree::TreeGenerator g;
            const auto stats = generate(params[i], g);
            check(validGeneratedTree(g, stats,
                    std::string(tree::treeSpeciesName(id)) + " age"),
                  "age stage generates valid tree");
            nodes[i] = stats.nodes;
        }
        check(params[0].crownRadiusXZ < params[2].crownRadiusXZ &&
                  params[2].crownRadiusXZ <= params[4].crownRadiusXZ,
              std::string("age changes crown geometry: ") + tree::treeSpeciesName(id));
        check(params[0].rootRadius < params[2].rootRadius &&
                  params[2].rootRadius < params[4].rootRadius,
              std::string("age changes trunk radius: ") + tree::treeSpeciesName(id));
        check(params[0].trunkBaseFlare < params[4].trunkBaseFlare &&
                  params[0].rootSurfaceExposure <= params[4].rootSurfaceExposure &&
                  params[0].deadBranchFraction <= params[4].deadBranchFraction &&
                  params[0].brokenBranchFraction <= params[4].brokenBranchFraction &&
                  params[0].trunkHollowFraction <= params[4].trunkHollowFraction &&
                  params[0].trunkCavityFraction <= params[4].trunkCavityFraction,
              std::string("age changes trunk/bark/root/damage features: ") +
                  tree::treeSpeciesName(id));
        check(nodes[0] != nodes[2] || nodes[2] != nodes[4],
              std::string("age stages are not uniform geometry scaling: ") +
                  tree::treeSpeciesName(id));
        check(profile.ages[4].foliageAgeShift > profile.ages[0].foliageAgeShift,
              std::string("foliage age shift progresses: ") + tree::treeSpeciesName(id));
    }

    // Ancient specimen damages: deadwood, broken stubs, trunk details and
    // cavities appear with finite, valid records.
    {
        tree::TreeParameters p = smallSpecimen(tree::TreeSpeciesId::Olive,
                                               tree::TreeAgeStage::Ancient,
                                               tree::TreeSeason::Autumn, 5150, 1.0f);
        p.deadBranchFraction = std::max(p.deadBranchFraction, 0.25f);
        p.brokenBranchFraction = std::max(p.brokenBranchFraction, 0.20f);
        p.trunkHollowFraction = std::max(p.trunkHollowFraction, 0.45f);
        p.trunkCavityFraction = std::max(p.trunkCavityFraction, 0.35f);
        tree::TreeHandler handler;
        tree::TreeGenerator g;
        const auto stats = generate(p, g, &handler);
        check(validGeneratedTree(g, stats, "ancient olive damage"),
              "ancient damaged olive valid");
        check(stats.trunkDetailSegments > 0, "trunk buttress/knot detail generated");
        check(stats.cavities > 0, "ancient trunk cavity/hollow records generated");
        check(stats.deadBranches > 0 || stats.brokenBranches > 0,
              "dead or broken branch records generated");
        bool anyBroken = false, anyDead = false;
        for (const tree::TreeNode& n : g.nodes) {
            anyBroken = anyBroken || n.broken;
            anyDead = anyDead || n.dead;
        }
        check(anyBroken && anyDead, "damage flags set on skeleton nodes");
        std::string error;
        check(tree::TreeParametersValidator::validate(p, &error),
              "damaged parameters still validate: " + error);
    }

    // Trunk flare raises base radii over non-flared equivalent.
    {
        tree::TreeParameters plain = smallSpecimen(tree::TreeSpeciesId::CorkOak,
                                                   tree::TreeAgeStage::Mature);
        plain.trunkBaseFlare = 0.0f;
        tree::TreeParameters flared = plain;
        flared.trunkBaseFlare = 1.1f;
        tree::TreeHandler a, b;
        tree::TreeGenerator ga, gb;
        generate(plain, ga, &a);
        generate(flared, gb, &b);
        float baseA = 0.0f, baseB = 0.0f;
        for (size_t i = 0; i < std::min<size_t>(a.generator.nodes.size(), 12); ++i) {
            if (a.generator.nodes[i].position.y < 0.12f)
                baseA = std::max(baseA, a.generator.nodes[i].radius);
            if (b.generator.nodes[i].position.y < 0.12f)
                baseB = std::max(baseB, b.generator.nodes[i].radius);
        }
        check(baseB > baseA * 1.15f, "trunk base flare thickens trunk base");
    }
}

void testRoots() {
    struct Case { tree::TreeSpeciesId id; const char* name; };
    const Case cases[] = {
        {tree::TreeSpeciesId::Olive, "olive surface roots"},
        {tree::TreeSpeciesId::CorkOak, "cork buttress roots"},
        {tree::TreeSpeciesId::MaritimePine, "pine taproot"},
        {tree::TreeSpeciesId::Willow, "willow spreading roots"},
        {tree::TreeSpeciesId::Banana, "banana fibrous roots"}};
    for (const Case& c : cases) {
        tree::TreeParameters both = smallSpecimen(c.id, tree::TreeAgeStage::Mature,
                                                  tree::TreeSeason::Summer, 301);
        both.rootMode = tree::RootMode::Both;
        both.rootPrimaryCount = std::max(4, both.rootPrimaryCount);
        both.rootSurfaceExposure = std::max(both.rootSurfaceExposure, 0.35f);
        both.rootDepth = std::max(both.rootDepth, 0.25f);
        both.rootSpread = std::max(both.rootSpread, 0.4f);
        tree::TreeGenerator g;
        const auto stats = generate(both, g);
        check(validGeneratedTree(g, stats, c.name),
              std::string("root mode both valid: ") + c.name);
        check(stats.rootNodes >= 3 && stats.rootSegments == stats.rootNodes - 1,
              std::string("root segment stats consistent: ") + c.name);
        bool hasExposed = false, hasUnderground = false;
        for (size_t i = 1; i < g.roots.size(); ++i) {
            hasExposed = hasExposed || g.roots[i].exposed;
            hasUnderground = hasUnderground || !g.roots[i].exposed;
        }
        check(hasExposed && hasUnderground,
              std::string("both mode contains exposed and underground roots: ") + c.name);
        tree::TreeGenerator repeat;
        const auto repeatStats = generate(both, repeat);
        check(repeatStats.rootNodes == stats.rootNodes &&
                  repeat.roots.size() == g.roots.size() &&
                  (!g.roots.empty() &&
                   repeat.roots.back().position == g.roots.back().position),
              std::string("root generation deterministic: ") + c.name);

        tree::TreeParameters visible = both;
        visible.rootMode = tree::RootMode::VisibleOnly;
        tree::TreeGenerator gv;
        const auto sv = generate(visible, gv);
        check(validGeneratedTree(gv, sv, "visible roots"),
              std::string("visible-only roots valid: ") + c.name);
        bool visibleOnlyExposed = !gv.roots.empty();
        bool anyVisible = false;
        for (size_t i = 1; i < gv.roots.size(); ++i) {
            visibleOnlyExposed = visibleOnlyExposed && gv.roots[i].exposed;
            anyVisible = anyVisible || gv.roots[i].exposed;
        }
        check(visibleOnlyExposed && anyVisible && sv.rootNodes >= 2,
              std::string("visible-only keeps only exposed roots: ") + c.name);

        tree::TreeParameters under = both;
        under.rootMode = tree::RootMode::UndergroundOnly;
        tree::TreeGenerator gu;
        const auto su = generate(under, gu);
        check(validGeneratedTree(gu, su, "underground roots"),
              std::string("underground-only roots valid: ") + c.name);
        bool allBelow = true;
        for (size_t i = 1; i < gu.roots.size(); ++i) {
            if (gu.roots[i].exposed || gu.roots[i].position.y > 0.05f)
                allBelow = false;
        }
        check(allBelow && su.rootNodes >= 2,
              std::string("underground-only roots stay below ground: ") + c.name);
    }

    // Spread parameter changes lateral root reach and bounds.
    {
        tree::TreeParameters base = smallSpecimen(tree::TreeSpeciesId::Willow,
                                                  tree::TreeAgeStage::Mature,
                                                  tree::TreeSeason::Summer, 9);
        base.rootMode = tree::RootMode::Both;
        base.rootSurfaceExposure = 0.6f;
        tree::TreeParameters wide = base;
        wide.rootSpread = std::min(base.rootSpread * 1.8f, 2.4f);
        tree::TreeGenerator a, b;
        generate(base, a);
        generate(wide, b);
        auto extentXZ = [](const std::vector<tree::RootNode>& roots) {
            float r = 0.0f;
            for (const auto& n : roots)
                r = std::max(r, std::sqrt(n.position.x * n.position.x +
                                          n.position.z * n.position.z));
            return r;
        };
        check(extentXZ(b.roots) > extentXZ(a.roots) * 1.15f,
              "root spread increases lateral root extent");
    }

    // Handler exposes roots/details/branches consistently and packs all of
    // them into one conservative SDF union.
    {
        tree::TreeParameters p = smallSpecimen(tree::TreeSpeciesId::Olive,
                                               tree::TreeAgeStage::Old,
                                               tree::TreeSeason::Autumn, 880);
        tree::TreeHandler handler;
        tree::TreeGenerator g;
        generate(p, g, &handler);
        const auto roots = handler.rootSegments();
        check(roots.size() == static_cast<size_t>(handler.stats.rootSegments),
              "handler rootSegments matches stats");
        check(!roots.empty(), "handler exposes root segments");
        const auto branches = handler.segments();
        const auto geometry = handler.buildGeometry(
            Transformation(glm::vec3(2.0f), glm::vec3(0.0f), 0.0f, 0.0f, 0.0f));
        size_t expected = 0;
        for (const auto& s : branches)
            if (glm::dot(s.end - s.start, s.end - s.start) > 1e-10f) ++expected;
        for (const auto& s : roots)
            if (glm::dot(s.end - s.start, s.end - s.start) > 1e-10f) ++expected;
        for (const auto& s : handler.generator.detailSegments)
            if (glm::dot(s.end - s.start, s.end - s.start) > 1e-10f) ++expected;
        check(geometry.shapeCount() == expected,
              "TreeGeometry packs branch, root and trunk detail capsules");
        const BoundingBox& bounds = geometry.bounds();
        check(std::isfinite(bounds.getMinY()) && bounds.getMinY() < -0.1f,
              "geometry bounds include underground roots");
        check(std::isfinite(bounds.getMaxY()) && bounds.getMaxY() > 0.5f &&
                  bounds.getMaxX() > bounds.getMinX() &&
                  bounds.getMaxZ() > bounds.getMinZ(),
              "geometry bounds finite and non-degenerate");
        bool containsRoots = true;
        for (const auto& s : roots) {
            const glm::vec3 lo = glm::min(s.start, s.end) -
                glm::vec3(std::max(s.r1, s.r2));
            const glm::vec3 hi = glm::max(s.start, s.end) +
                glm::vec3(std::max(s.r1, s.r2));
            const glm::vec3 wlo = glm::vec3(2.0f, 0.0f, 0.0f) + lo * 0.05f;
            const glm::vec3 whi = glm::vec3(2.0f, 0.0f, 0.0f) + hi * 0.05f;
            // Use a larger explicit model scale below for exact containment.
            (void)wlo; (void)whi;
            if (!finiteVec(s.start) || !finiteVec(s.end)) containsRoots = false;
        }
        check(containsRoots, "root segments finite");
        const Transformation model(glm::vec3(5.0f), glm::vec3(0.0f), 0.0f, 0.0f, 0.0f);
        const auto scaled = handler.buildGeometry(model);
        const BoundingBox& sb = scaled.bounds();
        for (const auto& s : roots) {
            const float r = std::max(s.r1, s.r2) * 5.0f;
            for (const glm::vec3& p : {s.start, s.end}) {
                const glm::vec3 w = p * 5.0f;
                check(w.x - r >= sb.getMinX() - 1e-2f &&
                          w.x + r <= sb.getMaxX() + 1e-2f &&
                          w.y - r >= sb.getMinY() - 1e-2f &&
                          w.y + r <= sb.getMaxY() + 1e-2f &&
                          w.z - r >= sb.getMinZ() - 1e-2f &&
                          w.z + r <= sb.getMaxZ() + 1e-2f,
                      "scaled geometry bounds enclose root capsule extents");
            }
        }
    }
}

void seasonStats(const tree::TreeSpeciesId id, tree::TreeSeason season,
                 tree::TreeGenerator& g, tree::TreeGenerator::Stats& stats) {
    tree::TreeParameters p = smallSpecimen(id, tree::TreeAgeStage::Mature,
                                           season, 404, 0.8f);
    p.foliage.maxClusters = 90;
    stats = generate(p, g);
}

void testFoliageSeasonsAndFeatures() {
    // Shape extensions and names.
    for (tree::FoliageShape shape : {tree::FoliageShape::Compound,
                                     tree::FoliageShape::Serrated,
                                     tree::FoliageShape::Palmate,
                                     tree::FoliageShape::Cordate,
                                     tree::FoliageShape::Paddle}) {
        check(std::string(tree::foliageShapeName(shape))[0] != '?',
              "new foliage shape has display name");
    }
    check(static_cast<int>(tree::FoliageShape::Paddle) >=
              static_cast<int>(tree::FoliageShape::Needle) &&
              static_cast<int>(tree::FoliageShape::Count) == 10,
          "foliage shape enum extended compatibly");
    {
        tree::FoliageParameters f = tree::treeSpeciesParameters(
            tree::TreeSpeciesId::Banana, tree::TreeAgeStage::Mature).foliage;
        check(f.shape == tree::FoliageShape::Paddle &&
                  f.marginSerration >= 0.0f &&
                  f.leafCurvature >= 0.0f &&
                  f.innerDensity > 0.0f &&
                  f.sunColor != glm::vec3(0.0f),
              "banana foliage morphology fields populated");
        tree::FoliageParameters date = tree::treeSpeciesParameters(
            tree::TreeSpeciesId::CanaryLaurel, tree::TreeAgeStage::Mature).foliage;
        check(date.evergreen, "laurissilva foliage evergreen");
        tree::FoliageParameters ash = tree::treeSpeciesParameters(
            tree::TreeSpeciesId::Ash, tree::TreeAgeStage::Mature).foliage;
        check(ash.architecture == tree::FoliageArchitecture::Compound &&
                  ash.shape == tree::FoliageShape::Compound &&
                  ash.compoundLeaflets > 1,
              "ash has compound leaf profile");
    }

    // Seasonal foliage: evergreen retention, deciduous winter loss, autumn
    // colour shift and spring flush.
    {
        tree::TreeGenerator spring, summer, autumn, winter;
        tree::TreeGenerator::Stats ss, su, sa, sw;
        seasonStats(tree::TreeSpeciesId::HolmOak, tree::TreeSeason::Spring,
                    spring, ss);
        seasonStats(tree::TreeSpeciesId::HolmOak, tree::TreeSeason::Summer,
                    summer, su);
        seasonStats(tree::TreeSpeciesId::HolmOak, tree::TreeSeason::Autumn,
                    autumn, sa);
        seasonStats(tree::TreeSpeciesId::HolmOak, tree::TreeSeason::Winter,
                    winter, sw);
        check(ss.foliageClusters > 0 && su.foliageClusters > 0 &&
                  sw.foliageClusters > 0,
              "evergreen keeps foliage in every season");
        check(ss.foliageClusters <= su.foliageClusters + 2,
              "spring density scale reduces/limits flush");

        tree::TreeGenerator dSpring, dSummer, dAutumn, dWinter;
        tree::TreeGenerator::Stats ds, du, da, dw;
        seasonStats(tree::TreeSpeciesId::Willow, tree::TreeSeason::Spring,
                    dSpring, ds);
        seasonStats(tree::TreeSpeciesId::Willow, tree::TreeSeason::Summer,
                    dSummer, du);
        seasonStats(tree::TreeSpeciesId::Willow, tree::TreeSeason::Autumn,
                    dAutumn, da);
        seasonStats(tree::TreeSpeciesId::Willow, tree::TreeSeason::Winter,
                    dWinter, dw);
        check(du.foliageClusters > 0 && dw.foliageClusters == 0,
              "deciduous willow loses foliage in winter");
        check(ds.foliageClusters > 0 && da.foliageClusters > 0,
              "deciduous willow has spring/autumn foliage");
        glm::vec3 summerAvg(0.0f), autumnAvg(0.0f);
        for (const auto& c : dSummer.foliage) summerAvg += c.color;
        for (const auto& c : dAutumn.foliage) autumnAvg += c.color;
        if (!dSummer.foliage.empty()) summerAvg /= static_cast<float>(dSummer.foliage.size());
        if (!dAutumn.foliage.empty()) autumnAvg /= static_cast<float>(dAutumn.foliage.size());
        check(glm::length(autumnAvg - summerAvg) > 0.02f,
              "autumn palette differs from summer palette");
        bool autumnTint = false;
        for (const auto& c : dAutumn.foliage)
            autumnTint = autumnTint || glm::length(
                c.color - glm::mix(dAutumn.params.foliage.primaryColor,
                                   dAutumn.params.foliage.secondaryColor,
                                   c.tint)) > 0.01f;
        check(autumnTint, "autumn cluster colours carry seasonal tone");
        bool winterNoLeaves = dWinter.foliage.empty();
        check(winterNoLeaves, "winter deciduous clusters empty");

        tree::TreeGenerator::Stats bs, bu, ba, bw;
        tree::TreeGenerator bSpring, bSummer, bAutumn, bWinter;
        seasonStats(tree::TreeSpeciesId::Beech, tree::TreeSeason::Spring, bSpring, bs);
        seasonStats(tree::TreeSpeciesId::Beech, tree::TreeSeason::Summer, bSummer, bu);
        seasonStats(tree::TreeSpeciesId::Beech, tree::TreeSeason::Autumn, bAutumn, ba);
        seasonStats(tree::TreeSpeciesId::Beech, tree::TreeSeason::Winter, bWinter, bw);
        check(bu.foliageClusters > 0 && bw.foliageClusters == 0 &&
                  ba.foliageClusters > 0,
              "beech seasonal leaf cycle");
    }

    // Flowers/fruits by season, maturity and persistence.
    {
        tree::TreeGenerator gSpring, gSummer, gAutumn, gWinter;
        tree::TreeGenerator::Stats sSpring, sSummer, sAutumn, sWinter;
        seasonStats(tree::TreeSpeciesId::Almond, tree::TreeSeason::Spring, gSpring, sSpring);
        seasonStats(tree::TreeSpeciesId::Almond, tree::TreeSeason::Summer, gSummer, sSummer);
        seasonStats(tree::TreeSpeciesId::Almond, tree::TreeSeason::Autumn, gAutumn, sAutumn);
        seasonStats(tree::TreeSpeciesId::Almond, tree::TreeSeason::Winter, gWinter, sWinter);
        check(sSpring.features > 0, "almond flowers in spring");
        bool springFlowers = !gSpring.features.empty();
        for (const auto& f : gSpring.features)
            springFlowers = springFlowers && f.isFlower &&
                            f.type == tree::BotanicalFeatureType::Blossom;
        check(springFlowers, "spring almond features are blossoms");
        check(sAutumn.features > 0, "almond fruits in autumn");
        bool autumnFruits = !gAutumn.features.empty();
        for (const auto& f : gAutumn.features)
            autumnFruits = autumnFruits && !f.isFlower &&
                           f.type == tree::BotanicalFeatureType::Almond && f.mature;
        check(autumnFruits, "autumn almond features are mature fruits");
        bool summerFruitDevelopment = !gSummer.features.empty();
        if (summerFruitDevelopment) {
            for (const auto& f : gSummer.features)
                summerFruitDevelopment = summerFruitDevelopment && !f.mature;
        }
        check(summerFruitDevelopment, "summer fruit development is immature");
        check(sWinter.features == 0, "almond has no winter features (non-persistent)");

        tree::TreeGenerator pineWinter, pineAutumn;
        tree::TreeGenerator::Stats pW, pA;
        seasonStats(tree::TreeSpeciesId::MaritimePine, tree::TreeSeason::Winter,
                    pineWinter, pW);
        seasonStats(tree::TreeSpeciesId::MaritimePine, tree::TreeSeason::Autumn,
                    pineAutumn, pA);
        check(pA.features > 0 && pW.features > 0,
              "pine cones persist through autumn and winter");
        bool cones = !pineWinter.features.empty();
        for (const auto& f : pineWinter.features)
            cones = cones && f.type == tree::BotanicalFeatureType::PineCone;
        check(cones, "persistent pine features are cones");

        tree::TreeParameters sapling = smallSpecimen(tree::TreeSpeciesId::Almond,
                                                     tree::TreeAgeStage::Sapling,
                                                     tree::TreeSeason::Spring);
        tree::TreeGenerator saplingGen;
        const auto saplingStats = generate(sapling, saplingGen);
        check(saplingStats.features == 0, "saplings do not flower or fruit");
    }

    // Foliage cards remain compatible with the 80-byte instance ABI.
    {
        tree::TreeParameters p = smallSpecimen(tree::TreeSpeciesId::Banana,
                                               tree::TreeAgeStage::Mature,
                                               tree::TreeSeason::Summer, 12);
        tree::TreeHandler handler;
        tree::TreeGenerator g;
        generate(p, g, &handler);
        foliage::FoliageSettings settings;
        settings.cardsPerCluster = 4;
        const auto cards = foliage::FoliageSystem::buildTemplate(
            handler, foliage::TreeFamily::CorkOak, settings, 5u);
        check(cards && !cards->empty(), "banana foliage builds card template");
        bool valid = cards && !cards->empty();
        if (valid) {
            for (const auto& card : *cards) {
                valid = valid && finiteVec(card.center) &&
                        std::isfinite(card.size) && card.size > 0.0f &&
                        std::isfinite(card.atlasCell) &&
                        foliage::isValidLeafType(
                            foliage::cardCellFromPacked(
                                static_cast<int>(card.atlasCell)));
            }
        }
        check(valid, "botanical foliage cards valid");
    }
}

void testVariationAndValidation() {
    // Same seed exact reproduction and different seeds change multiple natural
    // variation axes.
    for (tree::TreeSpeciesId id : {tree::TreeSpeciesId::CorkOak,
                                   tree::TreeSpeciesId::Olive,
                                   tree::TreeSpeciesId::Banana,
                                   tree::TreeSpeciesId::MadeiraJuniper}) {
        const tree::TreeParameters a = tree::treeSpecimenParameters(
            id, tree::TreeAgeStage::Old, 1234, tree::TreeSeason::Autumn, 1.0f);
        const tree::TreeParameters b = tree::treeSpecimenParameters(
            id, tree::TreeAgeStage::Old, 1234, tree::TreeSeason::Autumn, 1.0f);
        const tree::TreeParameters c = tree::treeSpecimenParameters(
            id, tree::TreeAgeStage::Old, 5678, tree::TreeSeason::Autumn, 1.0f);
        check(a == b, "identical specimen seed reproduces snapshot exactly");
        check(!(a == c),
              std::string("different specimen seed changes snapshot: ") +
                  tree::treeSpeciesName(id));
        check(a.seed == 1234 && near(a.variationIntensity, 1.0f),
              "specimen metadata carries seed/intensity");
        const tree::TreeParameters calm = tree::treeSpecimenParameters(
            id, tree::TreeAgeStage::Old, 1234, tree::TreeSeason::Autumn, 0.0f);
        check(calm.variationIntensity == 0.0f &&
                  (calm != a || calm.seed == a.seed),
              "variation intensity is represented in snapshot");
        bool differs = false;
        for (int axis = 0; axis < 8 && !differs; ++axis) {
            switch (axis) {
                case 0: differs = std::fabs(a.trunkCurvature - c.trunkCurvature) > 1e-5f; break;
                case 1: differs = std::fabs(a.rootRadius - c.rootRadius) > 1e-5f; break;
                case 2: differs = a.branching.branchAngleDeg != c.branching.branchAngleDeg; break;
                case 3: differs = a.crownRadiusXZ != c.crownRadiusXZ ||
                                  a.crownRadiusY != c.crownRadiusY; break;
                case 4: differs = a.crownAsymmetry != c.crownAsymmetry; break;
                case 5: differs = a.foliage.density != c.foliage.density ||
                                  a.foliage.size != c.foliage.size; break;
                case 6: differs = a.barkFissureDepth != c.barkFissureDepth ||
                                  a.barkRoughness != c.barkRoughness; break;
                case 7: differs = a.rootSpread != c.rootSpread ||
                                  a.rootDepth != c.rootDepth; break;
                default: break;
            }
        }
        check(differs, "seed variation changes trunk/branch/crown/foliage/bark/root data");
        const tree::TreeParameters spring = tree::treeSpecimenParameters(
            id, tree::TreeAgeStage::Old, 1234, tree::TreeSeason::Spring, 1.0f);
        check(spring.season == tree::TreeSeason::Spring &&
                  spring != a,
              "season is part of specimen snapshot");
    }
    // Across many seeds, variation changes all required botanical axes for
    // at least one representative species.
    {
        const auto p0 = tree::treeSpecimenParameters(tree::TreeSpeciesId::CorkOak,
                                                     tree::TreeAgeStage::Ancient,
                                                     11, tree::TreeSeason::Summer, 1.0f);
        bool diffCurv = false, diffThickness = false, diffCrown = false,
             diffAsym = false, diffBranch = false, diffFoliage = false,
             diffBark = false, diffRoots = false, diffDamage = false;
        for (int s = 12; s < 40; ++s) {
            const auto p = tree::treeSpecimenParameters(tree::TreeSpeciesId::CorkOak,
                                                        tree::TreeAgeStage::Ancient,
                                                        s, tree::TreeSeason::Summer, 1.0f);
            diffCurv |= p.trunkCurvature != p0.trunkCurvature;
            diffThickness |= p.rootRadius != p0.rootRadius;
            diffCrown |= p.crownRadiusXZ != p0.crownRadiusXZ ||
                         p.crownRadiusY != p0.crownRadiusY;
            diffAsym |= p.crownAsymmetry != p0.crownAsymmetry;
            diffBranch |= p.branching.branchAngleDeg != p0.branching.branchAngleDeg ||
                          p.branching.branchCurvature != p0.branching.branchCurvature;
            diffFoliage |= p.foliage.size != p0.foliage.size ||
                           p.foliage.density != p0.foliage.density;
            diffBark |= p.barkRoughness != p0.barkRoughness ||
                        p.barkFissureDepth != p0.barkFissureDepth;
            diffRoots |= p.rootSpread != p0.rootSpread ||
                         p.rootDepth != p0.rootDepth;
            diffDamage |= p.deadBranchFraction != p0.deadBranchFraction ||
                          p.trunkCavityFraction != p0.trunkCavityFraction;
        }
        check(diffCurv && diffThickness && diffCrown && diffAsym &&
                  diffBranch && diffFoliage && diffBark && diffRoots && diffDamage,
              "natural variation covers trunk/crown/asymmetry/branch/foliage/bark/roots/damage");
    }

    // Validation rejects implausible parameters and sanitize clamps authoring
    // controls while preserving finite geometry.
    {
        tree::TreeParameters p = tree::treeSpeciesParameters(
            tree::TreeSpeciesId::CorkOak, tree::TreeAgeStage::Mature);
        std::string error;
        check(tree::TreeParametersValidator::validate(p, &error),
              "valid profile passes validation: " + error);
        tree::TreeParameters bad = p;
        bad.rootRadius = -1.0f;
        check(!tree::TreeParametersValidator::validate(bad, &error) &&
                  !error.empty(),
              "negative radius rejected");
        bad = p;
        bad.branching.branchAngleDeg = 200.0f;
        check(!tree::TreeParametersValidator::validate(bad, &error),
              "implausible branch angle rejected");
        bad = p;
        bad.rootPrimaryCount = 99;
        check(!tree::TreeParametersValidator::validate(bad, &error),
              "implausible root count rejected");
        bad = p;
        bad.barkMaterialBase = 999;
        check(!tree::TreeParametersValidator::validate(bad, &error),
              "invalid bark material base rejected");
        bad = p;
        bad.branching.branchAngleDeg = 200.0f;
        bad.rootSpread = 99.0f;
        check(tree::TreeParametersValidator::sanitize(bad, &error) &&
                  bad.branching.branchAngleDeg <= 88.0f &&
                  bad.rootSpread <= 3.0f,
              "sanitize clamps authoring ranges into valid bounds");
    }

    // Validation catalogue covers all species x five stages and seven cameras.
    {
        std::string error;
        check(tree::TreeValidationCatalog::validate(&error),
              "validation catalogue validates: " + error);
        const auto entries = tree::TreeValidationCatalog::entries();
        check(entries.size() == tree::kTreeSpeciesCount * tree::kTreeAgeStageCount,
              "validation catalogue has species x five stages");
        const auto cameras = tree::TreeValidationCatalog::cameras();
        check(cameras.size() == 7, "validation catalogue has seven camera presets");
        bool hasFront = false, hasSide = false, hasThree = false,
             hasTrunk = false, hasFoliage = false, hasRoot = false,
             hasSilhouette = false;
        for (const auto& c : cameras) {
            hasFront |= c.kind == tree::TreeValidationCameraKind::Front;
            hasSide |= c.kind == tree::TreeValidationCameraKind::Side;
            hasThree |= c.kind == tree::TreeValidationCameraKind::ThreeQuarter;
            hasTrunk |= c.kind == tree::TreeValidationCameraKind::TrunkCloseup;
            hasFoliage |= c.kind == tree::TreeValidationCameraKind::FoliageCloseup;
            hasRoot |= c.kind == tree::TreeValidationCameraKind::RootCloseup;
            hasSilhouette |= c.kind == tree::TreeValidationCameraKind::CrownSilhouette;
            check(c.name && *c.name && c.distanceScale > 0.0f &&
                      c.fovDeg > 1.0f && c.targetHeightFraction >= 0.0f,
                  "validation camera parameters valid");
        }
        check(hasFront && hasSide && hasThree && hasTrunk && hasFoliage &&
                  hasRoot && hasSilhouette,
              "all required validation views present");
        bool banana = false, mahogany = false, juniper = false;
        bool everySpeciesFive = true;
        for (size_t i = 0; i < tree::kTreeSpeciesCount; ++i) {
            int count = 0;
            for (const auto& e : entries) {
                if (static_cast<size_t>(e.species) == i) ++count;
                if (e.species == tree::TreeSpeciesId::Banana &&
                    e.ageStage == tree::TreeAgeStage::Mature)
                    banana = !e.treePath.empty() && e.worldHeight > 0.0f;
                if (e.species == tree::TreeSpeciesId::MadeiraMahogany &&
                    e.ageStage == tree::TreeAgeStage::Ancient)
                    mahogany = !e.treeType.empty();
                if (e.species == tree::TreeSpeciesId::MadeiraJuniper &&
                    e.ageStage == tree::TreeAgeStage::Young)
                    juniper = !e.modelPath.empty();
            }
            everySpeciesFive = everySpeciesFive && count == 5;
        }
        check(everySpeciesFive, "every species has five catalogue entries");
        check(banana && mahogany && juniper,
              "Madeira/tropical species are in validation catalogue");
        const std::string json = tree::TreeValidationCatalog::describeJson();
        geojson::Value parsed;
        std::string parseError;
        check(geojson::parse(json, parsed, parseError),
              "validation catalogue JSON parses: " + parseError);
        check(json.find("vulkan-tree-validation-catalogue") != std::string::npos &&
                  json.find("banana-plant") != std::string::npos &&
                  json.find("closeup-root") != std::string::npos,
              "validation catalogue JSON contains format/species/cameras");
        const std::filesystem::path temp =
            std::filesystem::temp_directory_path() / "tree_botanical_validation.json";
        check(tree::TreeValidationCatalog::writeManifest(temp.string(), &error),
              "validation manifest writes: " + error);
        {
            std::ifstream in(temp);
            std::stringstream buffer;
            buffer << in.rdbuf();
            check(buffer.str().find("\"entryCount\"") != std::string::npos,
                  "validation manifest file written");
        }
        std::error_code ec;
        std::filesystem::remove(temp, ec);
    }
}

void testLegacyCompatibility() {
    // Legacy presets remain authored and deterministic.
    for (tree::TreePreset preset : {tree::TreePreset::Generic,
                                    tree::TreePreset::Paper3a,
                                    tree::TreePreset::Paper6b,
                                    tree::TreePreset::CorkYoung,
                                    tree::TreePreset::CorkMiddleAged,
                                    tree::TreePreset::CorkOld}) {
        tree::TreeParameters p = tree::treePresetParameters(preset);
        check(!p.rootsEnabled && p.trunkClusteredStems == 1 &&
                  p.flowersEnabled == false && p.fruitsEnabled == false,
              std::string("legacy preset keeps botanical passes neutral: ") +
                  tree::treePresetName(preset));
        tree::TreeGenerator g;
        p.attractorCount = std::min(p.attractorCount, 140);
        p.maxIterations = std::min(p.maxIterations, 80);
        p.maxNodes = 140;
        const auto stats = generate(p, g);
        check(validGeneratedTree(g, stats, tree::treePresetName(preset)),
              "legacy preset still generates valid topology");
        check(stats.rootNodes == 0 && stats.trunkDetailSegments == 0,
              "legacy preset emits branch-only geometry");
    }
    const auto young = tree::treePresetParameters(tree::TreePreset::CorkYoung);
    const auto old = tree::treePresetParameters(tree::TreePreset::CorkOld);
    check(young.species == tree::TreeSpeciesId::CorkOak &&
              old.species == tree::TreeSpeciesId::CorkOak &&
              young.ageStage == tree::TreeAgeStage::Young &&
              old.ageStage == tree::TreeAgeStage::Old &&
              young.crownRadiusXZ < old.crownRadiusXZ,
          "legacy Cork preset identities/metadata preserved");

    // Nine biome asset identities/heights/forest leaf scales preserved.
    bool ordered = true, leafScales = true, identities = true;
    for (size_t g = 0; g < treebiome::kGenerations; ++g) {
        ordered = ordered &&
            treebiome::worldHeight(treebiome::Family::Eucalyptus, g) >
                treebiome::worldHeight(treebiome::Family::Cork, g) &&
            treebiome::worldHeight(treebiome::Family::Cork, g) >
                treebiome::worldHeight(treebiome::Family::Pine, g);
        for (size_t f = 0; f < treebiome::kFamilyCount; ++f) {
            const auto family = static_cast<treebiome::Family>(f);
            const float height = treebiome::worldHeight(family, g);
            const float leaf = treebiome::forestMeshMinSize(family, g);
            const tree::TreeParameters params = treebiome::parameters(family, g);
            const float expected = std::clamp(height * 0.05f, 0.35f, 1.70f);
            leafScales = leafScales && near(leaf, expected, 1e-5f) &&
                         near(params.meshMinSize, leaf, 1e-5f);
            const std::string type = treebiome::treeTypeName(family, g);
            identities = identities && !type.empty() &&
                         type.find('-') != std::string::npos;
        }
    }
    check(std::string(treebiome::treeTypeName(treebiome::Family::Cork, 0)) == "cork-oak-young" &&
              std::string(treebiome::treeTypeName(treebiome::Family::Cork, 1)) == "cork-oak-middle-aged" &&
              std::string(treebiome::treeTypeName(treebiome::Family::Cork, 2)) == "cork-oak-old" &&
              std::string(treebiome::treeTypeName(treebiome::Family::Eucalyptus, 1)) == "eucalyptus-mature" &&
              std::string(treebiome::treeTypeName(treebiome::Family::Pine, 2)) == "pine-old",
          "nine canonical biome asset identities preserved");
    check(ordered && leafScales && identities,
          "biome heights, ordering and forest leaf scales preserved");
    const auto euc = treebiome::parameters(treebiome::Family::Eucalyptus, 1);
    const auto pine = treebiome::parameters(treebiome::Family::Pine, 1);
    const auto cork = treebiome::parameters(treebiome::Family::Cork, 1);
    check(euc.species == tree::TreeSpeciesId::Eucalyptus &&
              pine.species == tree::TreeSpeciesId::MaritimePine &&
              cork.species == tree::TreeSpeciesId::CorkOak,
          "canonical biome units now use botanical species profiles");

    // Stable generation config hash distinguishes new botanical axes.
    tree::TreeParameters base = tree::treeSpeciesParameters(
        tree::TreeSpeciesId::CorkOak, tree::TreeAgeStage::Mature, 42);
    const auto baseHash = tree::treeGenerationConfig(base).hash;
    auto changed = [&](auto mutate) {
        auto q = base;
        mutate(q);
        return tree::treeGenerationConfig(q).hash != baseHash;
    };
    check(changed([](tree::TreeParameters& q) { q.season = tree::TreeSeason::Winter; }),
          "hash includes season");
    check(changed([](tree::TreeParameters& q) { q.rootsEnabled = false; }),
          "hash includes roots");
    check(changed([](tree::TreeParameters& q) { q.rootArchitecture = tree::RootArchitecture::Taproot; }),
          "hash includes root architecture");
    check(changed([](tree::TreeParameters& q) { q.barkType = tree::BarkType::Smooth; }),
          "hash includes bark type");
    check(changed([](tree::TreeParameters& q) { q.foliage.shape = tree::FoliageShape::Paddle; }),
          "hash includes foliate shape");
    check(changed([](tree::TreeParameters& q) { q.flowerType = tree::BotanicalFeatureType::Acorn; }),
          "hash includes feature type");
    check(changed([](tree::TreeParameters& q) { q.species = tree::TreeSpeciesId::MadeiraJuniper; }),
          "hash includes new Madeira species");
    tree::TreeParameters barkOnly = base;
    barkOnly.barkType = tree::BarkType::Smooth;
    check(!barkOnly.materials.empty() &&
              tree::treeGeometryConfig(barkOnly).hash ==
                  tree::treeGeometryConfig(base).hash &&
              tree::treeMaterialConfig(barkOnly).hash !=
                  tree::treeMaterialConfig(base).hash &&
              barkOnly.sameGeometry(base) && !barkOnly.sameMaterial(base),
          "library geometry/material hashes split material-only edits");
}

} // namespace

int main() {
    testRegistryAndProfiles();
    testAgesAndGeneratedGeometry();
    testRoots();
    testFoliageSeasonsAndFeatures();
    testVariationAndValidation();
    testLegacyCompatibility();
    if (g_failures == 0) {
        std::printf("tree_botanical_library_test: %d checks, 0 failures\n", g_checks);
        return 0;
    }
    std::fprintf(stderr, "FAILED: %d/%d checks failed\n", g_failures, g_checks);
    return 1;
}
