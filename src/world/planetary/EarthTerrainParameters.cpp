#include "src/world/planetary/EarthTerrainParameters.hpp"

#include <cmath>

namespace {
bool finitePositive(float value) {
    return std::isfinite(value) && value > 0.0f;
}
} // namespace

bool EarthTerrainParameters::isValid(std::string* error) const {
    auto fail = [&](const char* message) {
        if (error != nullptr) *error = message;
        return false;
    };
    if (!finitePositive(baseRadiusMeters))
        return fail("Earth terrain base radius must be finite and positive");
    if (std::fabs(baseRadiusMeters - 6371000.0f) > 1.0f)
        return fail("Earth terrain base radius must be 6371 km");
    if (!std::isfinite(seaLevelMeters) || std::fabs(seaLevelMeters) > 2000.0f)
        return fail("Earth terrain sea level is out of range");
    if (!finitePositive(continentReliefScale) || continentReliefScale > 8.0f ||
        !finitePositive(mountainReliefScale) || mountainReliefScale > 8.0f ||
        !finitePositive(detailReliefScale) || detailReliefScale > 8.0f ||
        !finitePositive(oceanDepthScale) || oceanDepthScale > 8.0f)
        return fail("Earth terrain relief scales are out of range");
    if (globalMapWidth < 64 || globalMapWidth > 4096 ||
        globalMapHeight < 32 || globalMapHeight > 2048 ||
        (globalMapWidth % 2) != 0 || (globalMapHeight % 2) != 0)
        return fail("Earth global map dimensions are out of range");
    if (error != nullptr) error->clear();
    return true;
}
