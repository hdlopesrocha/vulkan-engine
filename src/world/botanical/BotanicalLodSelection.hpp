#pragma once

#include "src/world/botanical/BotanicalLodLevel.hpp"

// Result of one LOD selection: level, culling, continuous cross-fade and
// density conservation factor.
struct BotanicalLodSelection {
    BotanicalLodLevel level = BotanicalLodLevel::Near;
    bool visible = true;
    float distance = 0.0f;
    float projectedSize = 1.0f; // fraction of viewport height
    float crossFade = 0.0f;     // 0 old level, 1 new level during transition
    float densityScale = 1.0f;
    float memoryWeight = 1.0f;
};
