#include "src/world/botanical/BotanicalClimateZone.hpp"

const char* botanicalClimateZoneName(BotanicalClimateZone zone) {
    switch (zone) {
    case BotanicalClimateZone::Mediterranean: return "Mediterranean";
    case BotanicalClimateZone::Temperate: return "Temperate";
    case BotanicalClimateZone::Continental: return "Continental";
    case BotanicalClimateZone::Oceanic: return "Oceanic";
    case BotanicalClimateZone::Arid: return "Arid";
    case BotanicalClimateZone::SemiArid: return "Semi-Arid";
    case BotanicalClimateZone::Tropical: return "Tropical";
    case BotanicalClimateZone::Alpine: return "Alpine";
    case BotanicalClimateZone::Boreal: return "Boreal";
    case BotanicalClimateZone::Count: break;
    }
    return "Unknown";
}
