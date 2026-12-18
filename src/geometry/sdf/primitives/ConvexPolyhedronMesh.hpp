#pragma once

#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

// Local-space description of a convex polyhedron, centred on the origin.
// `vertices` should lie on (or inside) the unit sphere so the conservative
// bounding sphere below stays valid; `faces` are convex polygons listed in
// cyclic order (winding does not matter — the constructor orients them).
struct ConvexPolyhedronMesh {
    std::vector<glm::vec3> vertices;
    std::vector<std::vector<uint32_t>> faces;
};
