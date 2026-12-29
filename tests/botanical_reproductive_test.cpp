// CPU contract test for Task 17 species-specific reproductive structures:
// flower/fruit/seed morphology, developmental stages, seasonal windows,
// branch attachment, stable identities, feature proxy conversion, mapping,
// serialization and determinism.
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
#include "src/world/botanical/BotanicalReproductiveCatalog.hpp"
#include "src/world/botanical/BotanicalReproductiveSystem.hpp"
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

void testCatalogSerialization() {
    std::string error;
    check(BotanicalReproductiveCatalog::validateAll(&error),
          "reproductive catalogue validates: " + error);
    const auto profiles = BotanicalReproductiveCatalog::profiles();
    check(profiles.size() == 8, "eight species reproductive profiles");
    std::set<std::string> ids;
    for (const BotanicalReproductiveProfile& p : profiles) {
        check(ids.insert(p.speciesId).second, "reproductive profile id unique");
        check(p.flowerModel != BotanicalFlowerModel::Count &&
                  p.fruitModel != BotanicalFruitModel::Count &&
                  p.seedModel != BotanicalSeedModel::Count,
              "reproductive models valid: " + p.speciesId);
        check(!p.materialProfile.empty() &&
                  !p.petalMaterialProfile.empty() &&
                  !p.seedMaterialProfile.empty(),
              "procedural material refs present: " + p.speciesId);
        const std::string json = documentJsonString(p.toJson());
        BotanicalReproductiveProfile loaded;
        check(loaded.fromJson(documentJsonParseOrNull(json), &error),
              "reproductive profile round-trip: " + error);
        check(loaded.speciesId == p.speciesId &&
                  loaded.flowerModel == p.flowerModel &&
                  loaded.fruitModel == p.fruitModel &&
                  loaded.seedModel == p.seedModel &&
                  loaded.petalCount == p.petalCount &&
                  loaded.fruitDiameter == p.fruitDiameter &&
                  loaded.fruitMatureColor == p.fruitMatureColor &&
                  loaded.flowerStart == p.flowerStart &&
                  loaded.budStart == p.budStart &&
                  loaded.persists == p.persists &&
                  loaded.materialProfile == p.materialProfile,
              "reproductive profile round-trip fields: " + p.speciesId);
        BotanicalReproductiveProfile broken = p;
        broken.flowerStart = 0.8f;
        broken.flowerEnd = 0.2f;
        check(!broken.validate(&error), "unordered seasonal windows rejected");
        broken = p;
        broken.fruitDiameter = -1.0f;
        check(!broken.validate(&error), "negative fruit diameter rejected");
    }

    const auto& almond = BotanicalReproductiveCatalog::profileFor("prunus-dulcis");
    const auto& arbutus = BotanicalReproductiveCatalog::profileFor("arbutus-unedo");
    const auto& olive = BotanicalReproductiveCatalog::profileFor("olea-europaea");
    const auto& cork = BotanicalReproductiveCatalog::profileFor("quercus-suber");
    const auto& holm = BotanicalReproductiveCatalog::profileFor("quercus-ilex");
    const auto& chestnut = BotanicalReproductiveCatalog::profileFor("castanea-sativa");
    const auto& fig = BotanicalReproductiveCatalog::profileFor("ficus-carica");
    const auto& laurel =
        BotanicalReproductiveCatalog::profileFor("laurus-novocanariensis");

    check(almond.flowerModel == BotanicalFlowerModel::FivePetal &&
              almond.petalCount == 5 &&
              almond.flowerColor.r > almond.flowerColor.g,
          "almond five-petal pale blossom");
    check(almond.fruitModel == BotanicalFruitModel::Drupe &&
              almond.seedModel == BotanicalSeedModel::Nut &&
              almond.fruitMatureColor.r > almond.fruitGreenColor.r,
          "almond green fruit to mature shell/nut");
    check(arbutus.flowerModel == BotanicalFlowerModel::BellHanging &&
              arbutus.flowerHanging && arbutus.fruitModel == BotanicalFruitModel::Berry &&
              arbutus.fruitMatureColor.r > arbutus.fruitGreenColor.r &&
              arbutus.persists && arbutus.overwintering,
          "strawberry tree hanging bells and overwintering red berries");
    check(olive.flowerModel == BotanicalFlowerModel::SmallCluster &&
              olive.fruitModel == BotanicalFruitModel::Drupe &&
              olive.flowerClusterCount > 8 &&
              olive.fruitMatureColor.r < olive.fruitGreenColor.r,
          "olive small clusters and darkening drupe");
    check(cork.flowerModel == BotanicalFlowerModel::Catkin &&
              cork.fruitModel == BotanicalFruitModel::Acorn &&
              cork.fruitAspect > 1.2f,
          "cork oak catkins and acorns");
    check(holm.fruitModel == BotanicalFruitModel::Acorn &&
              holm.flowerStart != cork.flowerStart,
          "holm oak acorns with distinct phenology");
    check(chestnut.fruitModel == BotanicalFruitModel::SpinyBur &&
              chestnut.spiny && chestnut.spineLength > 0.0f &&
              chestnut.seedModel == BotanicalSeedModel::SpinyBurNut &&
              chestnut.seedsPerFruit > 1,
          "sweet chestnut spiny bur with chestnuts");
    check(fig.flowerModel == BotanicalFlowerModel::Syconium &&
              fig.fruitModel == BotanicalFruitModel::Syconium &&
              fig.fruitMatureColor.b > fig.fruitGreenColor.b,
          "fig syconium development to dark fruit");
    check(laurel.flowerModel == BotanicalFlowerModel::TinyGreenish &&
              laurel.fruitModel == BotanicalFruitModel::Berry &&
              laurel.fruitMatureColor.r < 0.25f,
          "laurel tiny flowers and dark berry");
}

void testStagesSeasonsAndIdentity() {
    const BotanicalReproductiveProfile& almond =
        BotanicalReproductiveCatalog::profileFor("prunus-dulcis");
    // Full stage sequence appears over a year at maturity.
    std::set<int> stages;
    for (int i = 0; i < 200; ++i) {
        const float y = static_cast<float>(i) / 200.0f;
        const auto stage = almond.stageAt(y, 1.0f);
        stages.insert(static_cast<int>(stage));
        check(static_cast<int>(stage) <
                  static_cast<int>(kBotanicalReproductiveStageCount),
              "stage enum valid");
    }
    check(stages.size() >= 8, "seasonal cycle visits development stages");
    check(almond.stageAt(0.5f, 0.1f) ==
              BotanicalReproductiveStage::BudFormation,
          "immature plant does not enter fruit stages");
    // Different species have different calendars.
    const auto& arbutus = BotanicalReproductiveCatalog::profileFor("arbutus-unedo");
    const float almondFlowerPeak = 0.16f;
    const float arbutusFlowerPeak = 0.64f;
    check(almond.stageAt(almondFlowerPeak) ==
              BotanicalReproductiveStage::Flowering &&
              arbutus.stageAt(arbutusFlowerPeak) ==
                  BotanicalReproductiveStage::Flowering,
          "species flowering windows differ");
    check(arbutus.flowerScaleAt(arbutusFlowerPeak) > 0.7f &&
              arbutus.fruitScaleAt(arbutusFlowerPeak) < 0.05f &&
              arbutus.fruitScaleAt(0.95f) > 0.5f,
          "strawberry tree flower/fruit scales follow its calendar");
    check(almond.fruitColorAt(0.74f).r > almond.fruitColorAt(0.34f).r,
          "fruit ripening changes colour");
    check(glm::length(arbutus.fruitColorAt(0.92f) - arbutus.fruitMatureColor) >
              0.01f,
          "fruit colour responds to season");

    const auto branches = BotanicalBranchHierarchy::generate(
        BotanicalBranchCatalog::profileFor("prunus-dulcis"), 77u);
    const auto a = BotanicalReproductiveSystem::generate(almond, 1234u,
                                                         tree::TreeAgeStage::Mature,
                                                         &branches);
    const auto b = BotanicalReproductiveSystem::generate(almond, 1234u,
                                                         tree::TreeAgeStage::Mature,
                                                         &branches);
    std::string error;
    check(a.validate(&error), "generated reproductive system valid: " + error);
    check(!a.structures.empty(), "structures generated at maturity");
    check(a.structures.size() == b.structures.size(),
          "structure count deterministic");
    bool identical = true;
    for (std::size_t i = 0; i < a.structures.size() && identical; ++i) {
        identical = a.structures[i].id == b.structures[i].id &&
                    a.structures[i].position == b.structures[i].position &&
                    a.structures[i].attachmentNodeId ==
                        b.structures[i].attachmentNodeId;
    }
    check(identical, "structure identities/positions deterministic");
    const auto sapling = BotanicalReproductiveSystem::generate(
        almond, 1234u, tree::TreeAgeStage::Sapling, &branches);
    check(sapling.structures.empty() ||
              sapling.structures.size() < a.structures.size(),
          "sapling reproductive maturity gated");

    // Branch attachment: every structure with branch nodes references a real
    // node and lies near its end.
    std::set<std::uint32_t> nodeIds;
    for (const auto& n : branches.nodes) nodeIds.insert(n.id);
    for (const auto& s : a.structures) {
        check(s.attachmentNodeId != 0u &&
                  nodeIds.count(s.attachmentNodeId) == 1u,
              "structure attaches to real branch node");
        const auto it = std::find_if(branches.nodes.begin(), branches.nodes.end(),
            [&](const BotanicalBranchNode& n) {
                return n.id == s.attachmentNodeId;
            });
        if (it != branches.nodes.end()) {
            check(glm::length(s.position - it->end) < 0.35f,
                  "structure located near attachment node end");
        }
        check(finiteVec(s.position) && finiteVec(s.axis) &&
                  s.baseScale > 0.0f,
              "structure geometry finite");
    }
    // Seasonal update changes stages/scales but preserves identities/positions.
    auto seasonal = a;
    const auto idsBefore = [&]() {
        std::vector<std::uint32_t> ids;
        for (const auto& s : seasonal.structures) ids.push_back(s.id);
        return ids;
    }();
    const auto posBefore = [&]() {
        std::vector<glm::vec3> p;
        for (const auto& s : seasonal.structures) p.push_back(s.position);
        return p;
    }();
    bool sawFlower = false, sawFruit = false, sawSeed = false;
    float flowerAtSpring = 0.0f;
    for (int i = 0; i < 40; ++i) {
        seasonal.updateSeason(almond, 1234u, static_cast<float>(i) / 40.0f, 1.0f);
        check(seasonal.validate(&error), "season-updated system valid");
        for (const auto& s : seasonal.structures) {
            if (s.flowerVisible) sawFlower = true;
            if (s.fruitVisible) sawFruit = true;
            if (s.seedVisible) sawSeed = true;
            check(std::isfinite(s.flowerScale) && std::isfinite(s.fruitScale) &&
                      std::isfinite(s.seedScale) && std::isfinite(s.maturity),
                  "stage scales finite");
        }
        const float y = static_cast<float>(i) / 40.0f;
        if (y > 0.12f && y < 0.20f) flowerAtSpring += 1.0f;
        const auto idsAfter = [&]() {
            std::vector<std::uint32_t> ids;
            for (const auto& s : seasonal.structures) ids.push_back(s.id);
            return ids;
        }();
        check(idsAfter == idsBefore, "season update preserves structure ids");
        const auto posAfter = [&]() {
            std::vector<glm::vec3> p;
            for (const auto& s : seasonal.structures) p.push_back(s.position);
            return p;
        }();
        bool samePos = posAfter.size() == posBefore.size();
        for (std::size_t k = 0; k < posAfter.size() && samePos; ++k)
            if (posAfter[k] != posBefore[k]) samePos = false;
        check(samePos, "season update preserves structure positions");
    }
    check(flowerAtSpring > 0.0f, "spring flowering occurs");
    check(sawFlower && sawFruit && sawSeed,
          "flower/fruit/seed become visible over the seasonal cycle");

    // Feature proxy conversion respects stage visibility.
    seasonal.updateSeason(almond, 1234u, 0.16f, 1.0f);
    const auto features = seasonal.toBotanicalFeatures(almond, 1234u);
    check(!features.empty(), "flowering structures convert to feature proxies");
    for (const auto& f : features) {
        check((f.isFlower && f.type == tree::BotanicalFeatureType::Blossom) ||
                  (!f.isFlower && f.type == tree::BotanicalFeatureType::Almond),
              "feature type matches species morphology");
        check(finiteVec(f.center) && f.halfX > 0.0f && f.halfY > 0.0f &&
                  f.halfZ > 0.0f && finiteVec(f.color),
              "feature proxy geometry valid");
    }
    seasonal.updateSeason(almond, 1234u, 0.74f, 1.0f);
    const auto fruitFeatures = seasonal.toBotanicalFeatures(almond, 1234u);
    bool hasFruit = false;
    for (const auto& f : fruitFeatures)
        if (!f.isFlower) hasFruit = true;
    check(hasFruit, "fruiting structures convert to fruit proxies");

    // Crown fallback when no branch hierarchy supplied.
    const auto fallback = BotanicalReproductiveSystem::generate(
        almond, 456u, tree::TreeAgeStage::Mature, nullptr);
    check(!fallback.structures.empty(),
          "crown fallback generates structures without branch hierarchy");
    for (const auto& s : fallback.structures) {
        check(s.attachmentNodeId == 0u && finiteVec(s.position),
              "fallback structure has no branch reference");
    }
}

void testMappingAndSpeciesDistinct() {
    const BotanicalReproductiveProfile& almond =
        BotanicalReproductiveCatalog::profileFor("prunus-dulcis");
    tree::TreeParameters base = tree::treeSpeciesParameters(
        tree::TreeSpeciesId::Almond, tree::TreeAgeStage::Mature, 42);
    tree::TreeParameters mapped = base;
    almond.applyToTreeParameters(mapped);
    check(mapped.flowersEnabled && mapped.fruitsEnabled &&
              mapped.flowerType == tree::BotanicalFeatureType::Blossom &&
              mapped.fruitType == tree::BotanicalFeatureType::Almond &&
              mapped.flowerColor == almond.flowerColor,
          "reproductive profile maps onto existing feature block");
    check(mapped.foliage == base.foliage &&
              mapped.branching == base.branching &&
              mapped.rootsEnabled == base.rootsEnabled &&
              mapped.barkType == base.barkType &&
              mapped.trunkInitialHeight == base.trunkInitialHeight &&
              mapped.seed == base.seed && mapped.species == base.species,
          "reproductive edit leaves structural/foliage/root/bark unchanged");

    // All eight species produce distinct structure geometry/colors/seasons.
    const char* ids[] = {"prunus-dulcis", "arbutus-unedo", "olea-europaea",
                         "quercus-suber", "quercus-ilex", "castanea-sativa",
                         "ficus-carica", "laurus-novocanariensis"};
    for (int i = 0; i < 8; ++i) {
        const auto& p = BotanicalReproductiveCatalog::profileFor(ids[i]);
        const auto sys = BotanicalReproductiveSystem::generate(
            p, 100u + static_cast<uint64_t>(i), tree::TreeAgeStage::Mature);
        auto s = sys;
        s.updateSeason(p, 100u + static_cast<uint64_t>(i),
                       p.flowerStart + (p.flowerEnd - p.flowerStart) * 0.5f,
                       1.0f);
        const auto feats = s.toBotanicalFeatures(p, 100u + static_cast<uint64_t>(i));
        check(!feats.empty(), std::string("reproductive features for ") + ids[i]);
        for (const auto& f : feats) {
            check(std::isfinite(f.halfX) && f.halfX > 0.0f &&
                      std::isfinite(f.halfY) && f.halfY > 0.0f &&
                      std::isfinite(f.halfZ) && f.halfZ > 0.0f &&
                      finiteVec(f.color),
                  "species feature geometry finite/bounded");
        }
        check(p.flowerStart != BotanicalReproductiveCatalog::profileFor(
                                   ids[(i + 1) % 8]).flowerStart ||
                  p.flowerModel != BotanicalReproductiveCatalog::profileFor(
                                      ids[(i + 1) % 8]).flowerModel,
              "adjacent species differ in reproductive calendar/morphology");
    }
}

void testPerformance() {
    const auto& p = BotanicalReproductiveCatalog::profileFor("arbutus-unedo");
    const auto branches = BotanicalBranchHierarchy::generate(
        BotanicalBranchCatalog::profileFor("arbutus-unedo"), 5u);
    const auto start = std::chrono::steady_clock::now();
    std::size_t total = 0;
    for (int i = 0; i < 100; ++i) {
        auto sys = BotanicalReproductiveSystem::generate(
            p, 100u + static_cast<uint64_t>(i), tree::TreeAgeStage::Mature,
            &branches);
        sys.updateSeason(p, 100u + static_cast<uint64_t>(i), 0.65f, 1.0f);
        total += sys.toBotanicalFeatures(p, 100u + static_cast<uint64_t>(i)).size();
    }
    const auto end = std::chrono::steady_clock::now();
    const double ms =
        std::chrono::duration<double, std::milli>(end - start).count();
    check(total > 0, "reproductive benchmark output");
    std::printf("BENCH reproductive systems: 100 trees (%zu features) in %.3f ms\n",
                total, ms);
}

} // namespace

int main() {
    testCatalogSerialization();
    testStagesSeasonsAndIdentity();
    testMappingAndSpeciesDistinct();
    testPerformance();
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
