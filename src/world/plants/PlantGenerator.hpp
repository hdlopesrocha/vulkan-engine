#pragma once

#include <cstddef>
#include <cstdint>

#include "src/world/trees/TreeHandler.hpp"
#include "src/world/plants/PlantFamily.hpp"

// Generates a desert plant as a TreeHandler-compatible model so the existing
// whole-plant capsule union (TreeGeometry), octree stamping, leaf-card builder
// (FoliageSystem) and impostor baker (treeimpostor::bakeAtlas) all work
// unchanged. Geometry is normalized with the root at the origin and +Y up.
namespace plantbiome {

// Replaces handler.params, handler.generator.nodes/foliage and handler.stats
// with the deterministic plant model for family/generation. `seed` offsets the
// model identity (used by PlantCache for atlas revisions); the Fibonacci
// pattern counts come from plantInfo().
void generatePlant(PlantFamily family, size_t generation, uint32_t seed,
                   tree::TreeHandler& handler);

} // namespace plantbiome
