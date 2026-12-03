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

// One cohesive forest patch: a cluster of spots inside a grass-biome region.
struct ForestPatch {
    glm::vec2 center{0.0f};   // world XZ centroid
    float radius = 0.0f;      // world-space radius of the patch
    int material = -1;        // dominant grass material of the patch
    size_t cells = 0;         // coarse placement cells in the compact core
    size_t trees = 0;         // stamped instances assigned to the patch
    float meanScore = 0.0f;   // mean placement potential (diagnostics)
};

struct ForestLayout {
    std::vector<Spot> spots;
    std::vector<ForestPatch> patches;
};

// Deterministic forest placement over the flat, grass-bearing terrain biomes.
// A low-frequency noise field selects several separated groves; within each
// grove the spots are scattered with a minimum trunk spacing. `maxTrees` is the
// total instance budget. The same generated tree is intended to be stamped at
// every returned spot. Returns an empty layout when the terrain has no grass
// band (e.g. a test scene).
ForestLayout findForests(const HeightMap& heightMap,
                         const BoundingBox& mapBox,
                         size_t maxTrees);

// Rasterizes the generated tree into a view atlas and records one impostor
// instance per spot. `worldHeight` is the nominal world height of a spot with
// scale 1. Returns null when the handler produced no geometry.
std::shared_ptr<LayerImpostor> bake(const tree::TreeHandler& handler,
                                    const std::vector<Spot>& spots,
                                    float worldHeight,
                                    uint32_t seed);

} // namespace treeimpostor
