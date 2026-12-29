#pragma once

#include <cstdint>

enum class BotanicalBranchLod : std::uint8_t {
    Close = 0,
    Medium,
    Far,
    Count
};

const char* botanicalBranchLodName(BotanicalBranchLod lod);
