#pragma once

#include <span>
#include <string_view>

#include "src/world/botanical/BotanicalRootProfile.hpp"

class BotanicalRootCatalog {
public:
    static std::span<const BotanicalRootProfile> profiles();
    static const BotanicalRootProfile* find(std::string_view speciesId);
    static const BotanicalRootProfile& profileFor(std::string_view speciesId);
    static bool validateAll(std::string* error = nullptr);
};
