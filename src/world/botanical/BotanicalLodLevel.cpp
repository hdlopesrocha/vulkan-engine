#include "src/world/botanical/BotanicalLodLevel.hpp"

const char* botanicalLodLevelName(BotanicalLodLevel level) {
    switch (level) {
        case BotanicalLodLevel::Near:         return "Near (detailed procedural)";
        case BotanicalLodLevel::Intermediate: return "Intermediate (simplified)";
        case BotanicalLodLevel::Far:          return "Far (species canopy)";
        case BotanicalLodLevel::VeryFar:      return "Very far (forest aggregate)";
        default:                              return "?";
    }
}
