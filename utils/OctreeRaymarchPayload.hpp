#pragma once

#include <glm/glm.hpp>

// Device-only derived payload, one per stored node, written by
// OctreeDerive.comp and read by the hit ring. The host never fills this struct;
// it is declared here to keep the GPU stride and field order unambiguous.
// Must match RaymarchPayload in shaders/includes/octree/RaymarchPayload.glsl.
struct OctreeRaymarchPayload {
    glm::vec4 qef;    // xyz = QEF position, w = 1
    glm::vec4 normal; // xyz = QEF normal, w = 0
};

static_assert(sizeof(OctreeRaymarchPayload) == 32,
              "OctreeRaymarchPayload must stay 32 bytes (2 x vec4) to match "
              "the std430 RaymarchPayload in RaymarchPayload.glsl");
