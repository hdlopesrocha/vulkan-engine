#pragma once

#include "src/core/character/CharacterVisualizationMode.hpp"
#include "src/geometry/character/CharacterPrimitive.hpp"

// Task 09 lower-limb/foot visualization primitive filter for the appended
// lower-limb inspection modes. Non-lower-limb modes return true unchanged.
bool characterLowerLimbPrimitiveAllowed(CharacterVisualizationMode mode,
                                        const CharacterPrimitive& primitive);
