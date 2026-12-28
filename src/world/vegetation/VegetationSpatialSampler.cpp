#include "src/world/vegetation/VegetationSpatialSampler.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_map>

namespace {

std::uint64_t mix64(std::uint64_t value) {
    value += 0x9e3779b97f4a7c15ull;
    value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9ull;
    value = (value ^ (value >> 27)) * 0x94d049bb133111ebull;
    return value ^ (value >> 31);
}

std::uint64_t cellKey(int32_t x, int32_t z) {
    return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(x)) << 32) |
           static_cast<std::uint64_t>(static_cast<std::uint32_t>(z));
}

float hashUnit(std::uint64_t value) {
    return static_cast<float>((mix64(value) >> 40) & 0xffffffu) /
           16777216.0f;
}

struct Candidate {
    bool evaluated = false;
    bool rawAccepted = false;
    glm::vec2 position{0.0f};
    float density = 0.0f;
    float priority = 0.0f;
};

std::uint64_t combineSeed(std::uint32_t configSeed, std::size_t profileIndex,
                          std::uint32_t salt) {
    return mix64(static_cast<std::uint64_t>(configSeed) ^
                 (static_cast<std::uint64_t>(profileIndex) *
                  0x9e3779b97f4a7c15ull) ^
                 static_cast<std::uint64_t>(salt));
}

} // namespace

float VegetationSpatialSampler::spacingFor(
    const VegetationDensityField& field, std::size_t profileIndex) {
    if (!field.valid()) return 1.0f;
    const VegetationProfile* profile = field.profileAt(profileIndex);
    if (profile == nullptr) return 1.0f;
    return std::max(field.config().minimumSpacingMeters, profile->minSpacing);
}

float VegetationSpatialSampler::cellSizeFor(
    const VegetationDensityField& field, std::size_t profileIndex) {
    // A cell area of spacing^2 / 2 allows one candidate per cell while the
    // neighbour rejection below guarantees the requested minimum spacing.
    const float spacing = std::max(0.05f, spacingFor(field, profileIndex));
    return spacing / 1.41421356237f;
}

glm::ivec2 VegetationSpatialSampler::ownerCell(
    const glm::vec2& position, float cellSize) {
    const float safe = std::max(cellSize, 1.0e-4f);
    return glm::ivec2(static_cast<int32_t>(std::floor(position.x / safe)),
                      static_cast<int32_t>(std::floor(position.y / safe)));
}

std::vector<VegetationPlacementPoint>
VegetationSpatialSampler::generateRegion(
    const VegetationDensityField& field, std::size_t profileIndex,
    const glm::vec2& minXZ, const glm::vec2& maxXZ, std::size_t maxPoints) {
    std::vector<VegetationPlacementPoint> out;
    if (!field.valid() || field.profileAt(profileIndex) == nullptr ||
        !std::isfinite(minXZ.x) || !std::isfinite(minXZ.y) ||
        !std::isfinite(maxXZ.x) || !std::isfinite(maxXZ.y) ||
        !(maxXZ.x > minXZ.x) || !(maxXZ.y > minXZ.y)) {
        return out;
    }
    const VegetationProfile& profile = *field.profileAt(profileIndex);
    const float spacing = spacingFor(field, profileIndex);
    const float cellSize = cellSizeFor(field, profileIndex);
    const int radius = std::max(
        1, static_cast<int>(std::ceil(spacing / std::max(cellSize, 1.0e-4f))));
    const std::uint32_t seed = field.config().seed;
    const std::uint64_t positionSalt = combineSeed(seed, profileIndex, 0x11u);
    const std::uint64_t acceptSalt = combineSeed(seed, profileIndex, 0x22u);
    const std::uint64_t prioritySalt = combineSeed(seed, profileIndex, 0x33u);

    std::unordered_map<std::uint64_t, Candidate> cache;
    auto evaluate = [&](int32_t cx, int32_t cz) -> const Candidate& {
        const std::uint64_t key = cellKey(cx, cz);
        auto found = cache.find(key);
        if (found != cache.end()) return found->second;
        Candidate candidate;
        candidate.evaluated = true;
        const float u = hashUnit(key ^ positionSalt);
        const float v = hashUnit(mix64(key) ^ positionSalt);
        candidate.position = glm::vec2(
            (static_cast<float>(cx) + 0.10f + 0.80f * u) * cellSize,
            (static_cast<float>(cz) + 0.10f + 0.80f * v) * cellSize);
        candidate.priority = hashUnit(key ^ prioritySalt);
        VegetationDensitySample sample;
        if (field.sampleProfile(candidate.position.x, candidate.position.y,
                                profileIndex, sample) &&
            sample.enabled) {
            candidate.density = std::clamp(sample.density, 0.0f, 1.0f);
        }
        const float threshold = hashUnit(mix64(key) ^ acceptSalt);
        candidate.rawAccepted =
            candidate.density > 1.0e-5f && threshold < candidate.density;
        const auto inserted = cache.emplace(key, candidate);
        return inserted.first->second;
    };

    const int32_t ix0 =
        static_cast<int32_t>(std::floor(minXZ.x / cellSize));
    const int32_t ix1 =
        static_cast<int32_t>(std::floor(maxXZ.x / cellSize));
    const int32_t iz0 =
        static_cast<int32_t>(std::floor(minXZ.y / cellSize));
    const int32_t iz1 =
        static_cast<int32_t>(std::floor(maxXZ.y / cellSize));
    const double spacingSq = static_cast<double>(spacing) * spacing;

    for (int32_t cz = iz0; cz <= iz1; ++cz) {
        for (int32_t cx = ix0; cx <= ix1; ++cx) {
            const Candidate& self = evaluate(cx, cz);
            if (!self.rawAccepted) continue;
            if (self.position.x < minXZ.x || self.position.x >= maxXZ.x ||
                self.position.y < minXZ.y || self.position.y >= maxXZ.y) {
                continue;
            }
            bool conflict = false;
            for (int dz = -radius; dz <= radius && !conflict; ++dz) {
                for (int dx = -radius; dx <= radius; ++dx) {
                    if (dx == 0 && dz == 0) continue;
                    const Candidate& neighbor =
                        evaluate(cx + dx, cz + dz);
                    if (!neighbor.rawAccepted) continue;
                    const double ddx =
                        static_cast<double>(neighbor.position.x) -
                        static_cast<double>(self.position.x);
                    const double ddz =
                        static_cast<double>(neighbor.position.y) -
                        static_cast<double>(self.position.y);
                    if (ddx * ddx + ddz * ddz >= spacingSq) continue;
                    if (neighbor.priority > self.priority ||
                        (neighbor.priority == self.priority &&
                         cellKey(cx + dx, cz + dz) > cellKey(cx, cz))) {
                        conflict = true;
                        break;
                    }
                }
            }
            if (conflict) continue;
            VegetationPlacementPoint point;
            point.position = self.position;
            point.density = self.density;
            point.cellX = cx;
            point.cellZ = cz;
            point.id = cellKey(cx, cz);
            point.profileIndex = static_cast<std::uint32_t>(profileIndex);
            point.layer = profile.layer;
            out.push_back(point);
        }
    }

    std::sort(out.begin(), out.end(),
              [](const VegetationPlacementPoint& a,
                 const VegetationPlacementPoint& b) {
                  if (a.cellZ != b.cellZ) return a.cellZ < b.cellZ;
                  return a.cellX < b.cellX;
              });
    if (maxPoints > 0 && out.size() > maxPoints) {
        std::vector<VegetationPlacementPoint> thinned;
        thinned.reserve(maxPoints);
        const double stride =
            static_cast<double>(out.size()) / static_cast<double>(maxPoints);
        for (std::size_t i = 0; i < maxPoints; ++i) {
            const std::size_t index = static_cast<std::size_t>(
                std::floor(static_cast<double>(i) * stride));
            thinned.push_back(out[std::min(index, out.size() - 1)]);
        }
        out.swap(thinned);
    }
    return out;
}
