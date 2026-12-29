#pragma once

#include <string>

#include "src/world/botanical/BotanicalStratum.hpp"

// One species outcome in a community sample.
struct BotanicalSpeciesSuitability {
    std::string speciesId;
    BotanicalStratum stratum = BotanicalStratum::Herbaceous;
    float suitability = 0.0f;         // habitat-only suitability
    float adjustedSuitability = 0.0f; // after competition/facilitation/stage
    float density = 0.0f;
};
