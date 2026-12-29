#pragma once

#include "src/geometry/procedural/ProceduralTextureSettings.hpp"
#include "src/world/botanical/BotanicalBarkProfile.hpp"
#include "src/world/botanical/BotanicalWoodProfile.hpp"
#include "src/world/trees/TreeParameters.hpp"

// Bridge from species bark/wood profiles into the existing procedural
// material settings and TreeParameters snapshot. Material-only edits through
// this bridge never alter generation topology fields.
class BotanicalBarkMaterial {
public:
    static void applyToSettings(const BotanicalBarkProfile& profile,
                                ProceduralTextureSettings& settings);
    static void applyToTreeParameters(const BotanicalBarkProfile& bark,
                                      const BotanicalWoodProfile& wood,
                                      tree::TreeParameters& parameters);
};
