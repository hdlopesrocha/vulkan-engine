#include "src/world/planetary/MoonTerrainParameters.hpp"

#include <cmath>

namespace {
bool finitePositive(float value) {
    return std::isfinite(value) && value > 0.0f;
}
} // namespace

bool MoonTerrainParameters::isValid(std::string* error) const {
    auto fail = [&](const char* message) {
        if (error != nullptr) *error = message;
        return false;
    };
    if (!finitePositive(baseRadiusMeters))
        return fail("Moon terrain base radius must be finite and positive");
    if (std::fabs(baseRadiusMeters - 1737400.0f) > 1.0f)
        return fail("Moon terrain base radius must be 1737.4 km");
    if (largeCraterCount < 0 || mediumCraterCount < 0 || smallCraterCount < 0 ||
        largeCraterCount > 64 || mediumCraterCount > 256 ||
        smallCraterCount > 512)
        return fail("Moon terrain crater counts are out of range");
    auto validRange = [](float lo, float hi) {
        return std::isfinite(lo) && std::isfinite(hi) && lo > 0.0f &&
               hi >= lo;
    };
    if (!validRange(largeCraterMinRadiusMeters, largeCraterMaxRadiusMeters) ||
        !validRange(mediumCraterMinRadiusMeters, mediumCraterMaxRadiusMeters) ||
        !validRange(smallCraterMinRadiusMeters, smallCraterMaxRadiusMeters))
        return fail("Moon terrain crater radius ranges are invalid");
    if (!finitePositive(craterDepthRatio) || craterDepthRatio > 0.5f)
        return fail("Moon terrain crater depth ratio is out of range");
    if (!std::isfinite(craterRimRatio) || craterRimRatio < 0.0f ||
        craterRimRatio > 0.8f)
        return fail("Moon terrain crater rim ratio is out of range");
    if (!std::isfinite(craterSupportFactor) || craterSupportFactor < 1.2f ||
        craterSupportFactor > 4.0f)
        return fail("Moon terrain crater support factor is out of range");
    if (!finitePositive(baseReliefScale) || baseReliefScale > 8.0f ||
        !finitePositive(roughReliefScale) || roughReliefScale > 8.0f)
        return fail("Moon terrain relief scales are out of range");
    if (error != nullptr) error->clear();
    return true;
}
