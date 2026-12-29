#pragma once

#include <span>
#include <string_view>

#include "src/world/botanical/BotanicalBranchProfile.hpp"

class BotanicalBranchCatalog {
public:
    static std::span<const BotanicalBranchProfile> profiles();
    static const BotanicalBranchProfile* find(std::string_view speciesId);
    static const BotanicalBranchProfile& profileFor(std::string_view speciesId);
    static bool validateAll(std::string* error = nullptr);
};
