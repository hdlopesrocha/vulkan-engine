#pragma once

#include <cstdint>

#include "src/core/character/CharacterVisualizationMode.hpp"

// DigestiveMucosa is one shared anatomical layer across all digestive organs.
// Organ-focused digestive visualization modes must show only mucosa/internal
// detail groups belonging to the selected organ/system rather than the whole
// tract's mucosal shells, which would otherwise obscure isolated organ views.
bool characterVisualizationDigestiveMucosaAllowed(
    CharacterVisualizationMode mode, uint32_t surfaceGroup);
