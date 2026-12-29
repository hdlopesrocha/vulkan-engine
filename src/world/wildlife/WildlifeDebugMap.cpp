#include "src/world/wildlife/WildlifeDebugMap.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

#include "src/world/wildlife/WildlifeBehavior.hpp"
#include "src/world/wildlife/WildlifeCohort.hpp"
#include "src/world/wildlife/WildlifeGroup.hpp"
#include "src/world/wildlife/WildlifeMigrationRoute.hpp"
#include "src/world/wildlife/WildlifeSpeciesProfile.hpp"
#include "src/world/wildlife/WildlifeWorld.hpp"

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
std::uint32_t speciesColor(std::uint32_t species) {
    static constexpr float colors[13][3] = {
        {0.72f, 0.50f, 0.28f}, {0.80f, 0.66f, 0.42f}, {0.50f, 0.38f, 0.28f},
        {0.62f, 0.56f, 0.44f}, {0.78f, 0.28f, 0.22f}, {0.88f, 0.48f, 0.20f},
        {0.42f, 0.68f, 0.36f}, {0.28f, 0.62f, 0.72f}, {0.58f, 0.42f, 0.70f},
        {0.70f, 0.55f, 0.30f}, {0.32f, 0.68f, 0.38f}, {0.36f, 0.72f, 0.50f},
        {0.90f, 0.80f, 0.25f},
    };
    const int i = static_cast<int>(species % 13u);
    return pack(colors[i][0], colors[i][1], colors[i][2]);
}
struct Canvas {
    int size = 0;
    std::vector<std::uint32_t>& pixels;
    void set(int col, int row, std::uint32_t color) {
        if (col < 0 || row < 0 || col >= size || row >= size) return;
        pixels[static_cast<std::size_t>(row) * static_cast<std::size_t>(size) +
               static_cast<std::size_t>(col)] = color;
    }
    void line(int x0, int y0, int x1, int y1, std::uint32_t color) {
        int dx = std::abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
        int dy = -std::abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
        int err = dx + dy;
        while (true) {
            set(x0, y0, color);
            if (x0 == x1 && y0 == y1) break;
            const int e2 = 2 * err;
            if (e2 >= dy) { err += dy; x0 += sx; }
            if (e2 <= dx) { err += dx; y0 += sy; }
        }
    }
    void circle(float cx, float cy, float radius, std::uint32_t color) {
        if (!(radius > 0.5f)) return;
        const float clamped = std::min(radius, static_cast<float>(size) * 2.0f);
        const int steps = std::max(12, static_cast<int>(clamped * 6.2832f));
        int px = 0, py = 0;
        for (int i = 0; i <= steps; ++i) {
            const float a = 6.2831853f * static_cast<float>(i) /
                            static_cast<float>(steps);
            const int x = static_cast<int>(std::lround(cx + std::cos(a) * clamped));
            const int y = static_cast<int>(std::lround(cy + std::sin(a) * clamped));
            if (i > 0) line(px, py, x, y, color);
            px = x;
            py = y;
        }
    }
};
} // namespace

bool WildlifeDebugMap::render(const WildlifeWorld& world,
                              WildlifeDebugChannel channel,
                              int resolution,
                              std::vector<std::uint32_t>& rgbaPixels) {
    rgbaPixels.clear();
    if (!world.valid()) return false;
    const int size = std::clamp(resolution, 8, 1024);
    const glm::vec3 mn = world.bounds().getMin();
    const glm::vec3 mx = world.bounds().getMax();
    const float width = std::max(1.0f, mx.x - mn.x);
    const float depth = std::max(1.0f, mx.z - mn.z);
    rgbaPixels.assign(static_cast<std::size_t>(size) *
                          static_cast<std::size_t>(size),
                      pack(0.05f, 0.06f, 0.07f));
    Canvas canvas{size, rgbaPixels};
    auto toPixel = [&](glm::vec2 p, int& col, int& row) {
        col = static_cast<int>((p.x - mn.x) / width * size);
        row = static_cast<int>((p.y - mn.z) / depth * size);
    };
    const float metersPerPixelX = width / static_cast<float>(size);
    const float metersPerPixelZ = depth / static_cast<float>(size);

    const bool heatChannel =
        channel == WildlifeDebugChannel::FoodAvailability ||
        channel == WildlifeDebugChannel::HabitatSuitability ||
        channel == WildlifeDebugChannel::PredatorPreyRelationships ||
        channel == WildlifeDebugChannel::PopulationDensity ||
        channel == WildlifeDebugChannel::HealthAndEnergy ||
        channel == WildlifeDebugChannel::WaterAvailability;
    if (heatChannel) {
        std::vector<WildlifeSample> samples(static_cast<std::size_t>(size) *
                                            static_cast<std::size_t>(size));
        float maxFood = 1.0f, maxHabitat = 0.05f, maxPop = 1.0f;
        for (int row = 0; row < size; ++row) {
            const float z = mn.z + depth * (static_cast<float>(row) + 0.5f) /
                                         static_cast<float>(size);
            for (int col = 0; col < size; ++col) {
                const float x = mn.x + width *
                    (static_cast<float>(col) + 0.5f) /
                    static_cast<float>(size);
                WildlifeSample& s = samples[static_cast<std::size_t>(row) *
                    static_cast<std::size_t>(size) +
                    static_cast<std::size_t>(col)];
                world.sample(x, z, s);
                if (s.valid) {
                    maxFood = std::max(maxFood, s.foodAvailability);
                    maxHabitat = std::max(maxHabitat, s.habitatSuitability);
                    maxPop = std::max(maxPop, static_cast<float>(
                        s.animalCount + s.cohortPopulation));
                }
            }
        }
        for (int row = 0; row < size; ++row) {
            for (int col = 0; col < size; ++col) {
                const WildlifeSample& s = samples[static_cast<std::size_t>(row) *
                    static_cast<std::size_t>(size) +
                    static_cast<std::size_t>(col)];
                if (!s.valid) continue;
                std::uint32_t color = pack(0.05f, 0.06f, 0.07f);
                switch (channel) {
                    case WildlifeDebugChannel::FoodAvailability:
                        color = heat(std::clamp(s.foodAvailability / maxFood,
                                                0.0f, 1.0f));
                        break;
                    case WildlifeDebugChannel::HabitatSuitability:
                        color = heat(std::clamp(s.habitatSuitability /
                                                maxHabitat, 0.0f, 1.0f));
                        break;
                    case WildlifeDebugChannel::PredatorPreyRelationships:
                        color = pack(0.25f + 0.75f * s.predatorPressure,
                                     0.25f + 0.65f * s.preyAvailability,
                                     0.20f + 0.20f * s.waterAvailability);
                        break;
                    case WildlifeDebugChannel::PopulationDensity: {
                        const float v = static_cast<float>(
                            s.animalCount + s.cohortPopulation);
                        color = heat(maxPop > 1.0f
                            ? std::clamp(std::log1p(v) / std::log1p(maxPop),
                                         0.0f, 1.0f)
                            : 0.0f);
                        break;
                    }
                    case WildlifeDebugChannel::HealthAndEnergy:
                        color = pack(1.0f - s.meanHealth, s.meanEnergy,
                                     s.meanHydration);
                        break;
                    case WildlifeDebugChannel::WaterAvailability:
                        color = heat(s.waterAvailability);
                        break;
                    default: break;
                }
                canvas.set(col, row, color);
            }
        }
    }

    const auto& profiles = world.profiles();
    const auto speciesStyle = [&](std::uint32_t s) {
        return speciesColor(s);
    };

    switch (channel) {
        case WildlifeDebugChannel::AnimalPositions: {
            for (const WildlifeCohort& c : world.cohorts()) {
                int col = 0, row = 0;
                toPixel(c.center, col, row);
                const std::uint32_t color = speciesStyle(c.speciesIndex);
                const int r = std::clamp(static_cast<int>(
                    std::lround(std::sqrt(static_cast<float>(c.count)))), 1, 6);
                for (int dy = -r; dy <= r; ++dy)
                    for (int dx = -r; dx <= r; ++dx)
                        if (dx * dx + dy * dy <= r * r)
                            canvas.set(col + dx, row + dy, color);
            }
            for (const WildlifeAnimal& a : world.animals()) {
                int col = 0, row = 0;
                toPixel(a.position, col, row);
                canvas.set(col, row, speciesStyle(a.speciesIndex));
                canvas.set(col + 1, row, speciesStyle(a.speciesIndex));
                canvas.set(col, row + 1, speciesStyle(a.speciesIndex));
            }
            break;
        }
        case WildlifeDebugChannel::MovementDirections: {
            for (const WildlifeAnimal& a : world.animals()) {
                int col = 0, row = 0;
                toPixel(a.position, col, row);
                const std::uint32_t color = speciesStyle(a.speciesIndex);
                canvas.set(col, row, color);
                if (a.speedMps > 0.05f) {
                    const float len = std::clamp(a.speedMps * 3.0f, 2.0f, 12.0f);
                    const float dx = a.heading.x * len;
                    const float dy = a.heading.y * len;
                    canvas.line(col, row,
                        static_cast<int>(std::lround(col + dx)),
                        static_cast<int>(std::lround(row + dy)), color);
                }
            }
            break;
        }
        case WildlifeDebugChannel::HomeRanges: {
            std::size_t drawn = 0;
            for (const WildlifeAnimal& a : world.animals()) {
                if (drawn++ >= 512u) break;
                int col = 0, row = 0;
                toPixel(a.homeCenter, col, row);
                const float rx = a.homeRadiusMeters /
                    std::max(0.01f, metersPerPixelX);
                const float rz = a.homeRadiusMeters /
                    std::max(0.01f, metersPerPixelZ);
                const float r = std::max(2.0f, 0.5f * (rx + rz));
                canvas.circle(static_cast<float>(col),
                              static_cast<float>(row), r,
                              speciesStyle(a.speciesIndex));
            }
            for (const WildlifeAnimal& a : world.animals()) {
                int col = 0, row = 0;
                toPixel(a.position, col, row);
                canvas.set(col, row, pack(1.0f, 1.0f, 1.0f));
            }
            break;
        }
        case WildlifeDebugChannel::HerdOrFlockBoundaries: {
            for (const WildlifeGroup& g : world.groups()) {
                if (!g.active) continue;
                int col = 0, row = 0;
                toPixel(g.center, col, row);
                const std::uint32_t color = speciesStyle(g.speciesIndex);
                const float sep = g.speciesIndex < profiles.size()
                    ? profiles[g.speciesIndex].groupSeparationMeters : 5.0f;
                const float radiusMeters = std::max(6.0f,
                    sep * std::sqrt(static_cast<float>(
                        std::max(1u, g.memberCount))) * 1.6f);
                const float r = std::max(2.0f, radiusMeters /
                    std::max(0.01f, 0.5f * (metersPerPixelX + metersPerPixelZ)));
                canvas.circle(static_cast<float>(col), static_cast<float>(row),
                              r, color);
            }
            for (const WildlifeAnimal& a : world.animals()) {
                if (a.groupId == 0u) continue;
                int col = 0, row = 0;
                toPixel(a.position, col, row);
                canvas.set(col, row, speciesStyle(a.speciesIndex));
            }
            break;
        }
        case WildlifeDebugChannel::MigrationRoutes: {
            for (const WildlifeMigrationRoute& r : world.migrationRoutes()) {
                const std::uint32_t color = speciesStyle(r.speciesIndex);
                int prevCol = 0, prevRow = 0;
                bool havePrev = false;
                for (const glm::vec2& wp : r.waypoints) {
                    int col = 0, row = 0;
                    toPixel(wp, col, row);
                    if (havePrev) canvas.line(prevCol, prevRow, col, row, color);
                    prevCol = col;
                    prevRow = row;
                    havePrev = true;
                }
            }
            for (const WildlifeAnimal& a : world.animals()) {
                int col = 0, row = 0;
                toPixel(a.position, col, row);
                const bool migrating = a.routeId != 0u ||
                    a.behavior == static_cast<std::uint8_t>(
                        WildlifeBehavior::Migrating);
                canvas.set(col, row, migrating ? pack(1.0f, 1.0f, 0.2f)
                                               : speciesStyle(a.speciesIndex));
            }
            break;
        }
        case WildlifeDebugChannel::PerceptionRanges: {
            std::size_t drawn = 0;
            for (const WildlifeAnimal& a : world.animals()) {
                if (drawn++ >= 256u) break;
                if (a.speciesIndex >= profiles.size()) continue;
                const WildlifeSpeciesProfile& p = profiles[a.speciesIndex];
                int col = 0, row = 0;
                toPixel(a.position, col, row);
                const float radiusMeters = std::max(p.visionRangeMeters,
                                                    p.threatDetectionRangeMeters);
                const float r = radiusMeters /
                    std::max(0.01f, 0.5f * (metersPerPixelX + metersPerPixelZ));
                canvas.circle(static_cast<float>(col), static_cast<float>(row),
                              std::min(r, 120.0f), speciesStyle(a.speciesIndex));
                canvas.set(col, row, pack(1.0f, 1.0f, 1.0f));
            }
            break;
        }
        case WildlifeDebugChannel::PredatorPreyRelationships: {
            for (const WildlifeAnimal& a : world.animals()) {
                if (a.speciesIndex >= profiles.size()) continue;
                const WildlifeSpeciesProfile& p = profiles[a.speciesIndex];
                const bool predator = p.meatDiet > 0.4f &&
                    p.plantDiet + p.fruitDiet + p.insectDiet < 0.45f;
                int col = 0, row = 0;
                toPixel(a.position, col, row);
                canvas.set(col, row, predator ? pack(1.0f, 0.15f, 0.15f)
                                              : pack(0.2f, 1.0f, 0.35f));
            }
            break;
        }
        case WildlifeDebugChannel::HealthAndEnergy:
        case WildlifeDebugChannel::PopulationDensity:
        case WildlifeDebugChannel::FoodAvailability:
        case WildlifeDebugChannel::HabitatSuitability:
        case WildlifeDebugChannel::WaterAvailability: {
            for (const WildlifeAnimal& a : world.animals()) {
                int col = 0, row = 0;
                toPixel(a.position, col, row);
                if (col < 0 || row < 0 || col >= size || row >= size) continue;
                const std::uint32_t base = rgbaPixels[
                    static_cast<std::size_t>(row) * static_cast<std::size_t>(size) +
                    static_cast<std::size_t>(col)];
                const std::uint32_t marker = speciesStyle(a.speciesIndex);
                const std::uint32_t mixed = pack(
                    0.55f * ((base & 0xFFu) / 255.0f) +
                    0.45f * ((marker & 0xFFu) / 255.0f),
                    0.55f * (((base >> 8u) & 0xFFu) / 255.0f) +
                    0.45f * (((marker >> 8u) & 0xFFu) / 255.0f),
                    0.55f * (((base >> 16u) & 0xFFu) / 255.0f) +
                    0.45f * (((marker >> 16u) & 0xFFu) / 255.0f));
                canvas.set(col, row, mixed);
            }
            break;
        }
        default:
            break;
    }
    return true;
}
