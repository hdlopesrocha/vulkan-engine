#pragma once

#include <array>

#include "src/world/scenes/SceneLoaderCallback.hpp"
#include "src/world/scenes/SceneCameraPose.hpp"
#include "src/geometry/octree/Octree.hpp"

// Dedicated surface-texture-mapping test scene. Contains:
//   A) Sphere (closed surface, chart coverage/singularities)
//   B) Torus (geodesic transport, angular continuity, overlap)
//   C) Complex rock terrain (high curvature, irregular organic shape)
//   D) Recursive SDF CSG composition (smooth union/intersection/subtraction,
//      thin capsule, clipped sharp edges, cave/overhang)
//   E) Wide wavy terrain slab with coarser tiles (chunk boundaries and LoD)
// All objects share one material so switching the global mapping algorithm
// changes texture coordinates without touching geometry or material data.
class SurfaceMappingTestLoader : public SceneLoaderCallback {
public:
    void setMaterialBrushes(const std::array<int, 2>& brushes) {
        materialBrushes_ = brushes;
    }

    void loadScene(
        std::vector<Octree*>& octrees,
        std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
        std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) override;

    SceneCameraPose cameraPose() const override;

private:
    std::array<int, 2> materialBrushes_{0x7fffffff, 0x7fffffff};
};
