#include "src/world/botanical/BotanicalRootOrder.hpp"

const char* botanicalRootOrderName(BotanicalRootOrder order) {
    switch (order) {
        case BotanicalRootOrder::Collar:    return "Root collar";
        case BotanicalRootOrder::Primary:   return "Primary roots";
        case BotanicalRootOrder::Secondary: return "Secondary roots";
        case BotanicalRootOrder::Tertiary:  return "Tertiary roots";
        case BotanicalRootOrder::Fine:      return "Fine roots";
        default:                            return "?";
    }
}
