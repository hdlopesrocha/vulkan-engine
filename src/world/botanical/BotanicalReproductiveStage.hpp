#pragma once

#include <cstddef>
#include <cstdint>

// Deterministic developmental sequence for a reproductive structure. Species
// may skip stages (e.g. wind-pollinated catkins, syconia) while the stage id
// remains stable over time.
enum class BotanicalReproductiveStage : std::uint8_t {
    BudFormation = 0,
    FlowerEmergence,
    Flowering,
    Pollinated,
    FruitFormation,
    FruitDevelopment,
    Maturation,
    SeedMaturity,
    DropOrPersistence,
    Count
};

inline constexpr std::size_t kBotanicalReproductiveStageCount =
    static_cast<std::size_t>(BotanicalReproductiveStage::Count);

const char* botanicalReproductiveStageName(BotanicalReproductiveStage stage);
const char* botanicalReproductiveStageKey(BotanicalReproductiveStage stage);
bool botanicalReproductiveStageFromKey(const char* key,
                                       BotanicalReproductiveStage& out);
