// CPU contract test for Task 14 species-aware procedural leaf morphology,
// materials, deterministic distribution and foliage-layer integration.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

#include "src/core/io/DocumentJson.hpp"
#include "src/world/botanical/BotanicalLeafCatalog.hpp"
#include "src/world/botanical/BotanicalLeafDistribution.hpp"
#include "src/world/botanical/BotanicalLeafProfile.hpp"
#include "src/world/trees/TreeParameters.hpp"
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

bool finiteVec(const glm::vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

void testCatalogAndProfiles() {
    std::string error;
    check(BotanicalLeafCatalog::validateAll(&error),
          "leaf catalogue validates: " + error);
    const auto profiles = BotanicalLeafCatalog::profiles();
    check(profiles.size() == 15, "15 representative leaf profiles");
    std::set<std::string> ids;
    std::set<int> legacy;
    for (const BotanicalLeafProfile& p : profiles) {
        check(ids.insert(p.id).second, "leaf id unique: " + p.id);
        check(legacy.insert(static_cast<int>(p.legacySpecies)).second,
              "legacy species unique: " + p.id);
        check(BotanicalLeafCatalog::find(p.id) == &p ||
                  BotanicalLeafCatalog::find(p.id) != nullptr,
              "leaf profile findable: " + p.id);
        check(BotanicalLeafCatalog::findByLegacySpecies(p.legacySpecies) != nullptr,
              "leaf profile legacy lookup: " + p.id);
        check(!p.scientificName.empty() && !p.commonName.empty(),
              "leaf profile names present: " + p.id);
        check(finiteVec(p.upperColor) && finiteVec(p.lowerColor) &&
                  finiteVec(p.autumnColor),
              "leaf palette finite: " + p.id);
        // Outline endpoints vanish and mid-leaf has positive width.
        check(p.halfWidthAt(0.0f) == 0.0f && p.halfWidthAt(1.0f) == 0.0f,
              "leaf outline closes at base/tip: " + p.id);
        float maxW = 0.0f;
        for (int i = 1; i < 50; ++i) {
            const float t = static_cast<float>(i) / 50.0f;
            const float w = p.halfWidthAt(t);
            check(w >= 0.0f && w <= 1.0f, "leaf width in [0,1]: " + p.id);
            maxW = std::max(maxW, w);
        }
        check(maxW > 0.35f, "leaf profile has usable width: " + p.id);

        const std::string json = documentJsonString(p.toJson());
        BotanicalLeafProfile loaded;
        check(loaded.fromJson(documentJsonParseOrNull(json), &error),
              "leaf profile JSON round-trip: " + error);
        check(loaded.id == p.id && loaded.shape == p.shape &&
                  loaded.margin == p.margin &&
                  loaded.phyllotaxis == p.phyllotaxis &&
                  loaded.length == p.length && loaded.width == p.width &&
                  loaded.upperColor == p.upperColor &&
                  loaded.lowerColor == p.lowerColor &&
                  loaded.secondaryVeinCount == p.secondaryVeinCount &&
                  loaded.petioleLength == p.petioleLength &&
                  loaded.needleBundleCount == p.needleBundleCount,
              "leaf profile round-trip fields: " + p.id);
        BotanicalLeafProfile broken = p;
        broken.length = -1.0f;
        check(!broken.validate(&error), "negative leaf length rejected");
        broken = p;
        broken.margin = BotanicalLeafMargin::Count;
        check(!broken.validate(&error), "out-of-range leaf margin rejected");
    }

    const auto& cork = BotanicalLeafCatalog::profileFor("quercus-suber");
    const auto& olive = BotanicalLeafCatalog::profileFor("olea-europaea");
    const auto& arbutus = BotanicalLeafCatalog::profileFor("arbutus-unedo");
    const auto& chestnut = BotanicalLeafCatalog::profileFor("castanea-sativa");
    const auto& birch = BotanicalLeafCatalog::profileFor("betula-pendula");
    const auto& willow = BotanicalLeafCatalog::profileFor("salix-alba");
    const auto& beech = BotanicalLeafCatalog::profileFor("fagus-sylvatica");
    const auto& sycamore = BotanicalLeafCatalog::profileFor("acer-pseudoplatanus");
    const auto& linden = BotanicalLeafCatalog::profileFor("tilia-europaea");
    const auto& poplar = BotanicalLeafCatalog::profileFor("populus-nigra");
    const auto& pinaster = BotanicalLeafCatalog::profileFor("pinus-pinaster");
    const auto& pinea = BotanicalLeafCatalog::profileFor("pinus-pinea");
    const auto& cypress = BotanicalLeafCatalog::profileFor("cupressus-sempervirens");
    const auto& juniper = BotanicalLeafCatalog::profileFor("juniperus-cedrus");

    check(cork.evergreen && olive.evergreen && arbutus.evergreen &&
              chestnut.evergreen == false && birch.evergreen == false &&
              willow.evergreen == false && beech.evergreen == false &&
              sycamore.evergreen == false && linden.evergreen == false &&
              poplar.evergreen == false && pinaster.evergreen &&
              pinea.evergreen && cypress.evergreen && juniper.evergreen,
          "leaf evergreen/deciduous identity matches species");
    check(cork.shape == BotanicalLeafShape::Elliptic &&
              olive.shape == BotanicalLeafShape::Lanceolate &&
              arbutus.margin == BotanicalLeafMargin::Serrate &&
              chestnut.margin == BotanicalLeafMargin::Serrate &&
              chestnut.secondaryVeinCount >= 10 &&
              birch.shape == BotanicalLeafShape::Triangular &&
              willow.shape == BotanicalLeafShape::Lanceolate &&
              beech.margin == BotanicalLeafMargin::Undulate &&
              sycamore.shape == BotanicalLeafShape::Palmate &&
              linden.shape == BotanicalLeafShape::Cordate &&
              poplar.shape == BotanicalLeafShape::Triangular,
          "broadleaf species shapes/margins/veins distinct");
    check(olive.width / olive.length < 0.30f &&
              willow.width / willow.length < 0.25f &&
              olive.lowerColor.r > olive.upperColor.r * 1.5f,
          "olive narrow rolled leaf and pale underside");
    check(pinaster.shape == BotanicalLeafShape::Needle &&
              pinaster.phyllotaxis == BotanicalPhyllotaxis::Fascicle &&
              pinaster.needleBundleCount == 2 &&
              pinea.shape == BotanicalLeafShape::Needle &&
              pinea.needleBundleCount == 2 &&
              pinea.length > pinaster.length - 1e-5f &&
              cypress.shape == BotanicalLeafShape::Scale &&
              cypress.phyllotaxis == BotanicalPhyllotaxis::ScaleImbricate &&
              juniper.shape == BotanicalLeafShape::Needle &&
              juniper.phyllotaxis == BotanicalPhyllotaxis::Whorled,
          "conifer needle/scale morphology differs by species");
    check(cork.halfWidthAt(0.5f) > 0.7f &&
              olive.halfWidthAt(0.5f) < birch.halfWidthAt(0.5f) + 0.3f,
          "shape outline evaluates distinct profiles");
    check(cork.marginOffsetAt(0.5f) > 0.0f &&
              olive.marginOffsetAt(0.5f) > 0.0f &&
              beech.marginOffsetAt(0.5f) > 0.0f,
          "margins produce non-zero offsets");
    for (const BotanicalLeafProfile& p : profiles) {
        for (float season = 0.05f; season < 1.0f; season += 0.10f) {
            for (float dry : {0.0f, 0.5f, 1.0f}) {
                const glm::vec3 c = p.colorAt(season, tree::TreeSeason::Summer, dry);
                check(finiteVec(c) && c.x >= 0.0f && c.x <= 1.0f &&
                          c.y >= 0.0f && c.y <= 1.0f &&
                          c.z >= 0.0f && c.z <= 1.0f,
                      "seasonal colour finite/in range: " + p.id);
            }
        }
    }
    const glm::vec3 dryGreen = olive.colorAt(0.3f, tree::TreeSeason::Summer, 0.0f);
    const glm::vec3 dryBrown = olive.colorAt(0.3f, tree::TreeSeason::Summer, 1.0f);
    check(dryBrown.r > dryGreen.r && dryBrown.g < dryGreen.g,
          "drying shifts leaf toward brown");
    const glm::vec3 spring = birch.colorAt(0.2f, tree::TreeSeason::Spring, 0.0f);
    const glm::vec3 autumn = birch.colorAt(0.7f, tree::TreeSeason::Autumn, 0.0f);
    check(autumn.r > spring.r, "deciduous autumn colour warms");
}

void testFoliageIntegrationPreservesOtherLayers() {
    const BotanicalLeafProfile& olive =
        BotanicalLeafCatalog::profileFor("olea-europaea");
    tree::TreeParameters base = tree::treeSpeciesParameters(
        tree::TreeSpeciesId::Olive, tree::TreeAgeStage::Mature, 42);
    tree::TreeParameters applied = base;
    olive.applyToTreeParameters(applied);
    check(applied.foliage.architecture == tree::FoliageArchitecture::NarrowLeaves &&
              applied.foliage.shape == tree::FoliageShape::Lanceolate &&
              applied.foliage.marginSerration > 0.0f &&
              applied.foliage.primaryColor == olive.upperColor &&
              applied.foliage.secondaryColor == olive.lowerColor &&
              applied.foliage.evergreen == olive.evergreen &&
              applied.foliage.leafAttachAngleDeg == olive.leafAngleDeg,
          "olive leaf profile maps into FoliageParameters");
    check(applied.species == base.species && applied.ageStage == base.ageStage &&
              applied.seed == base.seed &&
              applied.trunkInitialHeight == base.trunkInitialHeight &&
              applied.rootRadius == base.rootRadius &&
              applied.crownRadiusXZ == base.crownRadiusXZ &&
              applied.branching == base.branching &&
              applied.rootsEnabled == base.rootsEnabled &&
              applied.rootDepth == base.rootDepth &&
              applied.barkType == base.barkType &&
              applied.barkMaterialBase == base.barkMaterialBase &&
              applied.flowersEnabled == base.flowersEnabled &&
              applied.fruitsEnabled == base.fruitsEnabled &&
              applied.flowerType == base.flowerType &&
              applied.fruitColor == base.fruitColor,
          "leaf-morphology edit leaves structural/root/bark/reproductive fields unchanged");
    tree::FoliageParameters foliage = base.foliage;
    olive.applyToFoliage(foliage);
    check(foliage.enabled == base.foliage.enabled,
          "leaf profile does not disable foliage unexpectedly");
    check(!foliage.evergreen == false,
          "olive foliage evergreen flag follows profile");
}

std::vector<tree::FoliageCluster> testClusters() {
    std::vector<tree::FoliageCluster> clusters;
    for (int i = 0; i < 6; ++i) {
        tree::FoliageCluster c;
        c.center = glm::vec3(0.25f * i - 0.6f, 1.4f + 0.12f * i, 0.2f * i - 0.5f);
        c.axisX = glm::vec3(1.0f, 0.1f * i, 0.0f);
        c.axisY = glm::vec3(0.0f, 1.0f, 0.1f);
        c.axisZ = glm::vec3(0.0f, 0.0f, 1.0f);
        c.halfX = 0.12f; c.halfY = 0.09f; c.halfZ = 0.06f;
        c.tint = 0.5f;
        c.sunTint = 0.2f + 0.15f * i;
        clusters.push_back(c);
    }
    return clusters;
}

void testDistribution() {
    const auto clusters = testClusters();
    const auto& corkProfile = BotanicalLeafCatalog::profileFor("quercus-suber");
    const auto& olive = BotanicalLeafCatalog::profileFor("olea-europaea");
    const auto& pine =
        BotanicalLeafCatalog::profileFor("pinus-pinaster");
    const auto a = BotanicalLeafDistribution::sampleClusters(corkProfile, clusters, 1234u);
    const auto b = BotanicalLeafDistribution::sampleClusters(corkProfile, clusters, 1234u);
    const auto other = BotanicalLeafDistribution::sampleClusters(corkProfile, clusters, 999u);
    check(!a.empty(), "leaf distribution generates placements");
    check(a.size() == b.size(), "leaf distribution size deterministic");
    bool identical = a.size() == b.size();
    for (std::size_t i = 0; i < a.size() && identical; ++i) {
        identical = a[i].id == b[i].id &&
                    a[i].position == b[i].position &&
                    a[i].axisX == b[i].axisX &&
                    a[i].axisY == b[i].axisY &&
                    a[i].axisZ == b[i].axisZ &&
                    a[i].scale == b[i].scale;
    }
    check(identical, "leaf placement deterministic for same seed");
    bool seedDiffers = a.size() != other.size();
    if (!seedDiffers) {
        for (std::size_t i = 0; i < a.size(); ++i) {
            if (a[i].id != other[i].id ||
                glm::length(a[i].position - other[i].position) > 1e-5f) {
                seedDiffers = true;
                break;
            }
        }
    }
    check(seedDiffers, "different individual seed changes leaf arrangement");

    // Stable ids/positions under cap and LOD subset (prefix property).
    const auto capped =
        BotanicalLeafDistribution::sampleClusters(corkProfile, clusters, 1234u, 40u);
    check(capped.size() == 40u, "maxLeaves caps distribution");
    bool prefix = true;
    for (std::size_t i = 0; i < capped.size() && i < a.size(); ++i) {
        if (capped[i].id != a[i].id || capped[i].position != a[i].position) {
            prefix = false;
            break;
        }
    }
    check(prefix, "leaf identities/positions stable under cap");
    const auto lod1 =
        BotanicalLeafDistribution::sampleClusters(corkProfile, clusters, 1234u, 0, 1);
    check(!lod1.empty() && lod1.size() < a.size(),
          "LOD reduces leaf count");
    std::set<std::uint32_t> fullIds;
    for (const auto& p : a) fullIds.insert(p.id);
    bool lodSubset = true;
    for (const auto& p : lod1) {
        if (fullIds.count(p.id) == 0u) { lodSubset = false; break; }
    }
    check(lodSubset, "LOD subset preserves leaf identities");

    // Species distribution characteristics.
    const auto oliveOut = BotanicalLeafDistribution::sampleClusters(olive, clusters, 1234u);
    const auto pineOut = BotanicalLeafDistribution::sampleClusters(pine, clusters, 1234u);
    check(oliveOut.size() != pineOut.size() ||
              oliveOut[0].axisX != pineOut[0].axisX,
          "species profiles produce distinct leaf distributions");
    // No degenerate orientations and local attachment within cluster bounds.
    float maxOff = 0.0f;
    std::set<float> yawBuckets;
    for (const auto& p : a) {
        check(std::isfinite(p.scale) && p.scale > 0.0f &&
                  finiteVec(p.position) && finiteVec(p.axisX) &&
                  finiteVec(p.axisY) && finiteVec(p.axisZ),
              "leaf placement finite");
        check(std::fabs(glm::length(p.axisX) - 1.0f) < 1e-3f &&
                  std::fabs(glm::length(p.axisY) - 1.0f) < 1e-3f &&
                  std::fabs(glm::length(p.axisZ) - 1.0f) < 1e-3f,
              "leaf frame orthonormal length");
        check(std::fabs(glm::dot(p.axisX, p.axisY)) < 1e-3f &&
                  std::fabs(glm::dot(p.axisX, p.axisZ)) < 1e-3f &&
                  std::fabs(glm::dot(p.axisY, p.axisZ)) < 1e-3f,
              "leaf frame orthogonal");
        maxOff = std::max(maxOff, std::fabs(p.position.y));
        yawBuckets.insert(std::floor(std::atan2(p.axisX.z, p.axisX.x) * 18.0f /
                                     3.14159265f));
    }
    check(maxOff > 1.0f, "leaves attach at cluster positions");
    check(yawBuckets.size() >= 5, "leaf orientation is not uniform radial");
}

void testPerformance() {
    const auto clusters = testClusters();
    const auto& profile = BotanicalLeafCatalog::profileFor("quercus-suber");
    const auto start = std::chrono::steady_clock::now();
    std::size_t total = 0;
    for (int i = 0; i < 100; ++i) {
        total += BotanicalLeafDistribution::sampleClusters(
            profile, clusters, static_cast<std::uint64_t>(i) + 1u).size();
    }
    const auto end = std::chrono::steady_clock::now();
    const double ms =
        std::chrono::duration<double, std::milli>(end - start).count();
    check(total > 0, "leaf distribution benchmark output");
    std::printf("BENCH leaf distribution: 100 cluster sets (%zu leaves) in %.3f ms\n",
                total, ms);
}

} // namespace

int main() {
    testCatalogAndProfiles();
    testFoliageIntegrationPreservesOtherLayers();
    testDistribution();
    testPerformance();
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
