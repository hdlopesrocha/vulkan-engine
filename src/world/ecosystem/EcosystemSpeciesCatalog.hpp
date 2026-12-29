#pragma once

#include <cstddef>
#include <vector>

#include "src/world/ecosystem/EcosystemSpeciesProfile.hpp"

// Built-in representative ecological species profiles. The catalogue is
// immutable; callers may copy profiles into an EcosystemField without touching
// renderer code. Order is stable and corresponds to enabledSpeciesMask bits.
const std::vector<EcosystemSpeciesProfile>& defaultEcosystemSpeciesProfiles();

// Index of an id in defaultEcosystemSpeciesProfiles(), or size() when absent.
std::size_t ecosystemSpeciesIndexById(const char* id);
