#pragma once

#include <glm/glm.hpp>
#include <cmath>
#include <cstdint>

// Geometry + appearance snapshot of one OctreeNode used by the CPU compression
// subsystem. Geometry identity compares only sdf[], children[] and geometry
// type bits; brush/texture/hsv/data/lod remain per-instance appearance data.
struct SdfSourceNode {
    float sdf[8] = {INFINITY, INFINITY, INFINITY, INFINITY,
                    INFINITY, INFINITY, INFINITY, INFINITY};
    int32_t children[8] = {-1, -1, -1, -1, -1, -1, -1, -1};
    int32_t brushIndex = -1;
    int32_t textureType = 0;
    glm::vec2 data{0.0f, 0.0f};
    glm::vec3 hsv{0.0f, 0.5f, 0.5f};
    uint8_t bits = 0;
    uint8_t lod = 0;
    uint8_t chunkLod = 0;
    uint32_t version = 0;

    uint8_t geometryFlags() const { return static_cast<uint8_t>(bits & 0x03u); }
    bool isLeaf() const {
        for (int32_t c : children) if (c >= 0) return false;
        return true;
    }
};
