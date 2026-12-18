#pragma once

#include <span>

#include "src/world/trees/species/TreeSpeciesProfile.hpp"

namespace tree {

// Process-lifetime immutable registry of built-in species profiles.
class TreeSpeciesRegistry {
public:
    static const TreeSpeciesProfile& profile(TreeSpeciesId id);
    static std::span<const TreeSpeciesProfile> profiles();
    static bool contains(TreeSpeciesId id);
};

} // namespace tree
