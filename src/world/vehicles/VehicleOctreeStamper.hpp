#pragma once

#include <cstdint>
#include <string>

#include <glm/glm.hpp>

#include "src/world/vehicles/VehicleAssembly.hpp"

class Octree;

// Deterministically stamps every effectively visible leaf component of a
// VehicleAssembly into an existing octree layer through the existing
// Octree::apply SDF path and material brush painters. One call rebuilds the
// whole layer (root reset + ordered component stamps); no renderer or shader
// changes are involved.
class VehicleOctreeStamper {
public:
    struct Stats {
        size_t stamped = 0;
        size_t skippedHidden = 0;
        size_t skippedGroups = 0;
        uint64_t hash = 0;
    };

    static bool stamp(const VehicleAssembly& assembly, Octree& octree,
                      const glm::vec3& rootMin, float rootLength,
                      float scenePainterScale, float simplifier = 0.02f,
                      const glm::mat4& placement = glm::mat4(1.0f),
                      bool resetRoot = true,
                      Stats* stats = nullptr, std::string* error = nullptr);
};
