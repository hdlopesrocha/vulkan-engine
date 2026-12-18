#pragma once

#include "src/world/trees/TreeParameters.hpp"
#include "src/world/trees/species/TreeAgeProfile.hpp"
#include "src/world/trees/species/TreeSpeciesProfile.hpp"

namespace tree {

// Applies an age profile's scalar morphology changes to a parameter snapshot.
void applyTreeAgeProfile(const TreeAgeProfile& age, TreeParameters& params);

// Copies a species profile into `params` for the requested age stage and seed,
// then applies deterministic individual variation. The registry profile is
// never mutated.
void applyTreeSpeciesProfile(const TreeSpeciesProfile& profile,
                             TreeAgeStage ageStage, TreeParameters& params);

TreeParameters treeSpeciesParameters(TreeSpeciesId id, TreeAgeStage ageStage,
                                     int seed = 42);

// Continuous age variant: `age` spans 0 (Sapling) .. 4 (Ancient) and
// interpolates the adjacent stage profiles.
TreeParameters treeSpeciesParameters(TreeSpeciesId id, float age,
                                     int seed = 42);

// Interpolates and applies an age stage without mutating the profile.
void applyTreeSpeciesAge(const TreeSpeciesProfile& profile, float age,
                         TreeParameters& params);

} // namespace tree
