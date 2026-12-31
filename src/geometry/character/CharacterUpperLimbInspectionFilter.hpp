#pragma once

#include "src/core/character/CharacterVisualizationMode.hpp"
#include "src/geometry/character/CharacterPrimitive.hpp"

// Task 08 upper-limb/hand visualization primitive filter for the 22 appended
// inspection modes. Non-upper-limb modes return true unchanged.
bool characterUpperLimbPrimitiveAllowed(CharacterVisualizationMode mode,
                                        const CharacterPrimitive& primitive);
