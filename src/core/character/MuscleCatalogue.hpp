#pragma once

#include <string>
#include <vector>

#include "src/core/character/MuscleDefinition.hpp"

// Deterministic catalogue of individual human muscles with stable ids.
// Contents are plausible procedural anatomy for a ~1.75 m adult, not a
// sourced cadaveric/biomechanical dataset.
class MuscleCatalogue {
public:
    static std::vector<MuscleDefinition> createDefaultHuman();
    static const MuscleDefinition* find(
        const std::vector<MuscleDefinition>& muscles, const char* id);
    static bool validate(const std::vector<MuscleDefinition>& muscles,
                         std::string* error = nullptr);
};
