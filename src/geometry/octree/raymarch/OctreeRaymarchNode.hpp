#pragma once

#include <glm/glm.hpp>

// One flattened octree node consumed by the split SDF raymarch passes
// (shaders/renderer/octree/OctreeRaymarch{Trace,Shade,WaterShade}.frag).
// Field-for-field mirror of the
// shader's `RaymarchNode` struct (shaders/includes/octree/RaymarchNodeRecord.glsl):
// 8 corner samples, the node cube, plus the material/mapping payload the
// surface shader needs to shade a hit without any rasterized vertex data.
// The table stores SURFACE nodes only (plus one root entry per layer). A
// non-surface child is not stored; its SpaceType is packed into the parent's
// flags so the shader can skip both Empty and Solid leaf regions (neither can
// contain an isosurface crossing). Surface children dropped by the node cap
// are marked in the parent's pruned mask and fall back to the parent's
// trilinear field, which keeps truncation uniform across the tree instead of
// failing the whole table.
//
// Child header (compact): a node's stored Surface children are appended
// contiguously by the builder, so the record only needs the first index
// (meta.y = childBase) plus an 8-bit presence mask (hsv1.w). Slot s resolves
// to childBase + popcount(mask & ((1 << s) - 1)). A node with no stored child
// keeps childBase = 0 and mask = 0.
struct OctreeRaymarchNode {
    glm::vec4 sdf0;        // sdf[0..3]
    glm::vec4 sdf1;        // sdf[4..7]
    glm::vec4 cubeMinSize; // xyz = node cube min, w = edge length
    glm::ivec4 meta;       // x = lod (host) / resolved material (derived), y = childBase,
                           // z = brushIndex, w = flags
    glm::vec4 hsv0;        // hsv.xyz, textureType
    glm::vec4 hsv1;        // data.xy (src/geometry/mapping/UV scale), z = 1/Lipschitz bound (derived),
                           // w = childMask (bit s = slot s has a stored child)
};

static_assert(sizeof(OctreeRaymarchNode) == 96,
              "OctreeRaymarchNode must stay 96 bytes (6 x vec4) to match the "
              "std430 RaymarchNode in RaymarchNodeRecord.glsl");
