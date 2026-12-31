#include "src/render/scene/SceneDebugOverlayController.hpp"

#include <mutex>
#include <unordered_set>
#include <vector>

#include "src/core/settings/Settings.hpp"
#include "src/render/scene/SceneRenderer.hpp"
#include "src/render/passes/debug/DebugCubeRenderer.hpp"
#include "src/render/passes/debug/DebugSDFRenderer.hpp"
#include "src/render/scene/world/World.hpp"

namespace scene {

void SceneDebugOverlayController::update(World& world, SceneRenderer& renderer,
                                         Settings& settings,
                                         bool contentLoading) {
    (void)world;
    if (contentLoading) return;

    const bool sdfOn = settings.showSDFDebug;
    const bool bboxOn = settings.showBoundingBoxes;
    const bool sdfWas =
        renderer.debugSDFRenderer && renderer.debugSDFRenderer->isEnabled();
    const bool bboxWas = renderer.boundingBoxRenderer &&
                         renderer.boundingBoxRenderer->isEnabled();
    if (sdfOn == sdfWas && bboxOn == bboxWas) return;

    // Off clears the retained per-chunk records inside setEnabled(false).
    if (renderer.debugSDFRenderer) renderer.debugSDFRenderer->setEnabled(sdfOn);
    if (renderer.boundingBoxRenderer) renderer.boundingBoxRenderer->setEnabled(bboxOn);

    // On: repopulate every live chunk once. Without this, an overlay switched
    // on mid-session would stay empty until each chunk happened to rebuild.
    if ((sdfOn && !sdfWas) || (bboxOn && !bboxWas)) {
        recollect(world, renderer);
    }
}

// One-shot re-collection for every live chunk. reemitLayer() walks the octree
// and hands us each chunk node without re-tessellating or uploading anything;
// collectDebugForChunk() then runs the enabled debug walks for the chunks that
// currently own a published mesh — exactly the set processNodeLayer collected
// for, so the overlay matches a build-time collection. Runs on the main thread,
// which is also where every octree mutation happens, so no node can be freed
// while the walks run.
void SceneDebugOverlayController::recollect(World& world, SceneRenderer& renderer) {
    Scene& scene = world.activeScene();
    const size_t layerCount = scene.layerCount();
    for (size_t i = 0; i < layerCount; ++i) {
        Layer* layerPtr = scene.layerAt(i);
        if (!layerPtr || !layerPtr->enabled()) continue;
        const Layer::Id layer = layerPtr->id();

        // Snapshot the live chunk ids (published chunks and their ancestor
        // cells) under the layer's map lock.
        std::unordered_set<NodeID> live;
        {
            std::lock_guard<std::recursive_mutex> lock(renderer.layerMutex(layer));
            const auto& chunks = renderer.layerChunks(layer);
            live.reserve(chunks.size());
            for (const auto& kv : chunks) live.insert(kv.first);
        }
        if (live.empty()) continue;

        // Keep one coherent shared tree read scope across reemit, lookup and
        // the debug walks. withLayerTreeReadLock makes nested requestSDFCubes/
        // requestBoundingBoxes/reemitLayer calls reuse this same lock, so a
        // raw OctreeNode* copied here can never outlive a page-out/reuse.
        LocalScene* localScene = dynamic_cast<LocalScene*>(&scene);
        if (localScene == nullptr) continue;
        localScene->withLayerTreeReadLock(*layerPtr, [&]() {
            localScene->reemitLayer(
                *layerPtr, [&](const OctreeNodeData& constData) {
                    if (!constData.node) return;
                    OctreeNodeData nd = constData;
                    const NodeID nid =
                        reinterpret_cast<NodeID>(nd.node);
                    if (live.find(nid) == live.end()) return;
                    renderer.collectDebugForChunk(
                        scene, layer, nid, nd, &renderer.layerGenPool(layer));
                });
        });
    }
}

} // namespace scene
