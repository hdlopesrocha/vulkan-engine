#include "src/world/insects/InsectDebugMap.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

#include "src/world/insects/InsectColony.hpp"
#include "src/world/insects/InsectIndividual.hpp"
#include "src/world/insects/InsectSample.hpp"
#include "src/world/insects/InsectEcologyWorld.hpp"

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
void plot(std::vector<std::uint32_t>& pixels, int size, int col, int row,
          std::uint32_t color) {
    if (col < 0 || row < 0 || col >= size || row >= size) return;
    pixels[static_cast<std::size_t>(row) * static_cast<std::size_t>(size) +
           static_cast<std::size_t>(col)] = color;
}
} // namespace

bool InsectDebugMap::render(const InsectEcologyWorld& world,
                            InsectDebugChannel channel, int resolution,
                            std::vector<std::uint32_t>& rgbaPixels) {
    rgbaPixels.clear();
    if (!world.valid()) return false;
    const int size = std::clamp(resolution, 8, 1024);
    const glm::vec3 mn = world.bounds().getMin();
    const glm::vec3 mx = world.bounds().getMax();
    const float width = std::max(1.0f, mx.x - mn.x);
    const float depth = std::max(1.0f, mx.z - mn.z);
    const std::size_t pixelCount = static_cast<std::size_t>(size) *
                                   static_cast<std::size_t>(size);
    std::vector<InsectSample> samples(pixelCount);
    std::vector<float> values(pixelCount, 0.0f);
    float maxValue = 1.0e-4f;
    for (int row = 0; row < size; ++row) {
        const float z = mn.z + depth *
            (static_cast<float>(row) + 0.5f) / static_cast<float>(size);
        for (int col = 0; col < size; ++col) {
            const float x = mn.x + width *
                (static_cast<float>(col) + 0.5f) / static_cast<float>(size);
            const std::size_t idx = static_cast<std::size_t>(row) *
                                        static_cast<std::size_t>(size) +
                                    static_cast<std::size_t>(col);
            InsectSample& s = samples[idx];
            world.sample(x, z, s);
            if (!s.valid) continue;
            float v = 0.0f;
            switch (channel) {
                case InsectDebugChannel::PollinatorActivity:
                    v = s.pollinatorActivity; break;
                case InsectDebugChannel::FlowerVisitation:
                    v = std::log1p(std::max(0.0f, s.flowerVisitation)); break;
                case InsectDebugChannel::PollinationSuccess:
                    v = s.pollinationSuccess; break;
                case InsectDebugChannel::FlowerAvailability:
                    v = s.flowerAvailability; break;
                case InsectDebugChannel::InsectPopulation:
                    v = std::log1p(static_cast<float>(s.insectIndividuals) +
                                   s.colonyWorkers +
                                   s.insectBiomassKg * 1000.0f); break;
                case InsectDebugChannel::ColonyDensity:
                    v = std::log1p(static_cast<float>(s.colonies) +
                                   s.colonyWorkers * 0.01f); break;
                case InsectDebugChannel::SoilOrganismActivity:
                    v = s.soilOrganismActivity; break;
                case InsectDebugChannel::DecompositionRate:
                    v = s.decompositionRate; break;
                case InsectDebugChannel::FungalBiomass:
                    v = std::log1p(std::max(0.0f, s.fungalBiomassKg)); break;
                case InsectDebugChannel::OrganicMatterTurnover:
                    v = s.organicMatterTurnover; break;
                case InsectDebugChannel::MycorrhizalConnectivity:
                    v = s.mycorrhizalConnectivity; break;
                case InsectDebugChannel::HerbivoryPressure:
                    v = s.herbivoryPressure; break;
                case InsectDebugChannel::FoodWebActivity:
                    v = s.foodWebConnectivity; break;
                case InsectDebugChannel::PlantReproductiveSuccess:
                    v = s.plantReproductiveSuccess; break;
                default: break;
            }
            values[idx] = v;
            maxValue = std::max(maxValue, v);
        }
    }
    rgbaPixels.assign(pixelCount, pack(0.05f, 0.06f, 0.07f));
    for (int row = 0; row < size; ++row) {
        for (int col = 0; col < size; ++col) {
            const std::size_t idx = static_cast<std::size_t>(row) *
                                        static_cast<std::size_t>(size) +
                                    static_cast<std::size_t>(col);
            float t = values[idx] / maxValue;
            if (channel == InsectDebugChannel::PollinatorActivity ||
                channel == InsectDebugChannel::PollinationSuccess ||
                channel == InsectDebugChannel::FlowerAvailability ||
                channel == InsectDebugChannel::MycorrhizalConnectivity ||
                channel == InsectDebugChannel::FoodWebActivity ||
                channel == InsectDebugChannel::PlantReproductiveSuccess) {
                t = std::clamp(t, 0.0f, 1.0f);
            } else {
                t = maxValue > 1.0e-5f
                    ? std::clamp(values[idx] / maxValue, 0.0f, 1.0f) : 0.0f;
            }
            rgbaPixels[idx] = heat(t);
        }
    }
    auto project = [&](glm::vec2 p) {
        const int col = static_cast<int>((p.x - mn.x) / width * size);
        const int row = static_cast<int>((p.y - mn.z) / depth * size);
        return std::pair<int, int>{col, row};
    };
    if (channel == InsectDebugChannel::ColonyDensity) {
        for (const InsectColony& col : world.colonies()) {
            if (!col.active) continue;
            const auto [c, r] = project(col.nestPosition);
            plot(rgbaPixels, size, c, r, pack(1.0f, 0.92f, 0.30f));
            plot(rgbaPixels, size, c + 1, r, pack(1.0f, 0.92f, 0.30f));
            plot(rgbaPixels, size, c, r + 1, pack(1.0f, 0.92f, 0.30f));
        }
    } else if (channel == InsectDebugChannel::PollinatorActivity ||
               channel == InsectDebugChannel::InsectPopulation) {
        for (const InsectIndividual& ind : world.individuals()) {
            if (!ind.active) continue;
            const auto [c, r] = project(ind.position);
            plot(rgbaPixels, size, c, r,
                 channel == InsectDebugChannel::PollinatorActivity
                     ? pack(1.0f, 0.85f, 0.35f)
                     : pack(0.85f, 0.95f, 1.0f));
        }
    }
    return true;
}
