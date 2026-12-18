#pragma once

#include <vector>

#include <glm/glm.hpp>

#include "src/geometry/octree/Octree.hpp"
#include "src/world/trees/TreeImpostorSolid.hpp"

// Sanctuary of Christ the King (Cristo Rei), Alto do Pragal, Almada.
//
// Modelled in metres from the documented architecture: a 25 x 25 m square
// base tapering to ~20.5 m, four hollow corner piers joined by four
// semicircular arches (crown 75 m), a 79.3 m terrace, a 2.7 m statue platform
// and the 28 m figure (arm span also 28 m) whose feet are at 82 m. Total
// height 110 m. The figure faces north over the Tagus toward Lisbon; there is
// no crown or halo, and the feet are hidden by the fluted tunic.
//
// The pedestal is exposed light concrete; the statue is darker bush-hammered
// concrete; the chapel walls are ochre and the terrace/platform trim is blue
// azulejo. The model stamp is intentionally local (the loader supplies the
// world position on the Lisbon map) and the impostor solids mirror the same
// silhouette for the far billboard.
class CristoReiModel {
public:
    static constexpr float kBaseWidth = 25.0f;
    static constexpr float kTopWidth = 20.5f;
    static constexpr float kArchCrown = 75.0f;
    static constexpr float kTerraceY = 79.3f;
    static constexpr float kStatuePlatformY = 82.0f;
    static constexpr float kStatueHeight = 28.0f;
    static constexpr float kTotalHeight = 110.0f;
    static constexpr float kArmSpan = 28.0f;

    // Stamps the whole monument (plateau, terraces, pedestal, chapel, statue)
    // with `base` at the plaza/terrace top (the documented 113 m site level).
    static void stamp(Octree& octree,
                      Octree::OctreeNodeDataHandler& updateHandler,
                      Octree::OctreeNodeDataHandler& deleteHandler,
                      const glm::vec3& base);

    // Canonical solids used to bake the far impostor. The local origin is the
    // monument base at ground level; y runs 0..~110 and the statue faces -Z.
    static std::vector<treeimpostor::Solid> impostorSolids();
};
