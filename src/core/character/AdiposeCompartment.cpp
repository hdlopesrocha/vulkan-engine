#include "src/core/character/AdiposeCompartment.hpp"

#include <cmath>

bool AdiposeCompartment::valid() const {
    if (id.empty() || displayName.empty() || boundaries.empty() ||
        associatedFascia.empty())
        return false;
    if (!std::isfinite(superficialFactor) || superficialFactor <= 0.0f ||
        superficialFactor > 3.0f || !std::isfinite(deepFactor) ||
        deepFactor <= 0.0f || deepFactor > 3.0f)
        return false;
    if (!std::isfinite(septaDensity) || septaDensity < 0.0f ||
        septaDensity > 1.0f || !std::isfinite(septaOrientationDeg) ||
        septaOrientationDeg < 0.0f || septaOrientationDeg > 180.0f ||
        !std::isfinite(compressionResponse) || compressionResponse < 0.0f ||
        compressionResponse > 1.5f)
        return false;
    return true;
}
