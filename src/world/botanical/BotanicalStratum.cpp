#include "src/world/botanical/BotanicalStratum.hpp"

const char* botanicalStratumName(BotanicalStratum stratum) {
    switch (stratum) {
        case BotanicalStratum::Canopy:          return "Canopy";
        case BotanicalStratum::Subcanopy:       return "Subcanopy";
        case BotanicalStratum::UnderstoryShrub: return "Understory shrub";
        case BotanicalStratum::Herbaceous:      return "Herbaceous";
        case BotanicalStratum::Ground:          return "Ground cover";
        case BotanicalStratum::Litter:          return "Litter";
        default:                                return "?";
    }
}
