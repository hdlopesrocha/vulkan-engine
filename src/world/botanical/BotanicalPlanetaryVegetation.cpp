#include "src/world/botanical/BotanicalPlanetaryVegetation.hpp"

#include <algorithm>
#include <cmath>

#include "src/world/botanical/BotanicalCanopyBuilder.hpp"
#include "src/world/botanical/BotanicalCommunityGenerator.hpp"

namespace {

std::uint64_t splitMix(std::uint64_t x) {
    x += 0x9e3779b97f4a7c15ull;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
    return x ^ (x >> 31);
}

} // namespace

BotanicalPlanetaryCoordinate BotanicalPlanetaryVegetation::tileCenter(
    int tileX, int tileY, int level) {
    const int lvl = std::clamp(level, 0, 12);
    const int n = 1 << lvl;
    const int wrappedX = ((tileX % n) + n) % n;
    const int clampedY = std::clamp(tileY, 0, n - 1);
    const double lon = -180.0 + (static_cast<double>(wrappedX) + 0.5) /
                                    static_cast<double>(n) * 360.0;
    const double lat = 90.0 - (static_cast<double>(clampedY) + 0.5) /
                                   static_cast<double>(n) * 180.0;
    BotanicalPlanetaryCoordinate c(lat, lon, 0.0);
    c.normalize();
    return c;
}

std::uint64_t BotanicalPlanetaryVegetation::tileContentHash(
    int tileX, int tileY, int level, std::uint64_t worldSeed) {
    const int lvl = std::clamp(level, 0, 12);
    const int n = 1 << lvl;
    const int wrappedX = ((tileX % n) + n) % n;
    const int clampedY = std::clamp(tileY, 0, n - 1);
    return splitMix(worldSeed ^
                    (static_cast<std::uint64_t>(static_cast<std::uint32_t>(wrappedX)) *
                     0x9e3779b97f4a7c15ull) ^
                    (static_cast<std::uint64_t>(static_cast<std::uint32_t>(clampedY)) *
                     0xbf58476d1ce4e5b9ull) ^
                    (static_cast<std::uint64_t>(lvl) * 0x94d049bb133111ebull));
}

BotanicalPlanetaryTile BotanicalPlanetaryVegetation::describeTile(
    int tileX, int tileY, int level, std::uint64_t worldSeed,
    const BotanicalPlanetaryClimate& climate, float seasonProgress) {
    BotanicalPlanetaryTile tile;
    const int lvl = std::clamp(level, 0, 12);
    const int n = 1 << lvl;
    tile.tileX = ((tileX % n) + n) % n;
    tile.tileY = std::clamp(tileY, 0, n - 1);
    tile.level = lvl;
    BotanicalPlanetaryCoordinate center = tileCenter(tileX, tileY, lvl);
    // Sample elevation from climate noise at tile center in a deterministic
    // way: keep elevation as a smooth planetary relief field.
    const double latRad = center.latitudeDeg * 3.14159265358979 / 180.0;
    const double lonRad = center.longitudeDeg * 3.14159265358979 / 180.0;
    const double reliefNoise =
        std::sin(latRad * 3.0 + 0.7) * std::cos(lonRad * 2.0 - 1.1) * 0.5 +
        std::sin(lonRad * 5.0 + latRad * 2.0) * 0.25 +
        std::cos(latRad * 7.0 - lonRad * 4.0) * 0.18;
    double elevation = reliefNoise * 1400.0;
    if (elevation < climate.seaLevelMeters) elevation = climate.seaLevelMeters;
    center.elevationMeters = elevation;
    tile.centerLatDeg = center.latitudeDeg;
    tile.centerLonDeg = center.longitudeDeg;
    tile.elevationMeters = elevation;
    const float season = seasonProgress - std::floor(seasonProgress);
    BotanicalHabitatSample habitat =
        climate.habitatAt(center.latitudeDeg, center.longitudeDeg, elevation);
    const auto succession = BotanicalCommunityGenerator::evaluateSuccession(
        habitat, 45.0f);
    const auto community = BotanicalCommunityGenerator::sampleCommunity(
        habitat, succession, static_cast<float>(center.longitudeDeg),
        static_cast<float>(center.latitudeDeg), worldSeed);
    const auto patch = BotanicalCanopyBuilder::describeCommunity(
        community, tile.tileX, tile.tileY,
        {static_cast<float>(tile.tileX) * 32.0f, 0.0f,
         static_cast<float>(tile.tileY) * 32.0f},
        32.0f, season, worldSeed);
    tile.biome = patch.biome;
    tile.hasVegetation = community.totalDensity > 0.01f;
    tile.dominantSpecies = patch.dominantSpecies;
    tile.secondarySpecies = patch.secondarySpecies;
    tile.canopyCoverage = patch.canopyCoverage;
    tile.vegetationDensity = community.totalDensity;
    tile.meanHeight = patch.meanHeight;
    tile.dominantColor = patch.dominantColor;
    tile.seasonalColor = patch.seasonalColor;
    tile.contentHash = tileContentHash(tile.tileX, tile.tileY, lvl, worldSeed);
    return tile;
}

std::vector<BotanicalPlanetaryTile> BotanicalPlanetaryVegetation::selectVisibleTiles(
    const BotanicalPlanetaryCoordinate& camera, const glm::dvec3& viewDirection,
    int level, int radiusTiles, std::uint64_t worldSeed,
    const BotanicalPlanetaryClimate& climate, float seasonProgress) {
    std::vector<BotanicalPlanetaryTile> out;
    const int lvl = std::clamp(level, 0, 12);
    const int n = 1 << lvl;
    const int radius = std::clamp(radiusTiles, 0, 8);
    const double tileDeg = 360.0 / static_cast<double>(n);
    const int cx = static_cast<int>(std::floor((camera.longitudeDeg + 180.0) /
                                               tileDeg));
    const int cy = static_cast<int>(std::floor((90.0 - camera.latitudeDeg) /
                                               tileDeg));
    const glm::dvec3 view = glm::length(viewDirection) > 1e-9
                                ? glm::normalize(viewDirection)
                                : glm::dvec3(1.0, 0.0, 0.0);
    const glm::dvec3 camEcef = camera.toEcef();
    const glm::dvec3 forward = glm::normalize(camera.tangentFrameX() * view.x +
                                              glm::dvec3(0.0, 1.0, 0.0) * view.y +
                                              camera.tangentFrameZ() * view.z);
    struct Candidate {
        BotanicalPlanetaryTile tile;
        double score = 0.0;
    };
    std::vector<Candidate> candidates;
    for (int dy = -radius; dy <= radius; ++dy) {
        for (int dx = -radius; dx <= radius; ++dx) {
            const int tx = cx + dx;
            const int ty = cy + dy;
            if (ty < 0 || ty >= n) continue;
            const int wrappedX = ((tx % n) + n) % n;
            BotanicalPlanetaryCoordinate center = tileCenter(wrappedX, ty, lvl);
            const glm::dvec3 delta = center.toEcef() - camEcef;
            if (glm::length(delta) < 1e-6) continue;
            const glm::dvec3 dir = glm::normalize(delta);
            // Wide-angle visibility cone (approx 75 degrees half-angle).
            const double facing = glm::dot(dir, forward);
            if (facing < 0.08 && radius > 0) continue;
            Candidate c;
            c.tile = describeTile(wrappedX, ty, lvl, worldSeed, climate,
                                  seasonProgress);
            c.score = facing;
            candidates.push_back(std::move(c));
        }
    }
    std::sort(candidates.begin(), candidates.end(),
              [](const Candidate& a, const Candidate& b) {
                  if (a.score != b.score) return a.score > b.score;
                  if (a.tile.tileX != b.tile.tileX)
                      return a.tile.tileX < b.tile.tileX;
                  return a.tile.tileY < b.tile.tileY;
              });
    out.reserve(candidates.size());
    for (const Candidate& c : candidates) out.push_back(c.tile);
    return out;
}

glm::vec3 BotanicalPlanetaryVegetation::cameraRelativeFloatPosition(
    const BotanicalPlanetaryCoordinate& camera,
    const BotanicalPlanetaryCoordinate& point) {
    const glm::dvec3 offset = point.localOffsetFrom(camera);
    return glm::vec3(static_cast<float>(offset.x),
                     static_cast<float>(offset.y),
                     static_cast<float>(offset.z));
}
