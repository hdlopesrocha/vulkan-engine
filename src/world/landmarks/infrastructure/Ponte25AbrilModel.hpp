#pragma once

#include <vector>

#include <glm/glm.hpp>

#include "src/geometry/octree/Octree.hpp"
#include "src/world/trees/TreeImpostorSolid.hpp"

// Ponte 25 de Abril (formerly Ponte Salazar), Lisbon.
//
// Steel suspended structure only, modelled in metres from the documented
// 1966/1999 geometry: 2,277.64 m anchorage to anchorage, 483.42 m side spans,
// a 1,012.88 m main span, 190.47 m towers, a 10.70 m deep stiffening truss,
// 16 m between truss planes, 24.5 m road deck, 70 m navigation clearance and
// the post-1999 second cable pair 3.70 m above the original one. Local +X is
// north along the bridge, +Z is east, y=0 is the Tagus surface.
//
// The near representation is the stamped SDF. The far impostor is baked only
// from the main span (towers, deck, cables): at hand-off distance the approach
// trusses are a few pixels wide, while the suspension span is the recognisable
// silhouette.
class Ponte25AbrilModel {
public:
    static constexpr float kMainSpan = 1012.88f;
    static constexpr float kSideSpan = 483.42f;
    static constexpr float kSouthBackstay = 98.64f;
    static constexpr float kNorthBackstay = 99.64f;
    static constexpr float kTowerHeight = 190.47f;
    static constexpr float kClearance = 70.0f;
    static constexpr float kTrussDepth = 10.70f;
    static constexpr float kRoadY = 81.0f;
    static constexpr float kTrussHalfWidth = 8.0f;
    static constexpr float kDeckHalfWidth = 12.25f;
    static constexpr float kMainSpanHalf = 0.5f * kMainSpan;
    static constexpr float kSouthAnchorageX =
        -kMainSpanHalf - kSideSpan - kSouthBackstay;
    static constexpr float kNorthAnchorageX =
        kMainSpanHalf + kSideSpan + 2.0f * kNorthBackstay;

    // `center` is the tower midpoint at the water surface; `yawRadians`
    // rotates local +X onto the northbound bridge axis.
    static void stamp(Octree& octree,
                      Octree::OctreeNodeDataHandler& updateHandler,
                      Octree::OctreeNodeDataHandler& deleteHandler,
                      const glm::vec3& center, float yawRadians);

    // Canonical main-span solids for the far impostor: local +X along the
    // bridge, x in [-506.44, +506.44], y 0..190.47.
    static std::vector<treeimpostor::Solid> impostorSolids();
};
