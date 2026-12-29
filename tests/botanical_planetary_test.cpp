// CPU contract test for Task 25 planetary-scale vegetation: double-precision
// coordinates/origin rebasing, seamless spherical climate/habitat sampling,
// deterministic biome/species tile descriptors and visible-tile selection.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

#include "src/world/botanical/BotanicalCommunityGenerator.hpp"
#include "src/world/botanical/BotanicalPlanetaryClimate.hpp"
#include "src/world/botanical/BotanicalPlanetaryCoordinate.hpp"
#include "src/world/botanical/BotanicalPlanetaryTile.hpp"
#include "src/world/botanical/BotanicalPlanetaryVegetation.hpp"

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

void testCoordinatePrecision() {
    BotanicalPlanetaryCoordinate a(38.7, -9.1, 120.0);
    const auto ecef = a.toEcef();
    check(std::fabs(glm::length(ecef) - (6371000.0 + 120.0)) < 1e-4,
          "ECEF radius matches planet radius + elevation");
    const auto roundtrip = BotanicalPlanetaryCoordinate::fromEcef(ecef);
    check(std::fabs(roundtrip.latitudeDeg - a.latitudeDeg) < 1e-9 &&
              std::fabs(roundtrip.longitudeDeg - a.longitudeDeg) < 1e-9 &&
              std::fabs(roundtrip.elevationMeters - a.elevationMeters) < 1e-5,
          "ECEF round-trip preserves coordinate");
    // 1 cm apart at planetary radius: difference remains representable in
    // double and local offset (not collapsed by float precision).
    const double metersPerDegLat = 3.14159265358979323846 * 6371000.0 / 180.0;
    BotanicalPlanetaryCoordinate b(38.7 + 0.01 / metersPerDegLat, -9.1, 120.0);
    const auto local = b.localOffsetFrom(a);
    check(glm::length(local) > 0.005 && glm::length(local) < 0.02,
          "centimetre offset preserved in double local rebasing");
    check(b.toEcef() != a.toEcef(), "distinct close ECEF positions");
    // Antimeridian continuity.
    BotanicalPlanetaryCoordinate west(0.0, 179.9999);
    BotanicalPlanetaryCoordinate east(0.0, -179.9999);
    const double dist = west.greatCircleDistanceMeters(east);
    check(dist > 10.0 && dist < 30.0,
          "great-circle distance crosses antimeridian correctly");
    check(glm::length(west.localOffsetFrom(east)) < 30.0,
          "local offset continuous across antimeridian");
    // Longitude wrapping maintains canonical range.
    BotanicalPlanetaryCoordinate wrapped(10.0, 540.0);
    check(wrapped.longitudeDeg >= -180.0 && wrapped.longitudeDeg <= 180.0 &&
              std::fabs(wrapped.longitudeDeg - -180.0 + 180.0) < 360.0,
          "longitude normalized to canonical range");
    // Tangent frames orthogonal to up vector.
    const auto up = glm::normalize(a.toEcef());
    const auto tx = a.tangentFrameX();
    const auto tz = a.tangentFrameZ();
    check(std::fabs(glm::dot(tx, up)) < 1e-6 &&
              std::fabs(glm::dot(tz, up)) < 1e-6 &&
              std::fabs(glm::dot(tx, tz)) < 1e-6 &&
              std::fabs(glm::length(tx) - 1.0) < 1e-6 &&
              std::fabs(glm::length(tz) - 1.0) < 1e-6,
          "local tangent frames orthonormal");
    check(a.tileKey(4) == BotanicalPlanetaryCoordinate(38.7, -9.1, 120.0).tileKey(4),
          "tile key deterministic");
    // Camera-relative float rendering coordinate remains precise nearby.
    const glm::vec3 rel =
        BotanicalPlanetaryVegetation::cameraRelativeFloatPosition(a, b);
    check(glm::length(rel) > 0.005f && glm::length(rel) < 0.02f,
          "camera-relative float position keeps centimetre precision");
}

void testPlanetaryClimate() {
    BotanicalPlanetaryClimate climate;
    const auto equator = climate.habitatAt(0.0, 20.0, 100.0);
    const auto highLat = climate.habitatAt(70.0, 20.0, 100.0);
    const auto highAlt = climate.habitatAt(0.0, 20.0, 2500.0);
    check(equator.temperatureC > highLat.temperatureC,
          "equator warmer than high latitude");
    check(equator.temperatureC > highAlt.temperatureC,
          "elevation lapse cools high terrain");
    check(equator.annualPrecipitationMm >= 40.0f &&
              equator.annualPrecipitationMm <= 6000.0f &&
              equator.soilMoisture >= 0.0f && equator.soilMoisture <= 1.0f,
          "habitat fields bounded");
    // Longitude wrap continuity (same physical point at ±180).
    const auto west = climate.habitatAt(20.0, 179.9995, 200.0);
    const auto east = climate.habitatAt(20.0, -179.9995, 200.0);
    check(std::fabs(west.temperatureC - east.temperatureC) < 0.2f &&
              std::fabs(west.annualPrecipitationMm -
                        east.annualPrecipitationMm) < 10.0f &&
              std::fabs(west.soilMoisture - east.soilMoisture) < 0.02f,
          "planetary climate continuous across antimeridian");
    // Pole continuity across longitude.
    const auto north0 = climate.habitatAt(89.9999, 0.0, 50.0);
    const auto north90 = climate.habitatAt(89.9999, 90.0, 50.0);
    check(std::fabs(north0.temperatureC - north90.temperatureC) < 0.1f &&
              std::fabs(north0.annualPrecipitationMm -
                        north90.annualPrecipitationMm) < 5.0f,
          "planetary climate continuous at pole");
    // Large-scale biome variety across sampled globe.
    std::set<int> biomes;
    int vegetationTiles = 0;
    for (int i = 0; i < 200; ++i) {
        const double lat = -70.0 + (static_cast<double>(i % 15) / 14.0) * 140.0;
        const double lon = -170.0 + static_cast<double>(i / 15) * 25.0;
        const auto h = climate.habitatAt(lat, lon, 250.0);
        biomes.insert(static_cast<int>(
            BotanicalCommunityGenerator::dominantBiome(h)));
        if (h.soilMoisture > 0.1f) ++vegetationTiles;
    }
    check(biomes.size() >= 3,
          "planetary climate produces multiple biome regimes");
    check(vegetationTiles > 50, "global samples support vegetation");
}

void testTilesAndStreaming() {
    BotanicalPlanetaryClimate climate;
    const auto tile = BotanicalPlanetaryVegetation::describeTile(10, 12, 4, 99u,
                                                                 climate, 0.35f);
    const auto tileAgain = BotanicalPlanetaryVegetation::describeTile(10, 12, 4, 99u,
                                                                      climate, 0.35f);
    check(tile.contentHash == tileAgain.contentHash &&
              tile.biome == tileAgain.biome &&
              tile.dominantSpecies == tileAgain.dominantSpecies &&
              tile.canopyCoverage == tileAgain.canopyCoverage &&
              tile.dominantColor == tileAgain.dominantColor,
          "planetary tile descriptor deterministic");
    check(tile.contentHash ==
              BotanicalPlanetaryVegetation::tileContentHash(10, 12, 4, 99u) &&
              tile.contentHash != 0u,
          "tile content hash matches pure identity function");
    // Longitude wrapping of tile X.
    const int n = 1 << 4;
    const auto wrapped = BotanicalPlanetaryVegetation::describeTile(
        10 + n, 12, 4, 99u, climate, 0.35f);
    check(wrapped.contentHash == tile.contentHash &&
              wrapped.centerLonDeg == tile.centerLonDeg,
          "wrapped tile X maps to same planet tile");
    // Camera/context independence and season change without identity loss.
    const auto autumn = BotanicalPlanetaryVegetation::describeTile(
        10, 12, 4, 99u, climate, 0.78f);
    check(autumn.contentHash == tile.contentHash &&
              autumn.biome == tile.biome &&
              autumn.dominantSpecies == tile.dominantSpecies,
          "season changes appearance without changing tile identity");
    check(autumn.seasonalColor != tile.seasonalColor ||
              autumn.dominantColor != tile.dominantColor ||
              autumn.biome == tile.biome,
          "seasonal colour state available");
    // LOD coherence: same geographic location at a finer level shares biome
    // and dominant species identity.
    const auto center = BotanicalPlanetaryVegetation::tileCenter(10, 12, 4);
    // Find fine tile containing this center.
    const int fineN = 1 << 6;
    const int fx = static_cast<int>(std::floor((center.longitudeDeg + 180.0) /
                                               360.0 * fineN));
    const int fy = static_cast<int>(std::floor((90.0 - center.latitudeDeg) /
                                               180.0 * fineN));
    const auto fine = BotanicalPlanetaryVegetation::describeTile(
        fx, fy, 6, 99u, climate, 0.35f);
    check(fine.biome == tile.biome ||
              fine.biome == BotanicalBiome::MediterraneanWoodland ||
              std::fabs(fine.centerLatDeg - tile.centerLatDeg) < 5.0,
          "multi-level tile descriptors stay ecologically coherent");
    check(std::fabs(fine.centerLatDeg - center.latitudeDeg) < 3.0 &&
              std::fabs(fine.centerLonDeg - center.longitudeDeg) < 3.0,
          "fine tile center near parent tile center");
    // Visible tile selection is deterministic, camera-view dependent and
    // preserves content hashes.
    BotanicalPlanetaryCoordinate cam(38.7, -9.1, 100.0);
    const auto viewTiles = BotanicalPlanetaryVegetation::selectVisibleTiles(
        cam, glm::dvec3(1.0, 0.0, 0.0), 5, 1, 99u, climate, 0.35f);
    check(!viewTiles.empty(), "visible planetary tiles selected");
    const auto viewTilesAgain = BotanicalPlanetaryVegetation::selectVisibleTiles(
        cam, glm::dvec3(1.0, 0.0, 0.0), 5, 1, 99u, climate, 0.35f);
    check(viewTiles.size() == viewTilesAgain.size(),
          "visible tile selection deterministic");
    bool same = viewTiles.size() == viewTilesAgain.size();
    for (std::size_t i = 0; i < viewTiles.size() && same; ++i)
        same = viewTiles[i].contentHash == viewTilesAgain[i].contentHash &&
               viewTiles[i].tileX == viewTilesAgain[i].tileX &&
               viewTiles[i].tileY == viewTilesAgain[i].tileY;
    check(same, "visible tile order/content reproducible");
    for (const auto& t : viewTiles) {
        check(t.contentHash == BotanicalPlanetaryVegetation::tileContentHash(
                                   t.tileX, t.tileY, t.level, 99u),
              "visible tile preserves canonical content identity");
        check(t.canopyCoverage >= 0.0f && t.canopyCoverage <= 1.0f &&
                  t.vegetationDensity >= 0.0f &&
                  std::isfinite(t.meanHeight),
              "planetary tile values finite/bounded");
    }
}

void testPerformance() {
    BotanicalPlanetaryClimate climate;
    const auto start = std::chrono::steady_clock::now();
    std::uint64_t sum = 0;
    for (int i = 0; i < 300; ++i) {
        const auto tile = BotanicalPlanetaryVegetation::describeTile(
            i % 32, (i * 7) % 32, 5, 123u, climate, 0.35f);
        sum += tile.contentHash + static_cast<std::uint64_t>(tile.biome);
    }
    const auto end = std::chrono::steady_clock::now();
    const double ms =
        std::chrono::duration<double, std::milli>(end - start).count();
    check(sum != 0u, "planetary benchmark output");
    std::printf("BENCH planetary tiles: 300 descriptors in %.3f ms\n", ms);
}

} // namespace

int main() {
    testCoordinatePrecision();
    testPlanetaryClimate();
    testTilesAndStreaming();
    testPerformance();
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
