#pragma once

#include <cstdint>
#include <memory>
#include <cstdint>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/world/vehicles/VehicleAssembly.hpp"

class Octree;
class VehicleAdaptiveDetail;
class VehicleStampCache;

// Deterministically stamps every effectively visible leaf component of a
// VehicleAssembly into an existing octree layer through the existing
// Octree::apply SDF path and material brush painters. One call rebuilds the
// whole layer (root reset + ordered component stamps); no renderer or shader
// changes are involved.
class VehicleOctreeStamper {
public:
    struct Options {
        // When >= 0, material indices are assigned as
        // materialSlotBase + materialIndex into the reserved automotive table
        // range (compact per-node brush reference + shared PBR values).
        int materialSlotBase = -1;
        // Optional per-material absolute slot table (deduplicated across
        // instances). When non-null and sized to the assembly material count,
        // overrides materialSlotBase + materialIndex for each material.
        const std::vector<uint32_t>* materialSlots = nullptr;
        // Optional bounded compiled-SDF cache (immutable fields).
        VehicleStampCache* cache = nullptr;
        // Optional adaptive tile/detail policy (bounded hysteresis).
        VehicleAdaptiveDetail* adaptive = nullptr;
    };

    struct Stats {
        size_t stamped = 0;
        size_t skippedHidden = 0;
        size_t skippedGroups = 0;
        size_t adaptiveAdjusted = 0;
        uint64_t hash = 0;
    };

    static bool stamp(const VehicleAssembly& assembly, Octree& octree,
                      const glm::vec3& rootMin, float rootLength,
                      float scenePainterScale, float simplifier = 0.02f,
                      const glm::mat4& placement = glm::mat4(1.0f),
                      bool resetRoot = true,
                      Stats* stats = nullptr, std::string* error = nullptr,
                      const Options* options = nullptr);
};
