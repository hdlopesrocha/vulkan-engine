#pragma once

#include <cstdint>

#include "src/world/botanical/BotanicalDisturbanceType.hpp"
#include "src/world/botanical/BotanicalSuccessionStage.hpp"

// Persistent ecological state for a site or chunk. Concentrates on stage/time
// and aggregated structure; per-plant identities live in placement systems.
struct BotanicalSuccessionState {
    BotanicalSuccessionStage stage = BotanicalSuccessionStage::Herbaceous;
    float yearsSinceDisturbance = 8.0f;
    float canopyCoverage = 0.15f;
    float shrubCoverage = 0.25f;
    float herbaceousCoverage = 0.45f;
    float regenerationPotential = 0.50f;
    BotanicalDisturbanceType lastDisturbance = BotanicalDisturbanceType::None;
    float lastDisturbanceSeverity = 0.0f;
    std::uint32_t version = 1u;
};
