#pragma once

#include <cstdint>

enum class BotanicalRootLod : std::uint8_t {
    Close = 0,
    Medium,
    Far,
    Count
};

const char* botanicalRootLodName(BotanicalRootLod lod);
