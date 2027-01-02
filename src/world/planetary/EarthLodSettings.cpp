#include "src/world/planetary/EarthLodSettings.hpp"

#include <cmath>

bool EarthLodSettings::isValid() const {
    auto positive = [](float value) {
        return std::isfinite(value) && value > 0.0f;
    };
    if (!positive(globalCellSizeMeters) || !positive(regionalCellSizeMeters) ||
        !positive(localCellSizeMeters) || !positive(maximumCellSizeMeters))
        return false;
    if (!(globalCellSizeMeters > regionalCellSizeMeters &&
          regionalCellSizeMeters > localCellSizeMeters &&
          localCellSizeMeters > maximumCellSizeMeters))
        return false;
    if (!positive(regionalRegionRadiusMeters) ||
        !positive(localRegionRadiusMeters) ||
        !positive(maximumRegionRadiusMeters) ||
        !positive(visibleRegionRadiusMeters))
        return false;
    if (!positive(globalMaxProjectedPixels) ||
        !positive(regionalMaxProjectedPixels) ||
        !positive(localMaxProjectedPixels) ||
        !positive(maximumMaxProjectedPixels))
        return false;
    if (!std::isfinite(verticalFovDegrees) || verticalFovDegrees <= 1.0f ||
        verticalFovDegrees >= 179.0f)
        return false;
    if (!positive(viewportHeightPixels))
        return false;
    if (!std::isfinite(tierHysteresis) || tierHysteresis < 1.0f ||
        tierHysteresis > 2.0f)
        return false;
    return true;
}
