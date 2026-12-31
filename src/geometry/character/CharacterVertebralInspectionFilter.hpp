#pragma once

#include "src/core/character/CharacterVisualizationMode.hpp"
#include "src/geometry/character/CharacterPrimitive.hpp"

// Task 05 vertebral inspection primitive filter: separates the shared Bone
// layer into bones, discs and regional columns, and identifies spinal
// ligament primitives owned by the existing FasciaCatalogue architecture.
// Non-vertebral modes return true so callers only apply this for vertebral
// visualization modes (characterVisualizationIsVertebralMode).
bool characterVertebralPrimitiveAllowed(CharacterVisualizationMode mode,
                                        const CharacterPrimitive& primitive);
