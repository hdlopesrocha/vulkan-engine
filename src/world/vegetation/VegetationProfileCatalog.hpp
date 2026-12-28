#pragma once

#include <cstddef>
#include <vector>

#include "src/world/vegetation/VegetationProfile.hpp"

// Built-in data-driven vegetation profiles. The catalog is immutable; callers
// may copy and extend profiles without touching renderer code. Profile order is
// stable and is the bit index used by enabledProfileMask.
const std::vector<VegetationProfile>& defaultVegetationProfiles();

// Index of a profile id in defaultVegetationProfiles(), or profiles.size()
// when absent.
std::size_t vegetationProfileIndexById(const char* id);
