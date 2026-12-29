#pragma once

#include <cstddef>
#include <cstdint>

#include "src/world/trees/species/TreeAgeStage.hpp"

enum class BotanicalLifeStage : std::uint8_t {
    Seedling = 0,
    Sapling,
    Young,
    Mature,
    Old,
    Ancient,
    Count
};

inline constexpr std::size_t kBotanicalLifeStageCount =
    static_cast<std::size_t>(BotanicalLifeStage::Count);

const char* botanicalLifeStageName(BotanicalLifeStage stage);
const char* botanicalLifeStageKey(BotanicalLifeStage stage);
bool botanicalLifeStageFromKey(const char* key, BotanicalLifeStage& out);
tree::TreeAgeStage botanicalTreeAgeStageFor(BotanicalLifeStage stage);
