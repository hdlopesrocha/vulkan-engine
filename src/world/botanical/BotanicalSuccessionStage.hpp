#pragma once

#include <cstddef>
#include <cstdint>

enum class BotanicalSuccessionStage : std::uint8_t {
    Bare = 0,
    Pioneer,
    Herbaceous,
    Shrub,
    YoungWoodland,
    MatureWoodland,
    OldWoodland,
    Count
};

inline constexpr std::size_t kBotanicalSuccessionStageCount =
    static_cast<std::size_t>(BotanicalSuccessionStage::Count);

const char* botanicalSuccessionStageName(BotanicalSuccessionStage stage);
const char* botanicalSuccessionStageKey(BotanicalSuccessionStage stage);
bool botanicalSuccessionStageFromKey(const char* key,
                                     BotanicalSuccessionStage& out);
