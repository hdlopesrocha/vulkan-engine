#pragma once

#include <cstdint>
#include <string>

// Per-layer CPU/octree resource snapshot used by MP4 export stats JSON and
// diagnostics. Memory values are conservative byte estimates from node counts
// and owned payload pools; impostor/foliage memory is reported separately.
struct SceneLayerStatistics {
    int id = -1;
    std::string name;
    std::string renderer;
    bool enabled = true;
    bool hasOctree = false;
    uint64_t octreeNodes = 0;
    uint64_t octreeMemoryBytes = 0;
    uint64_t impostorInstances = 0;
    uint64_t impostorMemoryBytes = 0;
    uint64_t foliageTransforms = 0;
    uint64_t foliageCards = 0;
    uint64_t foliageMemoryBytes = 0;
};
