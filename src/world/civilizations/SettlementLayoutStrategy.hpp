#pragma once

#include <cstdint>
#include <string>

// Configured settlement geometric layout strategy. These are labels for the
// planner's geometric assumptions, not historical-accuracy claims or road
// generators. The actual road geometry always comes from the supplied
// LinearFeatureNetwork.
enum class SettlementLayoutStrategy : std::uint8_t {
    LinearVillage = 0, // one frontage strip along an existing road
    CompactBlock,      // bounded block(s) subdivided from supplied fronts/edges
    IrregularRural,    // explicit irregular block boundaries or auto strips
    Count
};

inline const char* settlementLayoutStrategyName(SettlementLayoutStrategy value) {
    switch (value) {
        case SettlementLayoutStrategy::LinearVillage: return "linear-village";
        case SettlementLayoutStrategy::CompactBlock: return "compact-block";
        case SettlementLayoutStrategy::IrregularRural: return "irregular-rural";
        default: return "linear-village";
    }
}

inline SettlementLayoutStrategy settlementLayoutStrategyFromName(
    const std::string& name) {
    if (name == "compact-block" || name == "compactblock") {
        return SettlementLayoutStrategy::CompactBlock;
    }
    if (name == "irregular-rural" || name == "irregularrural" ||
        name == "irregular") {
        return SettlementLayoutStrategy::IrregularRural;
    }
    return SettlementLayoutStrategy::LinearVillage;
}
