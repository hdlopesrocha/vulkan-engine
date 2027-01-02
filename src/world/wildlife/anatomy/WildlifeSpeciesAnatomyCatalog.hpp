#pragma once

#include <vector>

#include "src/world/wildlife/WildlifeSpeciesProfile.hpp"
#include "src/world/wildlife/anatomy/WildlifeSpeciesAnatomy.hpp"

// Immutable default species anatomy catalogue keyed by the stable species ids
// of WildlifeSpeciesCatalog (red_deer ... bumblebee). Schema data lives here,
// separate from primitive emission in WildlifeAnatomyBuilder. Unknown/custom
// profiles receive a sanitized generic fallback whose flagged features follow
// the profile's explicit hasWings/hasTail/hasEars/hasAntlers/hasHorns flags.
const std::vector<WildlifeSpeciesAnatomy>& defaultWildlifeSpeciesAnatomies();

// Returns the explicit default anatomy for id, or nullptr when absent.
const WildlifeSpeciesAnatomy* defaultWildlifeSpeciesAnatomyById(const char* id);

// Applies the profile's explicit anatomy-presence flags to an anatomy copy
// (suppressing/adding flagged features) and sanitizes it. Profile dimensions,
// palette and simulation traits are never modified.
void applyWildlifeProfileAnatomyFlags(WildlifeSpeciesAnatomy& anatomy,
                                      const WildlifeSpeciesProfile& profile);

// Resolves the effective anatomy for a profile. When anatomyOverride is
// non-null it is copied (allowing tests/tools to edit anatomy inputs), then
// profile flags are applied and the result is sanitized and content-hashed.
WildlifeSpeciesAnatomy resolveWildlifeSpeciesAnatomy(
    const WildlifeSpeciesProfile& profile,
    const WildlifeSpeciesAnatomy* anatomyOverride = nullptr);
