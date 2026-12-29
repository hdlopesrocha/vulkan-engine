#include "src/world/botanical/BotanicalSoilType.hpp"

const char* botanicalSoilTypeName(BotanicalSoilType type) {
    switch (type) {
    case BotanicalSoilType::Sand: return "Sand";
    case BotanicalSoilType::SandyLoam: return "SandyLoam";
    case BotanicalSoilType::Loam: return "Loam";
    case BotanicalSoilType::SiltLoam: return "SiltLoam";
    case BotanicalSoilType::Clay: return "Clay";
    case BotanicalSoilType::Peat: return "Peat";
    case BotanicalSoilType::Rocky: return "Rocky";
    case BotanicalSoilType::Count: break;
    }
    return "Unknown";
}

float botanicalSoilRetention(BotanicalSoilType type) {
    switch (type) {
    case BotanicalSoilType::Sand: return 0.18f;
    case BotanicalSoilType::SandyLoam: return 0.36f;
    case BotanicalSoilType::Loam: return 0.55f;
    case BotanicalSoilType::SiltLoam: return 0.66f;
    case BotanicalSoilType::Clay: return 0.80f;
    case BotanicalSoilType::Peat: return 0.88f;
    case BotanicalSoilType::Rocky: return 0.12f;
    case BotanicalSoilType::Count: break;
    }
    return 0.50f;
}

float botanicalSoilDrainage(BotanicalSoilType type) {
    switch (type) {
    case BotanicalSoilType::Sand: return 0.92f;
    case BotanicalSoilType::SandyLoam: return 0.76f;
    case BotanicalSoilType::Loam: return 0.55f;
    case BotanicalSoilType::SiltLoam: return 0.40f;
    case BotanicalSoilType::Clay: return 0.18f;
    case BotanicalSoilType::Peat: return 0.24f;
    case BotanicalSoilType::Rocky: return 0.86f;
    case BotanicalSoilType::Count: break;
    }
    return 0.50f;
}

float botanicalSoilInfiltration(BotanicalSoilType type) {
    switch (type) {
    case BotanicalSoilType::Sand: return 0.86f;
    case BotanicalSoilType::SandyLoam: return 0.70f;
    case BotanicalSoilType::Loam: return 0.54f;
    case BotanicalSoilType::SiltLoam: return 0.42f;
    case BotanicalSoilType::Clay: return 0.18f;
    case BotanicalSoilType::Peat: return 0.30f;
    case BotanicalSoilType::Rocky: return 0.74f;
    case BotanicalSoilType::Count: break;
    }
    return 0.50f;
}
