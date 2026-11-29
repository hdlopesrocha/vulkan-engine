#pragma once

#include <glm/glm.hpp>

// Deterministic 3D Voronoi cell field used by the baked secondary-SDF path.
//
// The field is negative inside a cell (away from its borders) and positive in
// the border gap:
//
//   borderDist = 0.5 * (F2 - F1)        // distance to the nearest cell wall
//   sd         = (borderDist - gap) * cellSize
//
// with F1/F2 the two nearest jittered-lattice feature distances. The zero set
// is a set of flat cell walls; there is no smoothing, so the fragments keep
// sharp edges. The search is a 3x3x3 neighbourhood, which contains the two
// nearest feature points for a jittered lattice in the configurations used by
// the editor pattern.
float voronoiCellSdf(const glm::vec3& p, float cellSize, float borderGap);
