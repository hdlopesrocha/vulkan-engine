#pragma once

#include <cstdint>

enum class BotanicalRegenerationStrategy : std::uint8_t {
    Seed = 0,
    Resprout,
    SeedAndResprout,
    Rhizome,
    WindSeed,
    Count
};

const char* botanicalRegenerationStrategyName(
    BotanicalRegenerationStrategy strategy);
