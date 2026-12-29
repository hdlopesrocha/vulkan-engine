#include "src/world/botanical/BotanicalBranchLod.hpp"

const char* botanicalBranchLodName(BotanicalBranchLod lod) {
    switch (lod) {
        case BotanicalBranchLod::Close:  return "Close";
        case BotanicalBranchLod::Medium: return "Medium";
        case BotanicalBranchLod::Far:    return "Far";
        default:                         return "?";
    }
}
