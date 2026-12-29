#include "src/world/ecology/EcologicalDebugMap.hpp"

#include <algorithm>
#include <cmath>

#include "src/world/ecology/EcologicalWorld.hpp"

namespace {
std::uint32_t pack(float r, float g, float b) {
    auto c = [](float v) {
        return static_cast<std::uint32_t>(
            std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f);
    };
    return c(r) | (c(g) << 8u) | (c(b) << 16u) | 0xff000000u;
}
std::uint32_t heat(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return pack(std::min(1.0f, t * 2.0f),
                std::min(1.0f, std::abs(t - 0.5f) * 2.0f),
                std::min(1.0f, (1.0f - t) * 2.0f));
}
std::uint32_t speciesColor(std::uint8_t species) {
    static constexpr float colors[12][3] = {
        {0.32f, 0.48f, 0.24f}, {0.20f, 0.50f, 0.18f}, {0.16f, 0.38f, 0.26f},
        {0.42f, 0.62f, 0.28f}, {0.36f, 0.48f, 0.34f}, {0.28f, 0.42f, 0.20f},
        {0.52f, 0.48f, 0.24f}, {0.64f, 0.62f, 0.30f}, {0.24f, 0.56f, 0.50f},
        {0.18f, 0.54f, 0.24f}, {0.26f, 0.44f, 0.18f}, {0.48f, 0.38f, 0.42f},
    };
    const int i = std::clamp(static_cast<int>(species), 0, 11);
    return pack(colors[i][0], colors[i][1], colors[i][2]);
}
} // namespace

bool EcologicalDebugMap::render(const EcologicalWorld& world,
                                EcologicalDebugChannel channel,
                                int resolution,
                                std::vector<std::uint32_t>& rgbaPixels) {
    rgbaPixels.clear();
    if (!world.valid()) return false;
    const int size = std::clamp(resolution, 8, 1024);
    const glm::vec3 mn = world.bounds().getMin();
    const glm::vec3 mx = world.bounds().getMax();
    const float width = std::max(1.0f, mx.x - mn.x);
    const float depth = std::max(1.0f, mx.z - mn.z);
    rgbaPixels.resize(static_cast<std::size_t>(size) *
                      static_cast<std::size_t>(size));
    const float maxBiomass = std::max(1.0f, world.peakBiomassKgPerCell());
    const float maxDeadwood = std::max(1.0f, world.peakDeadwoodKgPerCell());
    const float maxSeed = std::max(0.01f, world.peakSeedBankPerCell());
    for (int row = 0; row < size; ++row) {
        const float z = mn.z + depth * (static_cast<float>(row) + 0.5f) /
                                     static_cast<float>(size);
        for (int col = 0; col < size; ++col) {
            const float x = mn.x + width * (static_cast<float>(col) + 0.5f) /
                                         static_cast<float>(size);
            ;
            EcologicalSample s;
            std::uint32_t color = pack(0.05f, 0.06f, 0.07f);
            if (world.sample(x, z, s) && s.valid) {
                switch (channel) {
                    case EcologicalDebugChannel::SpeciesDistribution:
                        color = s.dominantSpecies < 12u
                            ? speciesColor(s.dominantSpecies)
                            : pack(0.20f, 0.22f, 0.24f);
                        if (s.totalBiomassKg <= 0.001f)
                            color = pack(0.16f, 0.15f, 0.13f);
                        break;
                    case EcologicalDebugChannel::VegetationAge: {
                        const float age = std::clamp(
                            s.meanAgeYears / 120.0f, 0.0f, 1.0f);
                        color = heat(age);
                        break;
                    }
                    case EcologicalDebugChannel::Biomass:
                        color = heat(std::clamp(s.totalBiomassKg / maxBiomass,
                                               0.0f, 1.0f));
                        break;
                    case EcologicalDebugChannel::HealthStress: {
                        const float h = std::clamp(s.meanHealth, 0.0f, 1.0f);
                        color = pack(1.0f - h, h, 0.25f);
                        break;
                    }
                    case EcologicalDebugChannel::CanopyDensity:
                        color = heat(std::clamp(s.canopyCoverage, 0.0f, 1.0f));
                        break;
                    case EcologicalDebugChannel::Regeneration:
                        color = heat(std::clamp(s.regenerationDensity /
                                                   std::max(0.05f, s.organismCount +
                                                                       s.cohortPopulation +
                                                                       1.0f),
                                               0.0f, 1.0f));
                        break;
                    case EcologicalDebugChannel::Mortality:
                        color = heat(std::clamp(
                            (s.mortalityRate * 5.0f +
                             (s.deadOrganismCount > 0u ? 0.35f : 0.0f)) /
                                2.0f,
                            0.0f, 1.0f));
                        break;
                    case EcologicalDebugChannel::Succession:
                        color = heat(std::clamp(s.successionProgress / 5.0f,
                                                0.0f, 1.0f));
                        break;
                    case EcologicalDebugChannel::Biodiversity:
                        color = heat(std::clamp(s.biodiversity, 0.0f, 1.0f));
                        break;
                    case EcologicalDebugChannel::DeadwoodLitter:
                        color = heat(std::clamp(
                            (s.deadwoodKg + 0.5f * s.litterKg) /
                                std::max(1.0f, maxDeadwood),
                            0.0f, 1.0f));
                        break;
                    case EcologicalDebugChannel::SeedBank:
                        color = heat(std::clamp(s.seedBank / maxSeed, 0.0f,
                                                1.0f));
                        break;
                    case EcologicalDebugChannel::Representation: {
                        const int r = std::clamp(
                            static_cast<int>(s.representation), 0, 2);
                        color = r == 0 ? pack(0.20f, 0.55f, 0.85f)
                              : r == 1 ? pack(0.30f, 0.70f, 0.35f)
                                       : pack(0.70f, 0.55f, 0.25f);
                        break;
                    }
                    default:
                        break;
                }
            }
            rgbaPixels[static_cast<std::size_t>(row) *
                           static_cast<std::size_t>(size) +
                       static_cast<std::size_t>(col)] = color;
        }
    }
    return true;
}
