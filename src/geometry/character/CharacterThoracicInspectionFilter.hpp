#pragma once

#include "src/core/character/CharacterVisualizationMode.hpp"
#include "src/geometry/character/CharacterPrimitive.hpp"

// Task 06 thoracic-cage visualization primitive filter for the appended
// thoracic inspection modes. Separates osseous ribs, true/false/floating rib
// subsets, costal cartilages (Cartilage style on rib bones), sternum regions
// (Bone + junction cartilage on Sternum), thoracic vertebra / rib / sternal
// articulation context and thoracic-cage ligaments owned by FasciaCatalogue.
// Non-thoracic modes return true.
bool characterThoracicPrimitiveAllowed(CharacterVisualizationMode mode,
                                       const CharacterPrimitive& primitive);
