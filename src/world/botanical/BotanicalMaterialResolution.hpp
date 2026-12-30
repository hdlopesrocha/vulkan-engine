#pragma once

#include <string>

#include "src/core/types/BrushIndex.hpp"
#include "src/world/botanical/BotanicalMaterialMode.hpp"

// Result of deterministic semantic material resolution. A resolution is either
// available with an explicit mode/base/brush, or known-but-unavailable with no
// invented index (base/brush stay -1 and unavailableReason explains why).
// `fallbackReason` is non-empty only for an explicit verified legacy-image
// fallback of a known species whose procedural profile is not implemented.
struct BotanicalMaterialResolution {
    std::string semanticId;
    BotanicalMaterialMode mode = BotanicalMaterialMode::Count;
    int base = -1;
    int brush = -1;
    std::string profileSpeciesId;
    std::string fallbackReason;
    std::string unavailableReason;
    bool available = false;

    bool resolved() const {
        return available && base >= 0 && isValidBrush(brush) &&
               (mode == BotanicalMaterialMode::Procedural
                    ? isProceduralBrush(brush) &&
                          brushBaseIndex(brush) == base
                    : mode == BotanicalMaterialMode::LegacyImage &&
                          !isProceduralBrush(brush) && brush == base);
    }
    bool operator==(const BotanicalMaterialResolution&) const = default;
};
