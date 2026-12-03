#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include <glm/glm.hpp>

#include "LayerImpostor.hpp"

class HeightMap;
class BoundingBox;

namespace tree {
class TreeHandler;
}

// CPU baking and biome placement for the procedural-tree impostor.
//
// The tree asset is generated once (tree::TreeHandler) and stamped at several
// terrain positions. The same generated skeleton/foliage is rasterized into
// the LayerImpostor atlas, so the billboard shown past Settings::impostorDistance
// matches the SDF geometry shown up close without a GPU readback.
namespace treeimpostor {

struct Spot {
    glm::vec3 position{0.0f};
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    float yaw = 0.0f;     // radians
    float scale = 1.0f;   // relative size variation (0.8..1.2)
    int material = -1;    // classified ground material at the spot
};

// Deterministic placement over the flat, grass-bearing terrain biomes. Returns
// at most `maxSpots` positions, at least one per grass biome band when the map
// exposes one, with a minimum spacing between trees. Returns an empty vector
// when the terrain has no grass band (e.g. a test scene).
std::vector<Spot> findBiomeSpots(const HeightMap& heightMap,
                                 const BoundingBox& mapBox,
                                 size_t maxSpots);

// Rasterizes the generated tree into a view atlas and records one impostor
// instance per spot. `worldHeight` is the nominal world height of a spot with
// scale 1. Returns null when the handler produced no geometry.
std::shared_ptr<LayerImpostor> bake(const tree::TreeHandler& handler,
                                    const std::vector<Spot>& spots,
                                    float worldHeight,
                                    uint32_t seed);

} // namespace treeimpostor
