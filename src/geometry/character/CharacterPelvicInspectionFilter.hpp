#pragma once

#include "src/core/character/CharacterVisualizationMode.hpp"
#include "src/geometry/character/CharacterPrimitive.hpp"

// Task 07 pelvic-girdle visualization primitive filter for the appended pelvic
// inspection modes. Separates left/right hip bones, ilium/ischium/pubis,
// acetabular parts (including the subtractive cup/notch cuts), obturator
// boundary rami, sacroiliac joints, pubic symphysis, pelvic ligaments owned by
// FasciaCatalogue, pelvic-floor muscles and pelvic inlet/outlet/cross-section
// bone views. Non-pelvic modes return true.
bool characterPelvicPrimitiveAllowed(CharacterVisualizationMode mode,
                                     const CharacterPrimitive& primitive);
