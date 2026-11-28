#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

// Triangle soup loaded from a Wavefront OBJ file. Texture coordinates and
// normals are ignored: the SDF is a pure distance field and the brush paints
// with triplanar mapping. Faces are triangulated with a fan, and negative
// (relative) OBJ indices are supported.
struct ObjMesh {
    std::vector<glm::vec3> vertices;
    std::vector<std::array<uint32_t, 3>> triangles;
};
