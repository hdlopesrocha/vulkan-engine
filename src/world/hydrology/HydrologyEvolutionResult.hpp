#pragma once

#include <cstddef>
#include <memory>
#include <string>

#include "src/world/hydrology/HydrologyEvolutionField.hpp"

// Result of a dynamic hydrological landscape simulation pass.
struct HydrologyEvolutionResult {
    bool valid = false;
    std::shared_ptr<const HydrologyEvolutionField> field;
    std::size_t completedSteps = 0u;
    double simulationMs = 0.0;
    std::string error;
};
