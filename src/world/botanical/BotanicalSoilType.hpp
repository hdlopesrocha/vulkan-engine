#pragma once

// Configurable soil texture/drainage classes for the environmental field.
// Retention, drainage and infiltration are bounded [0,1] procedural
// coefficients, not soil-survey measurements.
enum class BotanicalSoilType : unsigned char {
    Sand = 0,
    SandyLoam,
    Loam,
    SiltLoam,
    Clay,
    Peat,
    Rocky,
    Count
};

const char* botanicalSoilTypeName(BotanicalSoilType type);
float botanicalSoilRetention(BotanicalSoilType type);
float botanicalSoilDrainage(BotanicalSoilType type);
float botanicalSoilInfiltration(BotanicalSoilType type);
