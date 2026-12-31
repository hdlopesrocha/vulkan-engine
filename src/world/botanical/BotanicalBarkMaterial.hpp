#pragma once

#include "src/geometry/procedural/ProceduralTextureSettings.hpp"
#include "src/world/botanical/BotanicalBarkProfile.hpp"
#include "src/world/botanical/BotanicalWoodProfile.hpp"
#include "src/world/trees/TreeParameters.hpp"
#include "src/world/trees/species/BarkProfile.hpp"

// Bridge from species bark/wood profiles into the existing procedural
// material settings and TreeParameters snapshot. Appearance application only
// writes bark material fields; explicit morphology application owns the bark
// profile's trunk twist/knot geometry contributions and is only called during
// species profile construction (never by material-only edits).
class BotanicalBarkMaterial {
public:
    static void applyToSettings(const BotanicalBarkProfile& profile,
                                ProceduralTextureSettings& settings);

    // Appearance-only: writes the legacy bark material base, bark colours,
    // roughness, fissure, cork, peel, plate and bark-type fields. Never writes
    // trunkTwist/trunkKnotTendency or any root/branch/crown/feature geometry.
    static void applyAppearanceToTreeParameters(
        const BotanicalBarkProfile& bark, const BotanicalWoodProfile& wood,
        tree::TreeParameters& parameters);

    // Geometry/profile-only: contributes bark twist/knot morphology with max
    // semantics so an authored geometry value is never lowered. Call only at
    // species preset/profile construction.
    static void applyMorphologyToTreeParameters(
        const BotanicalBarkProfile& bark, tree::TreeParameters& parameters);

    // Species-profile morphology: applies the tree BarkProfile's twist
    // contribution (max semantics). The species trunk profile remains
    // authoritative for trunkKnotTendency, matching pre-Task-24 preset output.
    static void applyMorphologyToTreeParameters(
        const tree::BarkProfile& bark, tree::TreeParameters& parameters);

    // Source-compatible wrapper retained as appearance-only.
    static void applyToTreeParameters(const BotanicalBarkProfile& bark,
                                      const BotanicalWoodProfile& wood,
                                      tree::TreeParameters& parameters);
};
