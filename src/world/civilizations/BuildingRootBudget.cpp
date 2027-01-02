#include "src/world/civilizations/BuildingRootBudget.hpp"

#include <cmath>

bool BuildingRootBudget::validate(std::string* error) const {
    if (!std::isfinite(maxRootLengthMeters) || maxRootLengthMeters < 0.0f) {
        if (error) {
            *error = "BuildingRootBudget.maxRootLengthMeters must be finite and >= 0";
        }
        return false;
    }
    return true;
}
