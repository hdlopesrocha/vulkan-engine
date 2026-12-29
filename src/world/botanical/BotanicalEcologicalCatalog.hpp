#pragma once

#include <span>
#include <string_view>

#include "src/world/botanical/BotanicalEcologicalProfile.hpp"

class BotanicalEcologicalCatalog {
public:
    static std::span<const BotanicalEcologicalProfile> profiles();
    static const BotanicalEcologicalProfile* find(std::string_view speciesId);
    static const BotanicalEcologicalProfile& profileFor(
        std::string_view speciesId);
    static bool validateAll(std::string* error = nullptr);
};
