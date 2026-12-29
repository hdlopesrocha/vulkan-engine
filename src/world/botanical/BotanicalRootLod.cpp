#include "src/world/botanical/BotanicalRootLod.hpp"

const char* botanicalRootLodName(BotanicalRootLod lod) {
    switch (lod) {
        case BotanicalRootLod::Close:  return "Close";
        case BotanicalRootLod::Medium: return "Medium";
        case BotanicalRootLod::Far:    return "Far";
        default:                       return "?";
    }
}
