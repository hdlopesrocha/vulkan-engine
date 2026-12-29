#pragma once

#include <cstdint>

enum class BotanicalDisturbanceType : std::uint8_t {
    None = 0,
    Clearing,
    Trampling,
    Drought,
    Storm,
    Fire,
    Count
};

const char* botanicalDisturbanceTypeName(BotanicalDisturbanceType type);
const char* botanicalDisturbanceTypeKey(BotanicalDisturbanceType type);
bool botanicalDisturbanceTypeFromKey(const char* key,
                                     BotanicalDisturbanceType& out);
