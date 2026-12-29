#include "src/world/botanical/BotanicalForestLitter.hpp"

#include <algorithm>
#include <cmath>

namespace {

std::uint64_t mix64(std::uint64_t x) {
    x += 0x9e3779b97f4a7c15ull;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
    return x ^ (x >> 31);
}

float hash01(std::uint64_t x) {
    return static_cast<float>((mix64(x) >> 40) & 0xffffffu) / 16777216.0f;
}

} // namespace

std::vector<BotanicalForestLitter::Spec> BotanicalForestLitter::specs() {
    std::vector<Spec> out;
    Spec leaf; leaf.kind = Kind::Leaf; leaf.name = "Fallen broadleaf";
    leaf.lengthMin = 0.05f; leaf.lengthMax = 0.11f; leaf.width = 0.035f;
    leaf.dryColor = {0.40f, 0.27f, 0.13f}; leaf.freshColor = {0.46f, 0.34f, 0.14f};
    leaf.decayRate = 0.35f; out.push_back(leaf);
    Spec needle; needle.kind = Kind::Needle; needle.name = "Pine needle";
    needle.lengthMin = 0.07f; needle.lengthMax = 0.16f; needle.width = 0.006f;
    needle.dryColor = {0.42f, 0.31f, 0.16f}; needle.freshColor = {0.48f, 0.38f, 0.18f};
    needle.decayRate = 0.30f; out.push_back(needle);
    Spec twig; twig.kind = Kind::Twig; twig.name = "Fallen twig";
    twig.lengthMin = 0.10f; twig.lengthMax = 0.32f; twig.width = 0.018f;
    twig.dryColor = {0.30f, 0.23f, 0.15f}; twig.freshColor = {0.34f, 0.26f, 0.17f};
    twig.decayRate = 0.20f; out.push_back(twig);
    Spec bark; bark.kind = Kind::BarkFragment; bark.name = "Bark fragment";
    bark.lengthMin = 0.04f; bark.lengthMax = 0.12f; bark.width = 0.025f;
    bark.dryColor = {0.32f, 0.26f, 0.20f}; bark.freshColor = {0.38f, 0.29f, 0.21f};
    bark.decayRate = 0.25f; out.push_back(bark);
    Spec cone; cone.kind = Kind::Cone; cone.name = "Fallen cone";
    cone.lengthMin = 0.045f; cone.lengthMax = 0.09f; cone.width = 0.03f;
    cone.dryColor = {0.35f, 0.24f, 0.12f}; cone.freshColor = {0.40f, 0.28f, 0.14f};
    cone.decayRate = 0.18f; out.push_back(cone);
    return out;
}

std::vector<BotanicalForestLitter::Piece> BotanicalForestLitter::generateRegion(
    float minX, float minZ, float maxX, float maxZ,
    const BotanicalGroundEnvironment& environment,
    const BotanicalRootTerrain& terrain, std::uint64_t seed, float density,
    float cellSize) {
    std::vector<Piece> out;
    const float cell = std::max(0.25f, cellSize);
    const float dens = std::max(0.0f, density);
    if (maxX <= minX || maxZ <= minZ || dens <= 0.0f) return out;
    const bool coniferDominant = environment.canopyShade > 0.35f &&
                                 environment.soilMoisture < 0.55f &&
                                 environment.rockCoverage > 0.15f;
    const int ix0 = static_cast<int>(std::floor(minX / cell + 1e-4f));
    const int ix1 = static_cast<int>(std::ceil(maxX / cell - 1e-4f));
    const int iz0 = static_cast<int>(std::floor(minZ / cell + 1e-4f));
    const int iz1 = static_cast<int>(std::ceil(maxZ / cell - 1e-4f));
    const auto catalog = specs();
    const std::uint64_t baseSeed = seed != 0u ? seed : 1u;
    for (int iz = iz0; iz < iz1; ++iz) {
        for (int ix = ix0; ix < ix1; ++ix) {
            const std::uint64_t key = mix64(
                baseSeed ^ (static_cast<std::uint64_t>(
                                static_cast<std::uint32_t>(ix)) *
                            0x9e3779b97f4a7c15ull) ^
                (static_cast<std::uint64_t>(static_cast<std::uint32_t>(iz)) *
                 0xbf58476d1ce4e5b9ull));
            const float pick = hash01(key + 1u);
            // Canopy cover and disturbance govern litter density.
            const float cover = 0.25f + 0.55f * environment.canopyShade +
                                0.20f * environment.soilMoisture;
            if (hash01(key + 2u) > std::clamp(cover * dens, 0.0f, 0.95f))
                continue;
            const float x = (static_cast<float>(ix) + hash01(key + 3u)) * cell;
            const float z = (static_cast<float>(iz) + hash01(key + 4u)) * cell;
            int kindIndex = 0;
            if (coniferDominant) {
                kindIndex = pick < 0.55f ? 1 : (pick < 0.70f ? 4 : (pick < 0.84f ? 2 : (pick < 0.94f ? 3 : 0)));
            } else {
                kindIndex = pick < 0.48f ? 0 : (pick < 0.65f ? 2 : (pick < 0.82f ? 3 : (pick < 0.93f ? 1 : 4)));
            }
            const Spec& spec = catalog[static_cast<std::size_t>(kindIndex)];
            Piece p;
            p.id = key == 0u ? 1u : key;
            p.kind = spec.kind;
            p.position = glm::vec3(x, terrain.heightAt(x, z) + 0.004f, z);
            p.normal = terrain.normalAt(x, z);
            p.length = spec.lengthMin +
                       (spec.lengthMax - spec.lengthMin) * hash01(key + 5u);
            p.width = spec.width * (0.8f + 0.4f * hash01(key + 6u));
            p.yaw = hash01(key + 7u) * 6.2831853f;
            p.decay = std::clamp(hash01(key + 8u) * spec.decayRate *
                                     (0.5f + environment.soilMoisture),
                                 0.0f, 1.0f);
            p.color = glm::mix(spec.freshColor, spec.dryColor,
                               std::clamp(p.decay + 0.35f, 0.0f, 1.0f));
            out.push_back(p);
        }
    }
    std::sort(out.begin(), out.end(),
              [](const Piece& a, const Piece& b) { return a.id < b.id; });
    return out;
}
