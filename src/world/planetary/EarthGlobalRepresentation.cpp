#include "src/world/planetary/EarthGlobalRepresentation.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <limits>

#include "src/geometry/octree/residency/ChunkStoreManifest.hpp"

namespace {

constexpr double kPi = 3.14159265358979323846;

uint64_t mixU64(uint64_t hash, uint64_t value) {
    for (int i = 0; i < 8; ++i) {
        hash ^= (value >> (i * 8)) & 0xffull;
        hash *= 1099511628211ull;
    }
    return hash;
}

} // namespace

EarthGlobalRepresentation::EarthGlobalRepresentation(
    const EarthTerrainParameters& parameters)
    : parameters_(parameters), terrain_(parameters) {
    std::string error;
    if (!parameters_.isValid(&error)) {
        parameters_ = EarthTerrainParameters{};
        terrain_ = EarthTerrainSdf(parameters_);
    }
}

EarthSurfaceSample EarthGlobalRepresentation::sampleDirection(
    const glm::vec3& direction, bool computeNormal) const {
    return terrain_.sampleDirection(direction, computeNormal);
}

EarthSurfaceSample EarthGlobalRepresentation::sampleGeodetic(
    double latitudeDeg, double longitudeDeg, bool computeNormal) const {
    const double lat = latitudeDeg * kPi / 180.0;
    const double lon = longitudeDeg * kPi / 180.0;
    const double cosLat = std::cos(lat);
    const glm::vec3 direction(static_cast<float>(cosLat * std::cos(lon)),
                              static_cast<float>(std::sin(lat)),
                              static_cast<float>(cosLat * std::sin(lon)));
    return sampleDirection(direction, computeNormal);
}

const std::vector<glm::vec4>& EarthGlobalRepresentation::buildGlobalMap(
    int width, int height) {
    if (width <= 0) width = parameters_.globalMapWidth;
    if (height <= 0) height = parameters_.globalMapHeight;
    if (mapBuilt_ && width == mapWidth_ && height == mapHeight_) return pixels_;

    const auto start = std::chrono::steady_clock::now();
    width = std::clamp(width, 64, 4096);
    height = std::clamp(height, 32, 2048);
    pixels_.assign(static_cast<std::size_t>(width) * height, glm::vec4(0.0f));
    EarthGlobalStats stats;
    stats.mapWidth = width;
    stats.mapHeight = height;
    stats.texelCount = static_cast<std::uint64_t>(width) * height;
    stats.minElevationMeters = std::numeric_limits<float>::max();
    stats.maxElevationMeters = -std::numeric_limits<float>::max();
    stats.minSurfaceRadiusMeters = std::numeric_limits<float>::max();
    stats.maxSurfaceRadiusMeters = -std::numeric_limits<float>::max();
    double sumElevation = 0.0;
    bool finite = true;
    std::uint64_t landCount = 0;
    for (int j = 0; j < height; ++j) {
        const double v = (static_cast<double>(j) + 0.5) / height;
        const double lat = (v - 0.5) * kPi;
        const double cosLat = std::cos(lat);
        const double sinLat = std::sin(lat);
        for (int i = 0; i < width; ++i) {
            const double u = (static_cast<double>(i) + 0.5) / width;
            const double lon = (u - 0.5) * 2.0 * kPi;
            const glm::vec3 direction(
                static_cast<float>(cosLat * std::cos(lon)),
                static_cast<float>(sinLat),
                static_cast<float>(cosLat * std::sin(lon)));
            const EarthSurfaceSample sample =
                terrain_.sampleDirection(direction, false);
            finite = finite && std::isfinite(sample.elevationMeters) &&
                     std::isfinite(sample.waterDepthMeters) &&
                     std::isfinite(sample.moisture);
            const float classId = static_cast<float>(
                static_cast<int>(sample.surfaceClass));
            pixels_[static_cast<std::size_t>(j) * width + i] =
                glm::vec4(sample.elevationMeters, classId,
                          sample.waterDepthMeters, sample.moisture);
            stats.minElevationMeters =
                std::min(stats.minElevationMeters, sample.elevationMeters);
            stats.maxElevationMeters =
                std::max(stats.maxElevationMeters, sample.elevationMeters);
            stats.minSurfaceRadiusMeters = std::min(
                stats.minSurfaceRadiusMeters, sample.surfaceRadiusMeters);
            stats.maxSurfaceRadiusMeters = std::max(
                stats.maxSurfaceRadiusMeters, sample.surfaceRadiusMeters);
            sumElevation += sample.elevationMeters;
            if (sample.isLand) ++landCount;
            const int idx = static_cast<int>(sample.surfaceClass);
            if (idx >= 0 && idx < kEarthSurfaceClassCount)
                ++stats.classCounts[static_cast<std::size_t>(idx)];
        }
    }
    stats.allTexelsFinite = finite;
    stats.meanElevationMeters = static_cast<float>(
        sumElevation / static_cast<double>(stats.texelCount));
    stats.landFraction = static_cast<float>(
        static_cast<double>(landCount) /
        static_cast<double>(stats.texelCount));
    stats.oceanFraction = 1.0f - stats.landFraction;
    stats.hasLand = landCount > 0;
    stats.hasOcean = landCount < stats.texelCount;
    stats.completeCoverage = finite && stats.texelCount > 0 &&
                             stats.hasLand && stats.hasOcean &&
                             stats.maxElevationMeters >
                                 stats.minElevationMeters + 1000.0f;
    stats.proceduralGeography = true;
    stats.measuredData = false;
    stats.buildMilliseconds =
        std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - start)
            .count();
    mapWidth_ = width;
    mapHeight_ = height;
    stats_ = stats;
    mapBuilt_ = true;
    // Revision is a deterministic content key (recipe + map dimensions) so a
    // new Earth scene/seed reuploads while camera/body transforms never do.
    dataRevision_ = recipeHash() ^
                    (static_cast<uint64_t>(static_cast<uint32_t>(width)) << 32u) ^
                    static_cast<uint64_t>(static_cast<uint32_t>(height));
    if (dataRevision_ == 0u) dataRevision_ = 1u;
    return pixels_;
}

std::uint64_t EarthGlobalRepresentation::recipeHash() const {
    uint64_t hash = 1469598103934665603ull;
    hash = mixU64(hash, parameters_.seed);
    hash = mixU64(hash, static_cast<std::uint64_t>(
                            parameters_.baseRadiusMeters * 1000.0f));
    hash = mixU64(hash, static_cast<std::uint64_t>(
                            parameters_.continentReliefScale * 10000.0f));
    hash = mixU64(hash, static_cast<std::uint64_t>(
                            parameters_.mountainReliefScale * 10000.0f));
    hash = mixU64(hash, static_cast<std::uint64_t>(
                            parameters_.detailReliefScale * 10000.0f));
    hash = mixU64(hash, static_cast<std::uint64_t>(
                            parameters_.oceanDepthScale * 10000.0f));
    return hash;
}

std::string EarthGlobalRepresentation::worldId() const {
    char buffer[160];
    std::snprintf(buffer, sizeof(buffer),
                  "earth-body:Earth:terrain-v1:%llu:%016llx",
                  static_cast<unsigned long long>(parameters_.seed),
                  static_cast<unsigned long long>(recipeHash()));
    return std::string(buffer);
}

std::uint64_t EarthGlobalRepresentation::worldIdHash() const {
    return ChunkStoreManifest::hashWorldId(worldId());
}
