#pragma once

#include <cstddef>
#include <cstdint>

enum class BotanicalBranchLevel : std::uint8_t {
    Trunk = 0,
    Primary,
    Secondary,
    Tertiary,
    Fine,
    Count
};

inline constexpr std::size_t kBotanicalBranchLevelCount =
    static_cast<std::size_t>(BotanicalBranchLevel::Count);

const char* botanicalBranchLevelName(BotanicalBranchLevel level);
const char* botanicalBranchLevelKey(BotanicalBranchLevel level);
bool botanicalBranchLevelFromKey(const char* key, BotanicalBranchLevel& out);
