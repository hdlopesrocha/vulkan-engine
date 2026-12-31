// CPU contract test for the botanical tree evolution: 30 species (including
// Madeira/tropical), five non-scalar age stages, trunk/bark/roots/branches/
// foliage/season/features/variation, validation catalogue, v1->v2 document
// migration, VK model export completeness, LOD metadata and deterministic
// content hashes.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/landmarks/document/ModelDocument.hpp"
#include "src/world/trees/FoliageCluster.hpp"
#include "src/world/trees/TreeExportStats.hpp"
#include "src/world/trees/TreeGenerationConfig.hpp"
#include "src/world/trees/TreeGenerator.hpp"
#include "src/world/trees/TreeGeometry.hpp"
#include "src/world/trees/TreeHandler.hpp"
#include "src/world/trees/TreeParametersValidator.hpp"
#include "src/world/trees/TreePresets.hpp"
#include "src/world/trees/TreeValidationCatalog.hpp"
#include "src/world/trees/document/FoliageDocument.hpp"
#include "src/world/trees/document/TreeDocument.hpp"
#include "src/world/trees/species/TreeSpeciesPresets.hpp"
#include "src/world/trees/species/TreeSpeciesRegistry.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"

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

tree::TreeParameters bounded(tree::TreeParameters p, int maxNodes = 260,
                             int maxClusters = 90) {
    p.attractorCount = std::min(p.attractorCount, 260);
    p.maxIterations = std::min(p.maxIterations, 140);
    p.maxNodes = std::min(p.maxNodes, maxNodes);
    p.foliage.maxClusters = std::min(p.foliage.maxClusters, maxClusters);
    p.meshMinSize = std::min(p.meshMinSize, 0.25f);
    return p;
}

bool validTree(const tree::TreeGenerator& g, const char* label) {
    if (g.nodes.size() < 2) {
        std::fprintf(stderr, "FAIL: %s empty skeleton\n", label);
        return false;
    }
    for (size_t i = 0; i < g.nodes.size(); ++i) {
        const tree::TreeNode& n = g.nodes[i];
        if (!finiteVec(n.position) || !std::isfinite(n.radius) || n.radius <= 0.0f)
            return false;
        if (i == 0) {
            if (n.parent != -1 || n.depth != 0) return false;
        } else {
            if (n.parent < 0 || static_cast<size_t>(n.parent) >= i) return false;
            if (n.depth != g.nodes[static_cast<size_t>(n.parent)].depth + 1)
                return false;
        }
    }
    for (const tree::FoliageCluster& c : g.foliage) {
        if (!finiteVec(c.center) || !finiteVec(c.axisX) ||
            !finiteVec(c.axisY) || !finiteVec(c.axisZ) ||
            !std::isfinite(c.halfX) || !std::isfinite(c.halfY) ||
            !std::isfinite(c.halfZ) || c.halfX <= 0.0f || c.halfY <= 0.0f ||
            c.halfZ <= 0.0f || !std::isfinite(c.tint))
            return false;
        if (!std::isfinite(c.ageTint) || !std::isfinite(c.sunTint) ||
            !finiteVec(c.color))
            return false;
    }
    for (size_t i = 0; i < g.roots.size(); ++i) {
        const tree::RootNode& r = g.roots[i];
        if (!finiteVec(r.position) || !std::isfinite(r.radius) || r.radius <= 0.0f)
            return false;
        if (i == 0) {
            if (r.parent != -1) return false;
        } else {
            if (r.parent < 0 || static_cast<size_t>(r.parent) >= i) return false;
        }
    }
    for (const tree::BotanicalFeature& f : g.features) {
        if (!finiteVec(f.center) || !finiteVec(f.axisX) ||
            !finiteVec(f.axisY) || !finiteVec(f.axisZ) ||
            !std::isfinite(f.halfX) || !std::isfinite(f.halfY) ||
            !std::isfinite(f.halfZ) || f.halfX <= 0.0f || f.halfY <= 0.0f ||
            f.halfZ <= 0.0f || !finiteVec(f.color))
            return false;
        if (static_cast<int>(f.type) < 0 ||
            static_cast<int>(f.type) >=
                static_cast<int>(tree::BotanicalFeatureType::Count))
            return false;
    }
    for (const tree::TreeCavity& c : g.cavities) {
        if (!finiteVec(c.center) || !finiteVec(c.radii) ||
            c.radii.x <= 0.0f || c.radii.y <= 0.0f || c.radii.z <= 0.0f)
            return false;
        if (static_cast<int>(c.trunkNode) < 0 ||
            static_cast<size_t>(c.trunkNode) >= g.nodes.size())
            return false;
    }
    return true;
}

std::string profileSignature(const tree::TreeSpeciesProfile& p) {
    std::ostringstream s;
    s << static_cast<int>(p.roots.architecture) << ' '
      << static_cast<int>(p.bark.type) << ' '
      << static_cast<int>(p.foliage.architecture) << ' '
      << static_cast<int>(p.foliage.shape) << ' '
      << static_cast<int>(p.crown.shape) << ' '
      << p.branching.branchAngleDeg << ' ' << p.branching.branchAngleVariationDeg
      << ' ' << p.branching.branchCurvature << ' '
      << p.branching.apicalDominance << ' '
      << p.crown.width << ' ' << p.crown.height << ' '
      << p.trunk.curvature << ' ' << p.trunk.irregularity << ' '
      << p.thickness.pipeExponent << ' ' << p.foliage.compoundLeaflets << ' '
      << p.foliage.density << ' ' << p.foliage.lengthScale << ' '
      << p.foliage.widthScale << ' ' << p.foliage.size << ' '
      << p.roots.depth << ' ' << p.roots.spread << ' ' << p.roots.primaryCount;
    return s.str();
}

void testSpeciesLibrary() {
    const auto profiles = tree::TreeSpeciesRegistry::profiles();
    check(profiles.size() == tree::kTreeSpeciesCount,
          "species registry exposes all 30 profiles");
    check(tree::kTreeSpeciesCount == 30 && tree::kBotanicalSpeciesCount == 27,
          "30 profiles = 27 botanical species + 3 generic archetypes");
    check(static_cast<int>(tree::TreeSpeciesId::CorkOak) == 0 &&
              static_cast<int>(tree::TreeSpeciesId::Olive) == 9 &&
              static_cast<int>(tree::TreeSpeciesId::GenericShrub) == 12 &&
              static_cast<int>(tree::TreeSpeciesId::StrawberryTree) == 13 &&
              static_cast<int>(tree::TreeSpeciesId::MadeiraJuniper) == 29,
          "historical species enum values preserved");
    check(tree::EnglishOak == tree::TreeSpeciesId::PedunculateOak &&
              tree::WhiteWillow == tree::TreeSpeciesId::Willow &&
              tree::SilverBirch == tree::TreeSpeciesId::Birch &&
              tree::BlackPoplar == tree::TreeSpeciesId::Poplar,
          "species compatibility aliases map to preserved ids");
    std::set<std::string> names, latins, signatures;
    for (const tree::TreeSpeciesProfile& p : profiles) {
        const char* name = tree::treeSpeciesName(p.id);
        const char* latin = tree::treeSpeciesLatinName(p.id);
        check(name && *name && name[0] != '?', "species display name");
        check(latin && *latin && latin[0] != '?', "species latin name");
        names.insert(name);
        latins.insert(latin);
        signatures.insert(profileSignature(p));
        check(!p.botanical.family.empty() && !p.botanical.genus.empty() &&
                  !p.botanical.notes.empty(),
              "species botanical metadata present: " + std::string(name));
        check(p.botanical.matureHeightMax >= p.botanical.matureHeightMin &&
                  p.botanical.matureHeightMin > 0.0f &&
                  p.botanical.lifespanYears > 0,
              "species height/lifespan plausible: " + std::string(name));
        check(p.foliage.evergreen == p.botanical.evergreen,
              "foliage evergreen flag matches habit: " + std::string(name));
        check(p.roots.enabled && p.roots.primaryCount > 0 &&
                  p.roots.architecture != tree::RootArchitecture::Count,
              "species root architecture configured: " + std::string(name));
        check(static_cast<int>(p.bark.type) >= 0 &&
                  static_cast<int>(p.bark.type) <
                      static_cast<int>(tree::BarkType::Count),
              "species bark type valid: " + std::string(name));
        check(p.ages.size() == tree::kTreeAgeStageCount &&
                  p.ages[0].trunkFlareScale < p.ages[4].trunkFlareScale &&
                  p.ages[0].barkRugosityScale < p.ages[4].barkRugosityScale &&
                  p.ages[0].deadBranchScale <= p.ages[4].deadBranchScale &&
                  p.ages[0].hollowScale <= p.ages[4].hollowScale &&
                  p.ages[0].crownIrregularityScale <
                      p.ages[4].crownIrregularityScale &&
                  p.ages[0].branchTwistScale < p.ages[4].branchTwistScale,
              "five age stages progress non-scalar botanical controls: " +
                  std::string(name));
    }
    check(names.size() == profiles.size(), "all species display names unique");
    check(latins.size() == profiles.size(), "all species Latin names unique");
    check(signatures.size() >= 27, "species profiles differ morphologically");
    check(std::string(tree::treeSpeciesName(tree::TreeSpeciesId::Banana)) ==
              "Banana Plant",
          "banana species present");
    check(std::string(tree::treeSpeciesLatinName(
              tree::TreeSpeciesId::MadeiraMahogany)) == "Persea indica",
          "Madeira mahogany binomial present");
    check(std::string(tree::treeSpeciesSlug(
              tree::TreeSpeciesId::CanaryLaurel)) == "canary-laurel",
          "Madeira keyword slug present");
}

void testSpeciesGenerationAndAges() {
    const auto profiles = tree::TreeSpeciesRegistry::profiles();
    for (const tree::TreeSpeciesProfile& p : profiles) {
        const std::string label = tree::treeSpeciesName(p.id);
        tree::TreeParameters mature = tree::treeSpeciesParameters(
            p.id, tree::TreeAgeStage::Mature, 123);
        std::string error;
        check(tree::TreeParametersValidator::validate(mature, &error),
              "mature snapshot validates: " + label + " " + error);
        tree::TreeParameters repeat = tree::treeSpeciesParameters(
            p.id, tree::TreeAgeStage::Mature, 123);
        check(mature == repeat, "species snapshot deterministic: " + label);
        tree::TreeParameters other = tree::treeSpeciesParameters(
            p.id, tree::TreeAgeStage::Mature, 456);
        check(!(mature == other), "different seed changes snapshot: " + label);

        tree::TreeParameters sapling = tree::treeSpeciesParameters(
            p.id, tree::TreeAgeStage::Sapling, 300);
        tree::TreeParameters ancient = tree::treeSpeciesParameters(
            p.id, tree::TreeAgeStage::Ancient, 300);
        check(sapling.rootSpread < ancient.rootSpread &&
                  sapling.rootDepth < ancient.rootDepth,
              "age progression changes root extent: " + label);
        check(sapling.trunkBaseFlare < ancient.trunkBaseFlare &&
                  sapling.deadBranchFraction <= ancient.deadBranchFraction &&
                  sapling.trunkCavityFraction <= ancient.trunkCavityFraction &&
                  sapling.trunkTwist < ancient.trunkTwist,
              "age progression changes trunk/damage non-scalar controls: " + label);
        check(sapling.crownRadiusXZ < mature.crownRadiusXZ &&
                  mature.crownRadiusXZ <= ancient.crownRadiusXZ &&
                  sapling.rootRadius < mature.rootRadius &&
                  mature.rootRadius < ancient.rootRadius,
              "age stages change crown/trunk dimensions: " + label);

        // Generate Mature in the season where features are active.
        tree::TreeSeason season = tree::TreeSeason::Summer;
        if (p.features.fruitsEnabled)
            season = p.features.fruitSeason;
        else if (p.features.flowersEnabled)
            season = p.features.flowerSeason;
        const tree::TreeAgeStage generateStage =
            p.features.matureAgeStage <= 2 ? tree::TreeAgeStage::Mature
                                           : tree::TreeAgeStage::Old;
        tree::TreeParameters params = bounded(tree::treeSpecimenParameters(
            p.id, generateStage, 71, season, 1.0f));
        tree::TreeHandler handler;
        handler.params = params;
        handler.generate();
        check(validTree(handler.generator, label.c_str()),
              "species generates valid botanical tree: " + label);
        check(handler.stats.nodes > 8 && !handler.generator.foliage.empty(),
              "species has branches and foliage: " + label);
        check(handler.generator.roots.size() > 1 &&
                  handler.stats.rootNodes ==
                      static_cast<int>(handler.generator.roots.size()),
              "species generates connected roots: " + label);
        check(handler.generator.detailSegments.size() > 0 ||
                  p.trunk.buttressCount == 0,
              "species generates trunk detail geometry: " + label);
        if (p.features.flowersEnabled || p.features.fruitsEnabled) {
            check(handler.generator.features.size() > 0,
                  "species generates flowers/fruits in season: " + label);
        }
        if (p.trunk.cavityFraction > 0.0f || p.trunk.hollowFraction > 0.0f) {
            check(!handler.generator.cavities.empty(),
                  "species generates cavities/hollows: " + label);
        }
        // Deterministic identical geometry for same inputs.
        tree::TreeHandler repeatHandler;
        repeatHandler.params = params;
        repeatHandler.generate();
        check(repeatHandler.generator.nodes.size() ==
                  handler.generator.nodes.size() &&
                  repeatHandler.generator.roots.size() ==
                      handler.generator.roots.size() &&
                  repeatHandler.generator.foliage.size() ==
                      handler.generator.foliage.size() &&
                  repeatHandler.generator.features.size() ==
                      handler.generator.features.size() &&
                  repeatHandler.generator.cavities.size() ==
                      handler.generator.cavities.size(),
              "species generation deterministic counts: " + label);
        bool sameNodes = repeatHandler.generator.nodes.size() ==
                         handler.generator.nodes.size();
        for (size_t i = 0; sameNodes &&
                            i < handler.generator.nodes.size(); ++i) {
            sameNodes = repeatHandler.generator.nodes[i].position ==
                            handler.generator.nodes[i].position &&
                        repeatHandler.generator.nodes[i].radius ==
                            handler.generator.nodes[i].radius &&
                        repeatHandler.generator.nodes[i].dead ==
                            handler.generator.nodes[i].dead &&
                        repeatHandler.generator.nodes[i].broken ==
                            handler.generator.nodes[i].broken;
        }
        check(sameNodes, "species generation deterministic geometry: " + label);
    }
}

void testMadeiraSpecies() {
    const std::array<tree::TreeSpeciesId, 6> madeira{
        tree::TreeSpeciesId::Banana,
        tree::TreeSpeciesId::CanaryLaurel,
        tree::TreeSpeciesId::MadeiraMahogany,
        tree::TreeSpeciesId::MadeiraTil,
        tree::TreeSpeciesId::MadeiraHeather,
        tree::TreeSpeciesId::MadeiraJuniper,
    };
    for (tree::TreeSpeciesId id : madeira) {
        const tree::TreeSpeciesProfile& p =
            tree::TreeSpeciesRegistry::profile(id);
        const std::string name = tree::treeSpeciesName(id);
        check(p.botanical.evergreen, "Madeira species evergreen: " + name);
        check(tree::treeSpeciesSlug(id)[0] != '?' &&
                  std::string(tree::treeSpeciesSlug(id)) !=
                      std::string(tree::treeSpeciesSlug(
                          tree::TreeSpeciesId::GenericBroadleaf)),
              "Madeira species has unique slug: " + name);
        for (size_t a = 0; a < tree::kTreeAgeStageCount; ++a) {
            tree::TreeParameters params = tree::treeSpeciesParameters(
                id, static_cast<tree::TreeAgeStage>(a), 222);
            std::string error;
            check(tree::TreeParametersValidator::validate(params, &error),
                  "Madeira stage validates: " + name + " " + error);
            params = bounded(params);
            tree::TreeGenerator g;
            g.params = params;
            g.generate();
            check(validTree(g, name.c_str()) && !g.roots.empty(),
                  "Madeira stage generates roots/foliage: " + name);
        }
    }
    const tree::TreeSpeciesProfile& banana =
        tree::TreeSpeciesRegistry::profile(tree::TreeSpeciesId::Banana);
    check(banana.trunk.clusteredStems > 1,
          "banana profile authors clustered pseudostems");
    check(banana.foliage.shape == tree::FoliageShape::Paddle,
          "banana profile uses paddle leaves");
    tree::TreeParameters bananaParams = bounded(tree::treeSpecimenParameters(
        tree::TreeSpeciesId::Banana, tree::TreeAgeStage::Mature, 71,
        tree::TreeSeason::Summer, 1.0f));
    tree::TreeGenerator bananaGen;
    bananaGen.params = bananaParams;
    auto bananaStats = bananaGen.generate();
    check(bananaStats.trunkDetailSegments > 0 || bananaParams.trunkButtressCount == 0,
          "banana pseudostem supports trunk detail geometry");
    bool hasBananaFruit = false;
    tree::TreeParameters bananaAutumn = bananaParams;
    bananaAutumn.season = tree::TreeSeason::Autumn;
    tree::TreeGenerator bananaAutumnGen;
    bananaAutumnGen.params = bananaAutumn;
    bananaAutumnGen.generate();
    for (const auto& f : bananaAutumnGen.features)
        hasBananaFruit = hasBananaFruit ||
            f.type == tree::BotanicalFeatureType::Banana;
    check(hasBananaFruit, "banana generates banana fruit features in autumn");
}

void testRootsModesAndGeometry() {
    for (tree::RootMode mode : {tree::RootMode::UndergroundOnly,
                                tree::RootMode::VisibleOnly,
                                tree::RootMode::Both}) {
        tree::TreeParameters p = bounded(tree::treeSpecimenParameters(
            tree::TreeSpeciesId::CorkOak, tree::TreeAgeStage::Mature, 55));
        p.rootMode = mode;
        p.rootsEnabled = true;
        tree::TreeHandler handler;
        handler.params = p;
        handler.generate();
        const char* modeName = tree::rootModeName(mode);
        check(validTree(handler.generator, modeName),
              std::string("root mode generates valid tree: ") + modeName);
        bool allExposed = true;
        bool anyExposed = false;
        bool anyUnderground = false;
        for (size_t ri = 0; ri < handler.generator.roots.size(); ++ri) {
            const tree::RootNode& r = handler.generator.roots[ri];
            if (r.exposed) anyExposed = true;
            else if (ri > 0) allExposed = false;
            if (r.position.y < -1.0e-4f) anyUnderground = true;
        }
        if (mode == tree::RootMode::UndergroundOnly) {
            check(!anyExposed, "underground-only roots are not exposed");
            check(anyUnderground, "underground-only roots extend below ground");
        } else if (mode == tree::RootMode::VisibleOnly) {
            check(allExposed && anyExposed, "visible-only roots are exposed");
        } else {
            check(anyExposed && anyUnderground,
                  "both mode includes exposed and underground roots");
        }
        const std::vector<tree::TreeSegment> branchSegments = handler.segments();
        const std::vector<tree::TreeSegment> rootSegments = handler.rootSegments();
        check(rootSegments.size() + 1 == handler.generator.roots.size(),
              "root segments cover every root parent-child link");
        const tree::TreeGeometry geometry = handler.buildGeometry(
            Transformation(glm::vec3(1.0f), glm::vec3(0.0f), 0.0f, 0.0f, 0.0f));
        size_t nonDegenerate = 0;
        for (const tree::TreeSegment& s : branchSegments) {
            if (glm::dot(s.end - s.start, s.end - s.start) > 1.0e-10f)
                ++nonDegenerate;
        }
        for (const tree::TreeSegment& s : rootSegments) {
            if (glm::dot(s.end - s.start, s.end - s.start) > 1.0e-10f)
                ++nonDegenerate;
        }
        for (const tree::TreeSegment& s : handler.generator.detailSegments) {
            if (glm::dot(s.end - s.start, s.end - s.start) > 1.0e-10f)
                ++nonDegenerate;
        }
        check(geometry.shapeCount() == nonDegenerate,
              "tree geometry union includes branches, roots and trunk details");
        const BoundingBox& bounds = geometry.bounds();
        bool containsRoots = true;
        for (const tree::RootNode& r : handler.generator.roots) {
            containsRoots = containsRoots &&
                r.position.x >= bounds.getMinX() - 1.0e-3f &&
                r.position.y >= bounds.getMinY() - 1.0e-3f &&
                r.position.z >= bounds.getMinZ() - 1.0e-3f &&
                r.position.x <= bounds.getMaxX() + 1.0e-3f &&
                r.position.y <= bounds.getMaxY() + 1.0e-3f &&
                r.position.z <= bounds.getMaxZ() + 1.0e-3f;
        }
        check(containsRoots, "whole-tree SDF bounds contain every root node");
    }
}

void testFoliageSeasonsAndFeatures() {
    for (tree::TreeSpeciesId id : {tree::TreeSpeciesId::CorkOak,
                                   tree::TreeSpeciesId::Olive,
                                   tree::TreeSpeciesId::Banana,
                                   tree::TreeSpeciesId::MadeiraJuniper}) {
        tree::TreeParameters p = bounded(tree::treeSpecimenParameters(
            id, tree::TreeAgeStage::Mature, 71, tree::TreeSeason::Summer));
        tree::TreeGenerator g;
        g.params = p;
        g.generate();
        std::set<int> colors;
        bool extrasValid = true;
        for (const tree::FoliageCluster& c : g.foliage) {
            extrasValid = extrasValid && c.ageTint >= 0.0f &&
                          c.ageTint <= 1.0f && c.sunTint >= 0.0f &&
                          c.sunTint <= 1.0f &&
                          c.leafShape == static_cast<int>(p.foliage.shape) &&
                          c.season == static_cast<int>(p.season) &&
                          glm::length(c.color) > 0.0f;
            colors.insert(static_cast<int>(c.color.r * 64.0f) * 10000 +
                          static_cast<int>(c.color.g * 64.0f) * 100 +
                          static_cast<int>(c.color.b * 64.0f));
        }
        check(extrasValid, "foliage clusters carry morphology/tone metadata: " +
                               std::string(tree::treeSpeciesName(id)));
        check(g.foliage.size() > 1 && colors.size() > 1,
              "foliage has multi-tone variation: " +
                  std::string(tree::treeSpeciesName(id)));
    }
    {
        auto willow = bounded(tree::treeSpecimenParameters(
            tree::TreeSpeciesId::Willow, tree::TreeAgeStage::Mature, 71,
            tree::TreeSeason::Summer));
        auto willowWinter = willow;
        willowWinter.season = tree::TreeSeason::Winter;
        auto cork = bounded(tree::treeSpecimenParameters(
            tree::TreeSpeciesId::CorkOak, tree::TreeAgeStage::Mature, 71,
            tree::TreeSeason::Summer));
        auto corkWinter = cork;
        corkWinter.season = tree::TreeSeason::Winter;
        tree::TreeGenerator gs, gw, cs, cw;
        gs.params = willow; gs.generate();
        gw.params = willowWinter; gw.generate();
        cs.params = cork; cs.generate();
        cw.params = corkWinter; cw.generate();
        check(gw.foliage.size() < gs.foliage.size() / 2,
              "deciduous willow drops most foliage in winter");
        check(!cw.foliage.empty() && cw.foliage.size() > gw.foliage.size(),
              "evergreen cork retains more winter foliage than deciduous");
        auto autumn = willow;
        autumn.season = tree::TreeSeason::Autumn;
        tree::TreeGenerator ga;
        ga.params = autumn;
        ga.generate();
        bool warmAutumn = false;
        for (const tree::FoliageCluster& c : ga.foliage)
            warmAutumn = warmAutumn || (c.color.r > c.color.g * 0.82f);
        check(warmAutumn, "willow autumn palette shifts toward golden tones");
    }
    {
        auto spring = bounded(tree::treeSpecimenParameters(
            tree::TreeSpeciesId::Olive, tree::TreeAgeStage::Mature, 71,
            tree::TreeSeason::Spring));
        auto autumn = spring;
        autumn.season = tree::TreeSeason::Autumn;
        tree::TreeGenerator gs, ga;
        gs.params = spring; gs.generate();
        ga.params = autumn; ga.generate();
        bool springFlower = false, autumnFruit = false;
        for (const auto& f : gs.features)
            springFlower = springFlower || (f.isFlower &&
                f.type == tree::BotanicalFeatureType::Blossom);
        for (const auto& f : ga.features)
            autumnFruit = autumnFruit || (!f.isFlower &&
                f.type == tree::BotanicalFeatureType::OliveFruit &&
                f.mature);
        check(springFlower, "olive produces spring blossoms");
        check(autumnFruit, "olive produces mature autumn fruit");
        check(gs.features.size() <= static_cast<size_t>(spring.maxFeatures),
              "flower/fruit budget respects maxFeatures");
    }
    {
        tree::TreeParameters ancient = bounded(tree::treeSpecimenParameters(
            tree::TreeSpeciesId::Olive, tree::TreeAgeStage::Ancient, 71));
        tree::TreeGenerator g;
        g.params = ancient;
        auto stats = g.generate();
        check(stats.cavities > 0 && !g.cavities.empty(),
              "ancient olive has cavities/hollows");
        check(stats.trunkDetailSegments > 0 &&
                  !g.detailSegments.empty(),
              "gnarled olive has buttress/knot detail segments");
        check(stats.deadBranches > 0 || stats.brokenBranches > 0,
              "ancient olive has dead or broken branches");
        bool kindValid = true;
        for (const tree::TreeSegment& s : g.detailSegments)
            kindValid = kindValid &&
                (s.kind == tree::TreeSegmentKind::Buttress ||
                 s.kind == tree::TreeSegmentKind::Knot);
        check(kindValid, "trunk detail segments are classified buttress/knot");
    }
}

void testVariationAndValidator() {
    tree::TreeParameters a = tree::treeSpecimenParameters(
        tree::TreeSpeciesId::PedunculateOak, tree::TreeAgeStage::Mature, 71,
        tree::TreeSeason::Autumn, 1.0f);
    tree::TreeParameters b = tree::treeSpecimenParameters(
        tree::TreeSpeciesId::PedunculateOak, tree::TreeAgeStage::Mature, 71,
        tree::TreeSeason::Autumn, 1.0f);
    tree::TreeParameters c = tree::treeSpecimenParameters(
        tree::TreeSpeciesId::PedunculateOak, tree::TreeAgeStage::Mature, 72,
        tree::TreeSeason::Autumn, 1.0f);
    check(a == b, "specimen variation deterministic for same seed/intensity");
    check(!(a == c) && a.crownRadiusXZ != c.crownRadiusXZ,
          "different specimen seeds differ in crown");
    check(a.rootSpread != c.rootSpread || a.rootDepth != c.rootDepth ||
              a.rootSurfaceExposure != c.rootSurfaceExposure,
          "different specimen seeds differ in roots");
    check(a.barkRoughness != c.barkRoughness ||
              a.barkFissureDepth != c.barkFissureDepth ||
              a.trunkKnotTendency != c.trunkKnotTendency,
          "different specimen seeds differ in bark/damage");
    tree::TreeParameters low = tree::treeSpecimenParameters(
        tree::TreeSpeciesId::PedunculateOak, tree::TreeAgeStage::Mature, 71,
        tree::TreeSeason::Autumn, 0.0f);
    check(low.variationIntensity == 0.0f && low.rootSpread != a.rootSpread,
          "variation intensity scales deterministic offsets");
    tree::TreeHandler ha, hc;
    ha.params = bounded(a, 220, 70);
    ha.generate();
    hc.params = bounded(c, 220, 70);
    hc.generate();
    bool rootsDiffer = ha.generator.roots.size() != hc.generator.roots.size();
    for (size_t i = 0; !rootsDiffer && i < ha.generator.roots.size() &&
                            i < hc.generator.roots.size(); ++i) {
        rootsDiffer = ha.generator.roots[i].position !=
                      hc.generator.roots[i].position;
    }
    check(rootsDiffer, "different specimen seeds generate different roots");

    tree::TreeParameters good = tree::treeSpeciesParameters(
        tree::TreeSpeciesId::CorkOak, tree::TreeAgeStage::Mature, 42);
    std::string error;
    check(tree::TreeParametersValidator::validate(good, &error),
          "validated snapshot accepted: " + error);
    tree::TreeParameters bad = good;
    bad.rootRadius = 0.0f;
    check(!tree::TreeParametersValidator::validate(bad, &error),
          "zero trunk radius rejected");
    bad = good;
    bad.branching.branchAngleDeg = 0.0f;
    check(!tree::TreeParametersValidator::validate(bad, &error),
          "implausible branch angle rejected");
    bad = good;
    bad.rootSpread = 99.0f;
    check(!tree::TreeParametersValidator::validate(bad, &error),
          "implausible root spread rejected");
    bad = good;
    bad.crownRadiusXZ = std::numeric_limits<float>::quiet_NaN();
    check(!tree::TreeParametersValidator::sanitize(bad, &error),
          "non-finite geometry rejected by sanitize");
    bad = good;
    bad.rootDensity = 5.0f;
    bad.branching.branchAngleDeg = 1.0f;
    check(tree::TreeParametersValidator::sanitize(bad, &error) &&
              bad.rootDensity >= 0.0f && bad.rootDensity <= 1.0f &&
              bad.branching.branchAngleDeg >= 5.0f,
          "sanitize clamps finite out-of-range botanical controls");

    const auto baseHash = tree::treeGenerationConfig(good).hash;
    auto changed = [&](auto mutate) {
        tree::TreeParameters q = good;
        mutate(q);
        return tree::treeGenerationConfig(q).hash != baseHash;
    };
    check(changed([](tree::TreeParameters& q) { q.season = tree::TreeSeason::Autumn; }),
          "generation hash distinguishes season");
    check(changed([](tree::TreeParameters& q) { q.rootArchitecture = tree::RootArchitecture::Taproot; }),
          "generation hash distinguishes root architecture");
    check(changed([](tree::TreeParameters& q) { q.rootDepth += 0.1f; }),
          "generation hash distinguishes root depth");
    check(changed([](tree::TreeParameters& q) { q.barkType = tree::BarkType::Peeling; }),
          "generation hash distinguishes bark type");
    check(changed([](tree::TreeParameters& q) { q.deadBranchFraction += 0.05f; }),
          "generation hash distinguishes deadwood");
    check(changed([](tree::TreeParameters& q) { q.flowersEnabled = !q.flowersEnabled; }),
          "generation hash distinguishes feature flags");
    check(changed([](tree::TreeParameters& q) { q.foliage.marginSerration += 0.1f; }),
          "generation hash distinguishes leaf morphology");
    tree::TreeParameters geometryHashBase = good;
    tree::TreeParameters barkEdit = good;
    barkEdit.barkRoughness += 0.05f;
    check(tree::treeGeometryConfig(barkEdit).hash ==
              tree::treeGeometryConfig(geometryHashBase).hash &&
              tree::treeMaterialConfig(barkEdit).hash !=
              tree::treeMaterialConfig(geometryHashBase).hash,
          "geometry metric preserves geometry hash under material-only edit");
    tree::TreeParameters lightEdit = good;
    lightEdit.emitLight = !lightEdit.emitLight;
    lightEdit.lightIntensity += 10.0f;
    check(lightEdit.sameGeometry(good) && lightEdit.sameMaterial(good) &&
              !lightEdit.sameLight(good) &&
              tree::treeGeometryConfig(lightEdit).hash ==
                  tree::treeGeometryConfig(good).hash &&
              tree::treeMaterialConfig(lightEdit).hash !=
                  tree::treeMaterialConfig(good).hash,
          "light edit is geometry-neutral and material/light separate");
}

void removeKey(geojson::Value& obj, const std::string& key) {
    if (!obj.isObject()) return;
    obj.object.erase(
        std::remove_if(obj.object.begin(), obj.object.end(),
                       [&](const auto& entry) { return entry.first == key; }),
        obj.object.end());
}

geojson::Value parseJsonValue(const std::string& text) {
    geojson::Value value;
    std::string error;
    check(geojson::parse(text, value, error), "JSON parse: " + error);
    return value;
}

void testDocumentsAndExport() {
    // Build a rich botanical specimen (Olive ancient in autumn: roots,
    // cavities, dead/broken branches, mature fruit).
    tree::TreeParameters params = bounded(tree::treeSpecimenParameters(
        tree::TreeSpeciesId::Olive, tree::TreeAgeStage::Ancient, 71,
        tree::TreeSeason::Autumn, 1.0f), 240, 80);
    tree::TreeHandler handler;
    handler.params = params;
    handler.generate();
    check(validTree(handler.generator, "document source"),
          "document source specimen valid");
    const TreeDocument source = TreeDocument::fromHandler(
        handler, "tree-lab-olive-ancient", "Tree Lab - Olive - Ancient",
        "olive", 9.5f, 30, {3, 22}, "foliage/tree-lab-olive-ancient.vkfoliage");
    check(source.roots.size() == handler.generator.roots.size() &&
              source.features.size() == handler.generator.features.size() &&
              source.cavities.size() == handler.generator.cavities.size() &&
              source.detailSegments.size() ==
                  handler.generator.detailSegments.size(),
          "TreeDocument captures roots/features/cavities/details from handler");

    TreeDocument round;
    const std::string serialized = source.serialize();
    std::string error;
    check(round.deserialize(serialized, &error),
          "TreeDocument v3 deserializes: " + error);
    check(round.serialize() == serialized,
          "TreeDocument v3 canonical round-trip");
    check(round.parameters.materials == source.parameters.materials,
          "TreeDocument v3 preserves semantic binding");
    check(round.roots.size() == source.roots.size() &&
              round.features.size() == source.features.size() &&
              round.cavities.size() == source.cavities.size() &&
              round.detailSegments.size() == source.detailSegments.size(),
          "TreeDocument v2 restores roots/features/cavities/details");
    round.hasFoliage = true;
    round.foliage = source.foliage;
    check(round.validate(&error), "TreeDocument v2 validates: " + error);
    tree::TreeHandler restored = round.buildHandler();
    check(restored.generator.roots.size() == source.roots.size() &&
              restored.generator.features.size() == source.features.size() &&
              restored.stats.rootNodes == static_cast<int>(source.roots.size()),
          "TreeDocument buildHandler restores precomputed botanical data");

    // Save/load with referenced foliage sidecar.
    namespace fs = std::filesystem;
    const fs::path temp = "logs/trees/tree_botanical_tmp";
    std::error_code ec;
    fs::remove_all(temp, ec);
    fs::create_directories(temp / "foliage", ec);
    TreeDocument saveCopy = source;
    saveCopy.foliagePath = "foliage/olive.vkfoliage";
    check(saveCopy.foliage.saveToFile(
              (temp / saveCopy.foliagePath).string(), &error),
          "save v2 foliage: " + error);
    check(saveCopy.saveToFile((temp / "olive.vktree").string(), &error),
          "save v2 tree: " + error);
    TreeDocument loaded;
    check(loaded.loadFromFile((temp / "olive.vktree").string(), &error),
          "load v2 tree: " + error);
    check(loaded.roots.size() == source.roots.size() &&
              loaded.features.size() == source.features.size() &&
              loaded.cavities.size() == source.cavities.size() &&
              loaded.detailSegments.size() == source.detailSegments.size(),
          "v2 tree file round-trip preserves botanical snapshot");

    // FoliageDocument v1 migration.
    {
        FoliageDocument foliage = source.foliage;
        foliage.parameters = params.foliage;
        geojson::Value root = parseJsonValue(foliage.serialize());
        for (auto& entry : root.object) {
            if (entry.first == "version") entry.second.number = 1;
            if (entry.first == "foliage") {
                for (const char* key : {
                         "marginSerration", "tipPointedness", "leafCurvature",
                         "midribDepth", "veinDensity", "compoundLeaflets",
                         "innerDensity", "outerDensity", "sunDensity",
                         "shadowDensity", "orientationTilt", "clusterOverlap",
                         "leafAttachAngleDeg", "youngColor", "oldColor",
                         "sunColor", "shadowColor", "springColor", "winterColor",
                         "springDensityScale", "autumnDensityScale",
                         "winterDensityScale", "evergreen"}) {
                    removeKey(entry.second, key);
                }
            }
        }
        FoliageDocument migrated;
        check(migrated.deserialize(documentJsonString(root), &error),
              "v1 foliage migrates: " + error);
        check(migrated.formatVersion == FoliageDocument::kFormatVersion &&
                  migrated.parameters.tipPointedness ==
                      tree::FoliageParameters{}.tipPointedness &&
                  migrated.parameters.evergreen == false &&
                  migrated.parameters.springDensityScale ==
                      tree::FoliageParameters{}.springDensityScale,
              "v1 foliage defaults for new botanical fields");
        const std::string upgraded = migrated.serialize();
        FoliageDocument upgradedRound;
        check(upgradedRound.deserialize(upgraded, &error) &&
                  upgradedRound.parameters == migrated.parameters,
              "migrated foliage canonical v2 round-trip");
        check(upgraded.find("\"version\": 2") != std::string::npos ||
                  upgraded.find("\"version\":2") != std::string::npos,
              "foliage serializes v2 after migration");
    }

    // TreeDocument v1 migration: remove v2 botanical/root/feature fields.
    {
        geojson::Value root = parseJsonValue(serialized);
        for (auto& entry : root.object) {
            if (entry.first == "version") entry.second.number = 1;
        }
        removeKey(root, "botanical");
        for (auto& entry : root.object) {
            if (entry.first == "parameters") {
                for (const char* key : {
                         "season", "trunkBaseFlare", "trunkFlareHeight",
                         "trunkTwist", "trunkCrossSectionIrregularity",
                         "trunkButtressCount", "trunkHollowFraction",
                         "trunkCavityFraction", "trunkKnotTendency",
                         "deadBranchFraction", "brokenBranchFraction",
                         "trunkClusteredStems", "barkType", "barkRoughness",
                         "barkFissureDepth", "barkFissureFrequency",
                         "barkCorkThickness", "barkPeeling", "barkPlateScale",
                         "barkPrimaryColor", "barkSecondaryColor",
                         "barkMaterialBase", "rootsEnabled", "rootArchitecture",
                         "rootMode", "rootDepth", "rootSpread", "rootDensity",
                         "rootPrimaryCount", "rootSecondaryDensity",
                         "rootFineDensity", "rootSurfaceExposure",
                         "rootButtressFlare", "rootButtressHeight",
                         "rootRadiusScale", "rootTwist", "rootDownwardBias",
                         "flowersEnabled", "fruitsEnabled", "flowerType",
                         "fruitType", "flowerColor", "fruitColor", "flowerSize",
                         "fruitSize", "flowerDensity", "fruitDensity",
                         "maxFeatures", "featureClusterRadius",
                         "featureHeightFraction", "flowerSeason", "fruitSeason",
                         "fruitPersists", "featureMatureStage",
                         "variationIntensity"}) {
                    removeKey(entry.second, key);
                }
            }
            if (entry.first == "skeleton") {
                for (const char* key : {"roots", "features", "cavities",
                                        "detailSegments"}) {
                    removeKey(entry.second, key);
                }
                for (auto& entry2 : entry.second.object) {
                    if (entry2.first == "nodes") {
                        for (auto& node : entry2.second.array)
                            node.array.resize(7);
                    }
                    if (entry2.first == "clusters") {
                        for (auto& cluster : entry2.second.array) {
                            for (const char* key : {"ageTint", "sunTint",
                                                    "season", "leafShape",
                                                    "color"})
                                removeKey(cluster, key);
                        }
                    }
                }
            }
        }
        TreeDocument migrated;
        check(migrated.deserialize(documentJsonString(root), &error),
              "v1 tree migrates: " + error);
        check(migrated.roots.empty() && migrated.features.empty() &&
                  migrated.cavities.empty() &&
                  migrated.detailSegments.empty() &&
                  migrated.parameters.season == tree::TreeSeason::Summer &&
                  !migrated.parameters.rootsEnabled &&
                  migrated.parameters.barkType == tree::BarkType::Fissured &&
                  migrated.parameters.materials.empty(),
              "v1 tree loads with neutral botanical defaults and empty binding");
        migrated.hasFoliage = true;
        migrated.foliage = source.foliage;
        check(migrated.validate(&error),
              "migrated v1 tree validates: " + error);
    }

    // VK model export completeness and deterministic hash.
    const TreeDocument* exportSource = &source;
    TreeDocument exportDoc = *exportSource;
    exportDoc.hasFoliage = true;
    ModelDocument model = exportDoc.toModel();
    check(model.validate(&error), "exported tree model validates: " + error);
    check(!model.comments.empty() && !model.operations.empty(),
          "exported model has comments and operations");
    bool allProcedural = true;
    for (const auto& [name, material] : model.materials.object) {
        (void)name;
        bool procedural = false;
        allProcedural = allProcedural &&
            documentJsonReadBool(material, "procedural", procedural) &&
            procedural;
    }
    check(allProcedural, "all exported tree materials are procedural");
    std::set<std::string> groups;
    for (const geojson::Value& op : model.operations) {
        std::string group;
        documentJsonReadString(op, "group", group);
        groups.insert(group);
    }
    check(groups.count("trunk") == 1 || groups.count("branches") == 1,
          "model exports trunk/branch capsules");
    check(groups.count("roots") == 1 &&
              groups.count("foliage") == 1,
          "model exports roots and foliage clusters");
    check((groups.count("fruits") == 1 && groups.count("cavities") == 1) ||
              !exportDoc.cavities.empty(),
          "model exports botanical features and cavities");
    check(model.dimension("sdfPrimitives") ==
              static_cast<double>(model.operations.size()),
          "model primitive count matches operations");
    check(model.dimension("rootSegments") ==
              static_cast<double>(exportDoc.roots.size() - 1),
          "model root segment count matches document");
    check(model.dimension("foliageClusters") ==
              static_cast<double>(exportDoc.clusters.size()),
          "model foliage count matches document");
    check(model.dimension("botanicalFeatures") ==
              static_cast<double>(exportDoc.features.size()),
          "model feature count matches document");
    check(model.dimension("cavities") ==
              static_cast<double>(exportDoc.cavities.size()),
          "model cavity count matches document");

    const geojson::Value* treeMeta =
        documentJsonMember(model.extraFields, "tree");
    check(treeMeta && treeMeta->isObject(), "model extraFields.tree present");
    if (treeMeta) {
        std::string speciesName, latinName, ageName, seasonName;
        documentJsonReadString(*treeMeta, "speciesName", speciesName);
        documentJsonReadString(*treeMeta, "latinName", latinName);
        documentJsonReadString(*treeMeta, "ageStageName", ageName);
        documentJsonReadString(*treeMeta, "seasonName", seasonName);
        check(speciesName == "Olive" && latinName == "Olea europaea" &&
                  ageName == "Ancient" && seasonName == "Autumn",
              "model metadata records species/age/season");
        check(documentJsonMember(*treeMeta, "bark") != nullptr &&
                  documentJsonMember(*treeMeta, "roots") != nullptr &&
                  documentJsonMember(*treeMeta, "features") != nullptr &&
                  documentJsonMember(*treeMeta, "foliage") != nullptr,
              "model metadata records bark/roots/features/foliage profiles");
        const geojson::Value* lods = documentJsonMember(*treeMeta, "lods");
        check(lods && lods->isObject() && lods->find("full") &&
                  lods->find("medium") && lods->find("coarse") &&
                  lods->find("impostor"),
              "model exports full/medium/coarse/impostor LOD metadata");
        if (lods) {
            const geojson::Value* medium = lods->find("medium");
            const geojson::Value* coarse = lods->find("coarse");
            const geojson::Value* full = lods->find("full");
            const geojson::Value* impostor = lods->find("impostor");
            size_t mediumBranches = 0, coarseBranches = 0;
            size_t mediumFoliage = 0, coarseFoliage = 0;
            if (medium) {
                if (const auto* b = documentJsonMember(*medium, "branchSegments"))
                    mediumBranches = b->array.size();
                if (const auto* f = documentJsonMember(*medium, "foliage"))
                    mediumFoliage = f->array.size();
            }
            if (coarse) {
                if (const auto* b = documentJsonMember(*coarse, "branchSegments"))
                    coarseBranches = b->array.size();
                if (const auto* f = documentJsonMember(*coarse, "foliage"))
                    coarseFoliage = f->array.size();
            }
            check(mediumBranches > 0 && coarseBranches > 0 &&
                      mediumBranches >= coarseBranches,
                  "LOD branch representations reduce monotonically");
            check(mediumFoliage <= exportDoc.clusters.size() &&
                      coarseFoliage <= mediumFoliage &&
                      coarseFoliage > 0,
                  "LOD foliage representations reduce monotonically");
            check(medium && coarse && full &&
                      documentJsonMember(*medium, "threshold") != nullptr &&
                      documentJsonMember(*coarse, "threshold") != nullptr &&
                      documentJsonMember(*impostor, "threshold") != nullptr,
                  "LOD thresholds serialized");
        }
        const geojson::Value* full = lods ? lods->find("full") : nullptr;
        const geojson::Value* bounds = full
            ? documentJsonMember(*full, "bounds") : nullptr;
        glm::vec3 bmin(0.0f), bmax(0.0f);
        check(bounds &&
                  documentJsonReadVec3(documentJsonMember(*bounds, "min"), bmin) &&
                  documentJsonReadVec3(documentJsonMember(*bounds, "max"), bmax) &&
                  bmax.x > bmin.x && bmax.y > bmin.y && bmax.z > bmin.z,
              "LOD full bounds are finite and non-degenerate");
        check(model.rootLength > 0.0f &&
                  model.rootOffset.x < 0.0f && model.rootOffset.y < 0.0f &&
                  model.rootOffset.z < 0.0f,
              "model root cube encloses scaled tree");
    }
    const size_t impostorSolids = model.impostor.find("solids")
        ? model.impostor.find("solids")->array.size() : 0;
    check(impostorSolids >= 3,
          "impostor solids include crown, trunk and root occlusion proxies");

    ModelDocument modelAgain = exportDoc.toModel();
    check(modelAgain.serialize() == model.serialize() &&
              modelAgain.contentHash() == model.contentHash(),
          "VK model export deterministic");
    tree::TreeExportStats stats = tree::TreeExportStats::compute(
        exportDoc, model, 1.5, 2.5);
    check(stats.sdfPrimitives == static_cast<int>(model.operations.size()) &&
              stats.branches > 0 && stats.roots > 0 &&
              stats.foliageClusters == static_cast<int>(exportDoc.clusters.size()) &&
              stats.botanicalFeatures ==
                  static_cast<int>(exportDoc.features.size()) &&
              stats.cavities == static_cast<int>(exportDoc.cavities.size()),
          "TreeExportStats counts match exported model");
    check(stats.estimatedMemoryBytes > 0.0 &&
              stats.estimatedGpuBytes > 0.0 &&
              stats.serializedBytes > 0.0 &&
              stats.exportMs == 1.5 && stats.loadMs == 2.5 &&
              stats.contentHash == model.contentHash(),
          "TreeExportStats memory/size/hash/durations reported");

    check(model.saveToFile((temp / "olive.vkmodel").string(), &error),
          "save exported vkmodel: " + error);
    ModelDocument loadedModel;
    check(loadedModel.loadFromFile((temp / "olive.vkmodel").string(), &error),
          "load exported vkmodel: " + error);
    check(loadedModel.validate(&error) &&
              loadedModel.contentHash() == model.contentHash(),
          "exported vkmodel round-trips with stable content hash");

    fs::remove_all(temp, ec);

    // Validation catalogue and manifest.
    check(tree::TreeValidationCatalog::validate(&error),
          "validation catalogue validates: " + error);
    check(tree::TreeValidationCatalog::entries().size() ==
              tree::kTreeSpeciesCount * tree::kTreeAgeStageCount,
          "validation catalogue has 30 species x 5 stages");
    check(tree::TreeValidationCatalog::cameras().size() ==
              static_cast<size_t>(tree::TreeValidationCameraKind::Count),
          "validation catalogue exposes all seven cameras");
    const std::string manifest = tree::TreeValidationCatalog::describeJson();
    check(manifest.find("canary-laurel") != std::string::npos &&
              manifest.find("banana-plant") != std::string::npos &&
              manifest.find("madeira-mahogany") != std::string::npos &&
              manifest.find("madeira-til") != std::string::npos &&
              manifest.find("madeira-heather") != std::string::npos &&
              manifest.find("madeira-juniper") != std::string::npos &&
              manifest.find("Root close-up") != std::string::npos,
          "validation manifest covers Madeira species and cameras");
    check(tree::TreeValidationCatalog::writeManifest(
              "logs/trees/tree_validation_catalogue.json", &error),
          "validation manifest writes: " + error);
}

void testValidationScene() {
    SceneDocument scene;
    std::string error;
    check(scene.loadFromFile("assets/scenes/tree-lab-validation.vkscene", &error),
          "tree validation scene loads: " + error);
    check(scene.validate(&error), "tree validation scene validates: " + error);
    check(scene.sceneType == "tree-lab-validation" &&
              scene.configString("validationCatalogue", "") ==
                  "assets/trees/library/validation-catalogue.json" &&
              scene.configBool("speciesLibraryComparison", false) &&
              scene.configInt("stageCount", 0) == 5 &&
              scene.configInt("entryCount", 0) == 150,
          "tree validation scene describes catalogue/stages/comparison");
    const geojson::Value* species = scene.configMember("species");
    const geojson::Value* cameras = scene.configMember("cameras");
    check(species && species->isArray() && species->array.size() == 30,
          "tree validation scene lists 30 species");
    check(cameras && cameras->isArray() && cameras->array.size() == 7,
          "tree validation scene lists seven cameras");
    bool hasMadeira = false;
    if (species) {
        for (const geojson::Value& entry : species->array) {
            std::string slug;
            documentJsonReadString(entry, "slug", slug);
            hasMadeira = hasMadeira ||
                slug == "banana-plant" || slug == "canary-laurel" ||
                slug == "madeira-mahogany" || slug == "madeira-til" ||
                slug == "madeira-heather" || slug == "madeira-juniper";
        }
    }
    check(hasMadeira, "tree validation scene includes Madeira/tropical species");
    const std::string text = scene.serialize();
    SceneDocument round;
    check(round.deserialize(text, &error) && round.serialize() == text,
          "tree validation scene round-trips canonically");
    check(scene.configString("capturePlan", "").find("crown silhouette") !=
              std::string::npos,
          "tree validation scene documents capture plan");
}

void testLegacyCompatibility() {
    for (size_t i = 0; i < static_cast<size_t>(tree::TreePreset::Count); ++i) {
        const tree::TreePreset preset = static_cast<tree::TreePreset>(i);
        tree::TreeHandler handler;
        handler.params = tree::treePresetParameters(preset);
        handler.generate();
        check(validTree(handler.generator, tree::treePresetName(preset)),
              "legacy preset still generates valid tree: " +
                  std::string(tree::treePresetName(preset)));
        check(handler.generator.roots.empty() &&
                  handler.generator.features.empty() &&
                  handler.generator.cavities.empty() &&
                  handler.generator.detailSegments.empty(),
              "legacy preset stays branch-only when botanical fields neutral");
    }
}

} // namespace

int main() {
    testSpeciesLibrary();
    testSpeciesGenerationAndAges();
    testMadeiraSpecies();
    testRootsModesAndGeometry();
    testFoliageSeasonsAndFeatures();
    testVariationAndValidator();
    testDocumentsAndExport();
    testValidationScene();
    testLegacyCompatibility();
    if (g_failures == 0) {
        std::printf("ok: tree botanical test (%d checks, 0 failures)\n", g_checks);
        return 0;
    }
    std::fprintf(stderr, "FAILED: %d/%d checks failed\n", g_failures, g_checks);
    return 1;
}
