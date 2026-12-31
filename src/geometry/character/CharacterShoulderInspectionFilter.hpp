#pragma once

#include "src/core/character/CharacterVisualizationMode.hpp"
#include "src/geometry/character/CharacterPrimitive.hpp"

// Task 04 shoulder-girdle visualization primitive filter for the appended
// shoulder inspection modes. Separates left/right girdles, clavicles,
// scapulae, anterior/posterior scapular surfaces, spine, acromion, coracoid,
// glenoid, SC/AC/GH joints and their ligaments, the rotator cuff,
// scapulothoracic context and landmark/LOD views. Non-shoulder modes return
// true.
bool characterShoulderPrimitiveAllowed(CharacterVisualizationMode mode,
                                       const CharacterPrimitive& primitive);
