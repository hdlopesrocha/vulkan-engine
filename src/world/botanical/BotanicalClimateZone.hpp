#pragma once

// Continuous Köppen-like climatic zone vocabulary used by the botanical
// environmental foundation. Zones are scored as continuous weights, never
// exclusive hard map cells.
enum class BotanicalClimateZone : unsigned char {
    Mediterranean = 0,
    Temperate,
    Continental,
    Oceanic,
    Arid,
    SemiArid,
    Tropical,
    Alpine,
    Boreal,
    Count
};

const char* botanicalClimateZoneName(BotanicalClimateZone zone);
