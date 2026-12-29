#pragma once

#include <cstdint>

enum class BotanicalStratum : std::uint8_t {
    Canopy = 0,
    Subcanopy,
    UnderstoryShrub,
    Herbaceous,
    Ground,
    Litter,
    Count
};

const char* botanicalStratumName(BotanicalStratum stratum);
