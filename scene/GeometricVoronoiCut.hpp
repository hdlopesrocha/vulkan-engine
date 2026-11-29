#pragma once

#include <cstddef>
#include <vector>

#include "../types/MaterialProperties.hpp"
#include "../utils/OctreeRaymarchTable.hpp"

namespace scene {

// Bakes pattern-4 (Voronoi) materials into the raymarch node SDFs as sharp 3D
// cell fragments. For every node painted with a geometric-Voronoi material,
// the 8 corner samples become:
//
//   sdf = max(primarySdf, voronoiCellSdf)
//
// where the Voronoi field is negative inside a cell and positive in the border
// gap. Adjacent nodes evaluate the same world-space field, so shared corners
// stay continuous. The function is idempotent enough for the table lifetime:
// the table is rebuilt from the octree before every call.
//
// Returns the number of nodes that were modified.
size_t applyGeometricVoronoiCuts(
    OctreeRaymarchTable& table,
    const std::vector<MaterialProperties>& materials);

} // namespace scene
