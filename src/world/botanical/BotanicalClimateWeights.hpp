#pragma once

#include <array>
#include <cstddef>

#include "src/world/botanical/BotanicalClimateZone.hpp"

// Normalized continuous climate-zone membership (sums to 1 when valid).
struct BotanicalClimateWeights {
    std::array<float, static_cast<std::size_t>(BotanicalClimateZone::Count)>
        weights{};

    float weight(BotanicalClimateZone zone) const;
    float& weight(BotanicalClimateZone zone);
    BotanicalClimateZone dominant() const;
    float normalizedEntropy() const;
    bool valid() const;
};
