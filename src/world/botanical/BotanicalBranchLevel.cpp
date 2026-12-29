#include "src/world/botanical/BotanicalBranchLevel.hpp"

#include <cstring>

const char* botanicalBranchLevelName(BotanicalBranchLevel level) {
    switch (level) {
        case BotanicalBranchLevel::Trunk:     return "Trunk";
        case BotanicalBranchLevel::Primary:   return "Primary branches";
        case BotanicalBranchLevel::Secondary: return "Secondary branches";
        case BotanicalBranchLevel::Tertiary:  return "Tertiary branches";
        case BotanicalBranchLevel::Fine:      return "Fine branches and twigs";
        default:                              return "?";
    }
}

const char* botanicalBranchLevelKey(BotanicalBranchLevel level) {
    switch (level) {
        case BotanicalBranchLevel::Trunk:     return "trunk";
        case BotanicalBranchLevel::Primary:   return "primary";
        case BotanicalBranchLevel::Secondary: return "secondary";
        case BotanicalBranchLevel::Tertiary:  return "tertiary";
        case BotanicalBranchLevel::Fine:      return "fine";
        default:                              return "unknown";
    }
}

bool botanicalBranchLevelFromKey(const char* key, BotanicalBranchLevel& out) {
    if (!key) return false;
    for (std::size_t i = 0; i < kBotanicalBranchLevelCount; ++i) {
        const auto level = static_cast<BotanicalBranchLevel>(i);
        if (std::strcmp(key, botanicalBranchLevelKey(level)) == 0) {
            out = level;
            return true;
        }
    }
    return false;
}
