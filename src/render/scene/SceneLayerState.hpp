#pragma once

#include <algorithm>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>

#include "src/geometry/octree/Model3DVersion.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/ThreadPool.hpp"
#include "src/render/scene/PendingDeleteEntry.hpp"

// One entry per Scene layer (index = Layer). Each layer tracks its own chunk
// registry + deferred-delete slots + generation pool, while the two shared
// IndirectRenderers (solid/water) are selected per layer via the Scene's
// LayerRendererType (LayersWidget). States are heap-allocated so PublishTarget
// references stay stable across vector growth.
struct SceneLayerState {
    std::unordered_map<NodeID, Model3DVersion> chunks;
    std::unordered_map<NodeID, PendingDeleteEntry> pendingDeletes;
    std::unique_ptr<std::recursive_mutex> mutex;
    std::unique_ptr<ThreadPool> genPool;
    SceneLayerState();
};
