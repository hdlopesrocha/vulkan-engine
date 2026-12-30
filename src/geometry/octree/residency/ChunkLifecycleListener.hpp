#pragma once

#include "src/geometry/octree/residency/ChunkLifecycleEvent.hpp"

// Optional non-owning listener for CPU-side attach/detach/save/load lifecycle
// events. Listeners are invoked outside manager metadata locks and tree locks.
class ChunkLifecycleListener {
public:
    virtual ~ChunkLifecycleListener() = default;
    virtual void onChunkLifecycleEvent(const ChunkLifecycleEvent& event) = 0;
};
