#pragma once

#include <cstddef>
#include <vector>

#include "src/world/insects/InvertebrateSpeciesProfile.hpp"

// Immutable representative Phase 16 catalogue. The simulation core accepts any
// caller-supplied profile vector; these entries are a representative default.
const std::vector<InvertebrateSpeciesProfile>&
defaultInvertebrateSpeciesProfiles();

std::size_t invertebrateSpeciesIndexById(const char* id);
