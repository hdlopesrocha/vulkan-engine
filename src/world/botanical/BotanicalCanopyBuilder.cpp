#include "src/world/botanical/BotanicalCanopyBuilder.hpp"

#include <algorithm>
#include <cmath>
#include <functional>

#include "src/world/botanical/BotanicalLeafCatalog.hpp"
#include "src/world/trees/TreeSeason.hpp"
#include "src/world/trees/species/TreeSpeciesRegistry.hpp"

namespace {

std::uint64_t splitMix(std::uint64_t x) {
    x += 0x9e3779b97f4a7c15ull;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
    return x ^ (x >> 31);
}

const BotanicalLeafProfile* leafForId(const std::string& speciesId) {
    if (const BotanicalLeafProfile* p = BotanicalLeafCatalog::find(speciesId))
        return p;
    // Fall back by matching scientific-name-derived TreeSpeciesId aliases.
    if (speciesId == "pinus-pinea")
        return BotanicalLeafCatalog::find("pinus-pinea");
    return nullptr;
}

} // namespace

BotanicalCanopyDescriptor BotanicalCanopyBuilder::describeSpecies(
    const std::string& speciesId, const glm::vec3& center,
    float heightMeters, BotanicalLodLevel lod, float seasonProgress,
    std::uint64_t seed) {
    BotanicalCanopyDescriptor d;
    d.speciesId = speciesId;
    d.lod = lod;
    d.center = center;
    d.height = std::max(0.5f, heightMeters);
    d.seed = seed != 0u ? seed : splitMix(static_cast<std::uint64_t>(
                                             std::hash<std::string>{}(speciesId)));
    const BotanicalLeafProfile* leaf = leafForId(speciesId);
    if (!leaf) {
        // Ground/unknown species fall back to a compact broadleaf descriptor.
        d.crownRadius = d.height * 0.28f;
        d.crownHeight = d.height * 0.42f;
        d.crownDensity = 0.55f;
        d.densityConservation = 1.0f;
        return d;
    }
    const float aspect = std::clamp(leaf->width / std::max(leaf->length, 1e-4f),
                                    0.08f, 1.4f);
    const bool needle = leaf->shape == BotanicalLeafShape::Needle;
    const bool scale = leaf->shape == BotanicalLeafShape::Scale;
    d.coniferWeight = needle ? 1.0f : 0.0f;
    d.scaleLeafWeight = scale ? 1.0f : 0.0f;
    if (needle || scale) {
        // Conifers: taller narrower crowns; pines broader umbrella at top,
        // cypress columnar, juniper irregular compact.
        d.crownRadius = d.height * (scale ? 0.12f : 0.24f);
        d.crownHeight = d.height * (scale ? 0.78f : 0.62f);
        d.crownDensity = std::clamp(leaf->clusterDensity * 1.05f, 0.35f, 0.95f);
    } else {
        d.crownRadius = d.height * (0.26f + 0.12f * aspect);
        d.crownHeight = d.height * (0.42f + 0.12f * aspect);
        d.crownDensity = std::clamp(leaf->clusterDensity, 0.35f, 0.95f);
    }
    d.crownIrregularity = std::clamp(leaf->shapeVariation + leaf->droop * 0.2f,
                                     0.05f, 0.75f);
    const float y = seasonProgress - std::floor(seasonProgress);
    const tree::TreeSeason season =
        y < 0.25f ? tree::TreeSeason::Spring
        : y < 0.55f ? tree::TreeSeason::Summer
        : y < 0.80f ? tree::TreeSeason::Autumn
                    : tree::TreeSeason::Winter;
    d.crownColor = leaf->colorAt(y, season, 0.0f);
    d.seasonalColor = leaf->autumnColor;
    const float lodScale = lod == BotanicalLodLevel::Near ? 1.0f
                           : lod == BotanicalLodLevel::Intermediate ? 0.85f
                           : lod == BotanicalLodLevel::Far ? 0.72f
                                                           : 0.55f;
    d.opacity = std::clamp(d.crownDensity * lodScale, 0.15f, 0.98f);
    d.densityConservation = 1.0f;
    return d;
}

BotanicalForestPatch BotanicalCanopyBuilder::describeCommunity(
    const BotanicalCommunitySample& community, int chunkX, int chunkZ,
    const glm::vec3& chunkCenter, float extent, float seasonProgress,
    std::uint64_t seed) {
    BotanicalForestPatch p;
    p.chunkX = chunkX;
    p.chunkZ = chunkZ;
    p.center = chunkCenter;
    p.extent = std::max(1.0f, extent);
    p.biome = community.dominantBiome;
    p.lod = BotanicalLodLevel::VeryFar;
    p.speciesCount = community.speciesRichness;
    p.canopyCoverage = community.canopyCoverage;
    p.treeDensity = community.stratumDensity[0] + community.stratumDensity[1];
    p.opacity = std::clamp(0.35f + 0.65f * community.canopyCoverage, 0.15f, 0.95f);
    int picked = 0;
    float heightSum = 0.0f;
    float heightWeight = 0.0f;
    for (const auto& sp : community.species) {
        if (sp.stratum != BotanicalStratum::Canopy &&
            sp.stratum != BotanicalStratum::Subcanopy)
            continue;
        if (picked == 0) p.dominantSpecies = sp.speciesId;
        else if (picked == 1) p.secondarySpecies = sp.speciesId;
        else if (picked == 2) p.tertiarySpecies = sp.speciesId;
        if (picked < 3) {
            heightSum += 10.0f * sp.density;
            heightWeight += sp.density;
            ++picked;
        }
    }
    if (picked == 0 && !community.species.empty()) {
        p.dominantSpecies = community.species.front().speciesId;
        p.secondarySpecies = community.species.front().speciesId;
        heightSum = 1.0f * community.species.front().density;
        heightWeight = community.species.front().density;
    }
    p.meanHeight = heightWeight > 1e-6f ? heightSum / heightWeight : 8.0f;
    const BotanicalCanopyDescriptor desc = describeSpecies(
        p.dominantSpecies, chunkCenter, std::max(4.0f, p.meanHeight),
        BotanicalLodLevel::VeryFar, seasonProgress, seed ^ 0x55u);
    p.dominantColor = desc.crownColor;
    p.seasonalColor = desc.seasonalColor;
    p.meanHeight = desc.height;
    p.contentHash = splitMix(seed ^
                             (static_cast<std::uint64_t>(static_cast<std::uint32_t>(chunkX)) *
                                  0x9e3779b97f4a7c15ull) ^
                             (static_cast<std::uint64_t>(static_cast<std::uint32_t>(chunkZ)) *
                                  0xbf58476d1ce4e5b9ull) ^
                             static_cast<std::uint64_t>(p.biome) * 131ull);
    return p;
}
