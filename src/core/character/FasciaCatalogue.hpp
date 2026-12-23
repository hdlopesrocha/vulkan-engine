#pragma once

#include <string>
#include <vector>

#include "src/core/character/FasciaDefinition.hpp"

// Deterministic catalogue of superficial/deep fascia, aponeuroses, septa,
// retinacula, tendon sheaths, capsules and selected ligaments.
class FasciaCatalogue {
public:
    static std::vector<FasciaDefinition> createDefaultHuman();
    static const FasciaDefinition* find(
        const std::vector<FasciaDefinition>& fascia, const char* id);
    static bool validate(const std::vector<FasciaDefinition>& fascia,
                         std::string* error = nullptr);
};
