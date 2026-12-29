#pragma once

#include <cstddef>
#include <vector>

#include "src/world/wildlife/WildlifeSpeciesProfile.hpp"

// Immutable representative wildlife species catalogue for Phase 15. The
// simulation core accepts any caller-supplied vector of profiles; these entries
// are only a representative extensible default catalogue.
const std::vector<WildlifeSpeciesProfile>& defaultWildlifeSpeciesProfiles();

// Returns the index of the profile with id, or profiles.size() when absent.
std::size_t wildlifeSpeciesIndexById(const char* id);
