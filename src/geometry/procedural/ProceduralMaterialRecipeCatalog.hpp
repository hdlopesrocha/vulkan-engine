#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

#include "src/geometry/procedural/ProceduralMaterialRecipe.hpp"
#include "src/geometry/procedural/ProceduralTextureSettings.hpp"

// Curated procedural material recipe library: all newly authored subtype
// materials plus representative existing catalogue recipes across every
// requested category. Each entry maps to one named per-material GLSL file in
// shaders/includes/procedural/materials/<category>/.
const std::vector<ProceduralMaterialRecipe>& proceduralMaterialRecipes();
const ProceduralMaterialRecipe* findProceduralMaterialRecipe(
    std::string_view id);
// Applies a recipe to an editable profile record: existing-profile recipes
// reset the base profile defaults; new-subtype recipes apply the authored
// subtype defaults (palette, structure, surface response, displacement) and
// select the subtype. Returns false for an out-of-range recipe index.
bool applyProceduralMaterialRecipe(uint32_t recipeIndex, uint32_t baseProfile,
                                   ProceduralTextureSettings& out);
