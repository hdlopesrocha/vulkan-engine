#include "src/world/botanical/BotanicalGroundCover.hpp"

#include <algorithm>
#include <cmath>

#include "src/world/botanical/BotanicalGroundCatalog.hpp"

namespace {

const std::uint64_t kGroundSeedSalt = 0x9e3779b97f4a7c15ull;

std::uint64_t mix64(std::uint64_t x) {
    x += 0x9e3779b97f4a7c15ull;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
    return x ^ (x >> 31);
}

float hash01(std::uint64_t x) {
    return static_cast<float>((mix64(x) >> 40) & 0xffffffu) / 16777216.0f;
}

std::uint64_t cellKey(int ix, int iz, std::uint32_t species,
                      std::uint64_t seed) {
    return mix64(seed ^
                 (static_cast<std::uint64_t>(static_cast<std::uint32_t>(ix)) *
                      0x9e3779b97f4a7c15ull) ^
                 (static_cast<std::uint64_t>(static_cast<std::uint32_t>(iz)) *
                      0xbf58476d1ce4e5b9ull) ^
                 (static_cast<std::uint64_t>(species) * 0x94d049bb133111ebull));
}

float clumpBoost(float x, float z, float clumpRadius, float strength) {
    const float frequency = 1.0f / std::max(clumpRadius, 0.1f);
    const float n = 0.5f + 0.5f * std::sin(x * frequency * 1.7f +
                                           std::cos(z * frequency * 1.3f) * 2.0f);
    return 1.0f - strength + strength * n;
}

} // namespace

std::vector<BotanicalGroundInstance> BotanicalGroundCover::generateRegion(
    float minX, float minZ, float maxX, float maxZ,
    const BotanicalGroundEnvironment& environment,
    const BotanicalRootTerrain& terrain, std::uint64_t seed,
    float densityScale, float cellSize, int lod) {
    std::vector<BotanicalGroundInstance> out;
    const float cell = std::max(0.15f, cellSize);
    const float density = std::max(0.0f, densityScale);
    if (maxX <= minX || maxZ <= minZ || density <= 0.0f) return out;
    const int ix0 = static_cast<int>(std::floor(minX / cell + 1e-4f));
    const int ix1 = static_cast<int>(std::ceil(maxX / cell - 1e-4f));
    const int iz0 = static_cast<int>(std::floor(minZ / cell + 1e-4f));
    const int iz1 = static_cast<int>(std::ceil(maxZ / cell - 1e-4f));
    const auto profiles = BotanicalGroundCatalog::profiles();
    const std::uint64_t baseSeed = seed != 0u ? seed : 1u;

    std::vector<float> suitability(profiles.size());
    for (std::size_t si = 0; si < profiles.size(); ++si)
        suitability[si] = profiles[si].suitability(environment);

    for (int iz = iz0; iz < iz1; ++iz) {
        for (int ix = ix0; ix < ix1; ++ix) {
            for (std::size_t si = 0; si < profiles.size(); ++si) {
                const BotanicalGroundSpeciesProfile& profile = profiles[si];
                const float s = suitability[si];
                if (s <= 0.01f) continue;
                const std::uint64_t h0 = cellKey(ix, iz,
                                                 static_cast<std::uint32_t>(si),
                                                 baseSeed);
                const float jx = hash01(h0 + 0x11u);
                const float jz = hash01(h0 + 0x29u);
                const float x = (static_cast<float>(ix) + jx) * cell;
                const float z = (static_cast<float>(iz) + jz) * cell;
                // Clumping modulates local occupancy but never leaves the
                // world-cell lattice, keeping chunk boundaries continuous.
                const float clump = clumpBoost(x, z, profile.clumpRadius,
                                               profile.clumpStrength);
                const float probability = std::clamp(
                    s * profile.density * density * clump * 0.85f, 0.0f,
                    0.92f);
                if (hash01(h0 + 0x47u) > probability) continue;
                BotanicalGroundInstance inst;
                inst.id = h0 == 0u ? 1u : h0;
                inst.speciesIndex = static_cast<std::uint32_t>(si);
                inst.category = profile.category;
                const glm::vec3 pos(x, terrain.heightAt(x, z) + 0.002f, z);
                inst.position = pos;
                inst.normal = terrain.normalAt(x, z);
                const float hScale =
                    profile.heightMin +
                    (profile.heightMax - profile.heightMin) * hash01(h0 + 0x5bu);
                inst.scale = std::clamp(hScale / std::max(profile.heightMin, 0.05f),
                                        0.5f, 4.0f);
                inst.rotationYaw = hash01(h0 + 0x6du) * 6.2831853f;
                const auto season = profile.seasonalState(
                    environment.seasonProgress, environment.soilMoisture);
                inst.phenologyScale = season.growthScale;
                inst.dryness = season.dryness;
                inst.flowerVisibility = season.flowerVisibility;
                inst.tint = season.tint;
                inst.lod = std::max(0, lod);
                out.push_back(inst);
            }
        }
    }

    if (lod > 0) {
        std::vector<BotanicalGroundInstance> filtered;
        filtered.reserve(out.size());
        for (const BotanicalGroundInstance& inst : out) {
            bool keep = true;
            if (lod == 1) {
                const bool small = inst.category == BotanicalGroundCategory::Mosses ||
                                   inst.category == BotanicalGroundCategory::Lichens ||
                                   inst.category == BotanicalGroundCategory::Seedlings;
                if (small && (inst.id & 1u) != 0u) keep = false;
            } else {
                keep = inst.category == BotanicalGroundCategory::LowShrubs ||
                       inst.category == BotanicalGroundCategory::Ferns ||
                       inst.category == BotanicalGroundCategory::Litter ||
                       ((inst.id % 5u) == 0u);
            }
            if (keep) filtered.push_back(inst);
        }
        out.swap(filtered);
    }
    // Deterministic order by stable id so chunk assembly order is irrelevant.
    std::sort(out.begin(), out.end(),
              [](const BotanicalGroundInstance& a,
                 const BotanicalGroundInstance& b) { return a.id < b.id; });
    return out;
}

void BotanicalGroundCover::applySeason(
    std::vector<BotanicalGroundInstance>& instances, float yearProgress,
    float soilMoisture) {
    const auto profiles = BotanicalGroundCatalog::profiles();
    for (BotanicalGroundInstance& inst : instances) {
        if (inst.speciesIndex >= profiles.size()) continue;
        const auto state = profiles[inst.speciesIndex].seasonalState(
            yearProgress, soilMoisture);
        inst.phenologyScale = state.growthScale;
        inst.dryness = state.dryness;
        inst.flowerVisibility = state.flowerVisibility;
        inst.tint = state.tint;
    }
}
