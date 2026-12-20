#pragma once

#include <atomic>
#include <cstdint>
#include <glm/glm.hpp>

// Immutable shared per-node geometry/material payload. Nodes intern this
// value in OctreeNodePayloadPool so identical SDF lattices and material
// states share one allocation. Float keys canonicalize -0 to +0 and NaNs to a
// single quiet NaN; infinities keep their sign.
struct OctreeNodePayload {
    mutable std::atomic<uint32_t> references{1};
    int32_t brushIndex = -1;
    int32_t textureType = 0;
    glm::vec2 data{0.0f, 0.0f};
    glm::vec3 hsv{0.0f, 0.5f, 0.5f};
    float sdf[8] = {INFINITY, INFINITY, INFINITY, INFINITY,
                    INFINITY, INFINITY, INFINITY, INFINITY};

    OctreeNodePayload() = default;
    OctreeNodePayload(const OctreeNodePayload& other);
    OctreeNodePayload& operator=(const OctreeNodePayload& other);
};
