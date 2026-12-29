#pragma once

#include <cstddef>
#include <cstdint>

enum class BotanicalGroundCategory : std::uint8_t {
    Grasses = 0,
    Ferns,
    Mosses,
    Lichens,
    Wildflowers,
    LowShrubs,
    Seedlings,
    Litter,
    Count
};

inline constexpr std::size_t kBotanicalGroundCategoryCount =
    static_cast<std::size_t>(BotanicalGroundCategory::Count);

const char* botanicalGroundCategoryName(BotanicalGroundCategory category);
const char* botanicalGroundCategoryKey(BotanicalGroundCategory category);
bool botanicalGroundCategoryFromKey(const char* key,
                                    BotanicalGroundCategory& out);
