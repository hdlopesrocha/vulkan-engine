#pragma once

#include <span>
#include <string_view>

#include "src/world/botanical/BotanicalBarkProfile.hpp"
#include "src/world/botanical/BotanicalWoodProfile.hpp"

// Immutable species bark/wood profile catalogue. Each profile identifies its
// distinct construction model and maps to a stable existing material base.
class BotanicalBarkCatalog {
public:
    static std::span<const BotanicalBarkProfile> profiles();
    static const BotanicalBarkProfile* find(std::string_view speciesId);
    static const BotanicalBarkProfile& profileFor(std::string_view speciesId);
    static const BotanicalWoodProfile* wood(std::string_view speciesId);
    static const BotanicalWoodProfile& woodFor(std::string_view speciesId);
    static bool validateAll(std::string* error = nullptr);
};
