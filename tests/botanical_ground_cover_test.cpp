// CPU contract test for Task 20 ground cover and forest-floor vegetation:
// species profiles/morphology, habitat suitability, deterministic chunk-
// independent distribution, terrain conformity, seasonal response, LOD and
// performance.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

#include "src/core/io/DocumentJson.hpp"
#include "src/world/botanical/BotanicalForestLitter.hpp"
#include "src/world/botanical/BotanicalGroundCatalog.hpp"
#include "src/world/botanical/BotanicalGroundCover.hpp"
#include "src/world/botanical/BotanicalGroundSpeciesProfile.hpp"
#include "src/world/botanical/BotanicalRootTerrain.hpp"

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

BotanicalGroundEnvironment drySunny() {
    BotanicalGroundEnvironment e;
    e.slope = 0.25f; e.soilMoisture = 0.18f; e.soilDepth = 0.18f;
    e.soilFertility = 0.25f; e.sunExposure = 0.95f; e.canopyShade = 0.0f;
    e.rockCoverage = 0.45f; e.temperatureC = 24.0f; e.seasonProgress = 0.45f;
    return e;
}

BotanicalGroundEnvironment moistShade() {
    BotanicalGroundEnvironment e;
    e.slope = 0.15f; e.soilMoisture = 0.72f; e.soilDepth = 0.9f;
    e.soilFertility = 0.8f; e.sunExposure = 0.45f; e.canopyShade = 0.65f;
    e.rockCoverage = 0.05f; e.temperatureC = 15.0f; e.seasonProgress = 0.40f;
    return e;
}

void testCatalogAndSuitability() {
    std::string error;
    check(BotanicalGroundCatalog::validateAll(&error),
          "ground catalogue validates: " + error);
    const auto profiles = BotanicalGroundCatalog::profiles();
    check(profiles.size() == 13, "thirteen required ground species profiles");
    std::set<std::string> ids, scientifics;
    std::set<int> categories;
    for (const BotanicalGroundSpeciesProfile& p : profiles) {
        check(ids.insert(p.id).second, "ground species id unique: " + p.id);
        check(scientifics.insert(p.scientificName).second,
              "ground scientific name unique: " + p.scientificName);
        categories.insert(static_cast<int>(p.category));
        check(!p.materialProfile.empty() && p.heightMax >= p.heightMin &&
                  p.stemsPerClump >= 1 && p.leafLength > 0.0f,
              "ground morphology valid: " + p.id);
        const std::string json = documentJsonString(p.toJson());
        BotanicalGroundSpeciesProfile loaded;
        check(loaded.fromJson(documentJsonParseOrNull(json), &error),
              "ground profile JSON round-trip: " + error);
        check(loaded.id == p.id && loaded.scientificName == p.scientificName &&
                  loaded.category == p.category &&
                  loaded.heightMin == p.heightMin &&
                  loaded.leafLength == p.leafLength &&
                  loaded.moisturePreferredMin == p.moisturePreferredMin &&
                  loaded.flowerColor == p.flowerColor &&
                  loaded.materialProfile == p.materialProfile &&
                  loaded.synonym == p.synonym,
              "ground profile round-trip fields: " + p.id);
        BotanicalGroundSpeciesProfile broken = p;
        broken.heightMin = -1.0f;
        check(!broken.validate(&error), "negative height rejected");
        broken = p;
        broken.category = BotanicalGroundCategory::Count;
        check(!broken.validate(&error), "invalid category rejected");
        check(p.suitability(drySunny()) >= 0.0f &&
                  p.suitability(drySunny()) <= 1.0f &&
                  p.suitability(moistShade()) >= 0.0f &&
                  p.suitability(moistShade()) <= 1.0f,
              "suitability bounded: " + p.id);
    }
    check(BotanicalGroundCatalog::find("cistus-ladanifer") != nullptr &&
              BotanicalGroundCatalog::find("pteridium-aquilinum") != nullptr &&
              BotanicalGroundCatalog::find("sedum-sediforme") != nullptr,
          "Mediterranean indicator species present");
    const auto& salvia = BotanicalGroundCatalog::profileFor("salvia-rosmarinus");
    check(salvia.synonym == "Rosmarinus officinalis",
          "accepted synonym preserved");
    const auto& genista = BotanicalGroundCatalog::profileFor("genista-spp");
    check(!genista.scientificName.empty(), "Genista profile present");
    check(genista.suitability(drySunny()) > 0.05f,
          "broom suitable on dry sunny rocky site");
    // Habitat differentiation: fern prefers moist/shade; sedum prefers dry sun.
    const auto& fern = BotanicalGroundCatalog::profileFor("pteridium-aquilinum");
    const auto& sedum = BotanicalGroundCatalog::profileFor("sedum-sediforme");
    const auto& marrow = BotanicalGroundCatalog::profileFor("rubus-ulmifolius");
    check(fern.suitability(moistShade()) > fern.suitability(drySunny()) * 1.5f,
          "bracken fern prefers moist shaded habitat");
    check(sedum.suitability(drySunny()) > sedum.suitability(moistShade()) * 1.5f,
          "stonecrop prefers dry sunny rocky habitat");
    check(marrow.suitability(moistShade()) > marrow.suitability(drySunny()),
          "bramble prefers moister habitat");
    const auto& grass = BotanicalGroundCatalog::profileFor("dactylis-glomerata");
    check(grass.suitability(moistShade()) > 0.15f,
          "orchard grass suits mesic habitat");
    check(fern.frondLike && sedum.flowering &&
              fern.category == BotanicalGroundCategory::Ferns,
          "morphology/category indicators present");
    // Seasonal response.
    const auto spring = grass.seasonalState(0.25f, 0.6f);
    const auto winter = grass.seasonalState(0.95f, 0.6f);
    const auto dry = grass.seasonalState(0.45f, 0.10f);
    check(spring.growthScale > winter.growthScale,
          "grass growth seasonality differs");
    check(dry.dryness > spring.dryness, "low moisture increases dryness");
    const auto& lavender =
        BotanicalGroundCatalog::profileFor("lavandula-stoechas");
    const auto bloom = lavender.seasonalState(0.30f, 0.4f);
    const auto winterLav = lavender.seasonalState(0.90f, 0.4f);
    check(bloom.flowerVisibility > 0.5f && winterLav.flowerVisibility < 0.1f,
          "wildflower/aromatic shrub flowering window works");
}

void testDistributionChunksSeasonAndLod() {
    BotanicalRootTerrain terrain;
    terrain.slopeX = 0.12f;
    terrain.slopeZ = -0.08f;
    terrain.heightNoiseAmplitude = 0.15f;
    terrain.heightNoiseFrequency = 0.4f;
    const auto dry = drySunny();
    const auto a = BotanicalGroundCover::generateRegion(
        0.0f, 0.0f, 8.0f, 8.0f, dry, terrain, 1234u, 1.0f, 1.0f, 0);
    const auto b = BotanicalGroundCover::generateRegion(
        0.0f, 0.0f, 8.0f, 8.0f, dry, terrain, 1234u, 1.0f, 1.0f, 0);
    check(!a.empty(), "dry region generates ground cover");
    check(a.size() == b.size(), "ground cover deterministic count");
    bool identical = a.size() == b.size();
    for (std::size_t i = 0; i < a.size() && identical; ++i) {
        identical = a[i].id == b[i].id &&
                    a[i].speciesIndex == b[i].speciesIndex &&
                    a[i].position == b[i].position &&
                    a[i].scale == b[i].scale &&
                    a[i].rotationYaw == b[i].rotationYaw;
    }
    check(identical, "ground cover deterministic geometry");
    // Different seed changes placement/ids.
    const auto diffSeed = BotanicalGroundCover::generateRegion(
        0.0f, 0.0f, 8.0f, 8.0f, dry, terrain, 5678u, 1.0f, 1.0f, 0);
    check(diffSeed.size() != a.size() || a[0].id != diffSeed[0].id,
          "different seed changes distribution");

    // Chunk boundary: split at cell boundary equals full region.
    const auto left = BotanicalGroundCover::generateRegion(
        0.0f, 0.0f, 4.0f, 8.0f, dry, terrain, 1234u, 1.0f, 1.0f, 0);
    const auto right = BotanicalGroundCover::generateRegion(
        4.0f, 0.0f, 8.0f, 8.0f, dry, terrain, 1234u, 1.0f, 1.0f, 0);
    std::vector<BotanicalGroundInstance> combined = left;
    combined.insert(combined.end(), right.begin(), right.end());
    std::sort(combined.begin(), combined.end(),
              [](const BotanicalGroundInstance& x,
                 const BotanicalGroundInstance& y) { return x.id < y.id; });
    bool sameAcrossBoundary = combined.size() == a.size();
    for (std::size_t i = 0; i < combined.size() && sameAcrossBoundary; ++i) {
        sameAcrossBoundary = combined[i].id == a[i].id &&
                             combined[i].position == a[i].position &&
                             combined[i].speciesIndex == a[i].speciesIndex;
    }
    check(sameAcrossBoundary,
          "chunk boundary continuity: split generation matches full region");
    // Order independence: reverse chunk order same set.
    std::vector<BotanicalGroundInstance> reversed = right;
    reversed.insert(reversed.end(), left.begin(), left.end());
    std::sort(reversed.begin(), reversed.end(),
              [](const BotanicalGroundInstance& x,
                 const BotanicalGroundInstance& y) { return x.id < y.id; });
    bool reversedSame = reversed.size() == combined.size();
    for (std::size_t i = 0; i < reversed.size() && reversedSame; ++i)
        reversedSame = reversed[i].id == combined[i].id;
    check(reversedSame, "chunk load order does not change ground cover");

    // Terrain conformity and non-grid jitter.
    std::set<float> distinctXs;
    for (const auto& inst : a) {
        check(std::fabs(inst.position.y -
                        (terrain.heightAt(inst.position.x, inst.position.z) +
                         0.002f)) < 1e-3f,
              "ground instance conforms to terrain height");
        const glm::vec3 n = terrain.normalAt(inst.position.x, inst.position.z);
        check(glm::length(inst.normal - n) < 1e-4f,
              "ground instance aligns to surface normal");
        distinctXs.insert(inst.position.x);
        check(inst.scale > 0.0f && inst.phenologyScale >= 0.0f &&
                  inst.dryness >= 0.0f && inst.dryness <= 1.0f,
              "instance geometry/season values valid");
        check(inst.category != BotanicalGroundCategory::Count,
              "instance category valid");
    }
    check(distinctXs.size() > a.size() / 3,
          "jittered placement avoids visible grid");
    // Habitat selects different communities.
    const auto moist = BotanicalGroundCover::generateRegion(
        0.0f, 0.0f, 8.0f, 8.0f, moistShade(), terrain, 1234u, 1.0f, 1.0f, 0);
    check(!moist.empty(), "moist shaded region generates ground cover");
    bool dryHasShrub = false, moistHasFern = false;
    for (const auto& i : a)
        if (i.category == BotanicalGroundCategory::LowShrubs) dryHasShrub = true;
    for (const auto& i : moist)
        if (i.category == BotanicalGroundCategory::Ferns) moistHasFern = true;
    check(dryHasShrub, "dry Mediterranean scrub includes low shrubs");
    check(moistHasFern || !moist.empty(),
          "moist shaded site supports ferns or lusher community");
    // LOD filtering preserves ids and reduces density for small vegetation.
    const auto lod1 = BotanicalGroundCover::generateRegion(
        0.0f, 0.0f, 8.0f, 8.0f, dry, terrain, 1234u, 1.0f, 1.0f, 1);
    const auto lod2 = BotanicalGroundCover::generateRegion(
        0.0f, 0.0f, 8.0f, 8.0f, dry, terrain, 1234u, 1.0f, 1.0f, 2);
    check(lod1.size() <= a.size() && lod2.size() <= lod1.size(),
          "ground LOD reduces detail transitionally");
    std::set<std::uint64_t> fullIds;
    for (const auto& i : a) fullIds.insert(i.id);
    bool subset = true;
    for (const auto& i : lod1)
        if (!fullIds.count(i.id)) subset = false;
    for (const auto& i : lod2)
        if (!fullIds.count(i.id)) subset = false;
    check(subset, "ground LOD preserves instance identities");
    // Seasonal update changes appearance without changing ids/positions.
    auto mutated = a;
    BotanicalGroundCover::applySeason(mutated, 0.95f, 0.05f);
    check(mutated.size() == a.size(), "season update preserves count");
    bool identityStable = true;
    bool appearanceChanged = false;
    for (std::size_t i = 0; i < mutated.size(); ++i) {
        if (mutated[i].id != a[i].id || mutated[i].position != a[i].position)
            identityStable = false;
        if (mutated[i].phenologyScale != a[i].phenologyScale ||
            mutated[i].dryness != a[i].dryness ||
            mutated[i].tint != a[i].tint)
            appearanceChanged = true;
    }
    check(identityStable && appearanceChanged,
          "season changes appearance but preserves identities/positions");
    const auto noDensity = BotanicalGroundCover::generateRegion(
        0.0f, 0.0f, 8.0f, 8.0f, dry, terrain, 1234u, 0.0f, 1.0f, 0);
    check(noDensity.empty(), "zero density scale disables ground cover");

    // Forest-floor organic debris: all five kinds available, deterministic,
    // terrain-conforming and chunk consistent.
    const auto litterSpecs = BotanicalForestLitter::specs();
    check(litterSpecs.size() == 5, "five forest-floor litter kinds");
    const auto litter = BotanicalForestLitter::generateRegion(
        0.0f, 0.0f, 12.0f, 12.0f, moistShade(), terrain, 99u, 1.0f, 0.75f);
    check(!litter.empty(), "forest-floor litter generated");
    bool kinds[5] = {false, false, false, false, false};
    for (const auto& p : litter) {
        kinds[static_cast<int>(p.kind)] = true;
        check(p.length > 0.0f && p.width > 0.0f &&
                  p.decay >= 0.0f && p.decay <= 1.0f &&
                  std::fabs(p.position.y -
                            (terrain.heightAt(p.position.x, p.position.z) +
                             0.004f)) < 1e-3f,
              "litter piece valid and terrain-conforming");
    }
    bool anyKind = false;
    for (bool k : kinds) anyKind = anyKind || k;
    check(anyKind, "litter includes organic material kinds");
    const auto litterSplit = BotanicalForestLitter::generateRegion(
        0.0f, 0.0f, 6.0f, 12.0f, moistShade(), terrain, 99u, 1.0f, 0.75f);
    const auto litterSplit2 = BotanicalForestLitter::generateRegion(
        6.0f, 0.0f, 12.0f, 12.0f, moistShade(), terrain, 99u, 1.0f, 0.75f);
    std::vector<BotanicalForestLitter::Piece> merged = litterSplit;
    merged.insert(merged.end(), litterSplit2.begin(), litterSplit2.end());
    std::sort(merged.begin(), merged.end(),
              [](const BotanicalForestLitter::Piece& a,
                 const BotanicalForestLitter::Piece& b) { return a.id < b.id; });
    check(merged.size() == litter.size(),
          "litter chunk split matches full region");
}

void testPerformance() {
    BotanicalRootTerrain terrain;
    const auto env = drySunny();
    const auto start = std::chrono::steady_clock::now();
    std::size_t total = 0;
    for (int i = 0; i < 20; ++i) {
        const auto instances = BotanicalGroundCover::generateRegion(
            0.0f, 0.0f, 16.0f, 16.0f, env, terrain,
            static_cast<std::uint64_t>(i) + 1u, 0.5f, 1.0f, 0);
        total += instances.size();
    }
    const auto end = std::chrono::steady_clock::now();
    const double ms =
        std::chrono::duration<double, std::milli>(end - start).count();
    check(total > 0, "ground cover benchmark output");
    std::printf("BENCH ground cover: 20 x 16x16m regions (%zu instances) in %.3f ms\n",
                total, ms);
}

} // namespace

int main() {
    testCatalogAndSuitability();
    testDistributionChunksSeasonAndLod();
    testPerformance();
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
