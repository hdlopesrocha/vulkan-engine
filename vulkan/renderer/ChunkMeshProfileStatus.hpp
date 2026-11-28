#pragma once

#include <cstdint>

// Per-chunk mesh-build profile status. Written by the worker/render threads
// after each GPU topology build and read by the ImGui overlay / log reporting.
enum class ChunkMeshProfileStatus : uint8_t {
    Built = 0,  // geometry published (indexCount >= 3)
    Empty = 1,  // valid rebuilt revision with no triangles
    Failed = 2, // span/overflow/invalid-slot failure; chunk not published
};
