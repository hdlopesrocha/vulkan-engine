#pragma once

#include <cstdint>

// Geometry-only record of one reusable structural template node. World
// placement and material/appearance live on SdfSpatialInstance instead.
struct SdfStructuralNode {
    float sdf[8] = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    int32_t children[8] = {-1, -1, -1, -1, -1, -1, -1, -1};
    uint8_t childMask = 0u;
    uint8_t geometryFlags = 0u;
    uint8_t reserved = 0u;
    bool valid = false;
};
