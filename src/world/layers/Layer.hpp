#pragma once

#include <memory>
#include <mutex>
#include <string>

#include "src/world/layers/LayerImpostor.hpp"
#include "src/world/layers/LayerRendererType.hpp"

class Octree;
struct LayerFoliage;

// One scene layer. A layer owns its octree (shared: worker tasks keep a
// reference while they walk it) and selects which renderer publishes its
// chunks (Solid / Water / Video).
//
// `Id` is a stable key used only where a value must outlive the object or
// cross a boundary: the wire protocol's layer byte, the GPU per-layer state
// arrays and the settings/undo history. It is NOT the layer's position in the
// scene — layers can be removed and appended, so callers that have a position
// use Scene::layerAt(), and callers that have an id use Scene::findLayer().
class Layer {
public:
    using Id = int;

    Layer(Id id, std::string name, LayerRendererType renderer,
          std::shared_ptr<Octree> octree);

    Id id() const;

    std::string name() const;
    void setName(const std::string& name);

    LayerRendererType renderer() const;
    void setRenderer(LayerRendererType renderer);

    // Render gate. For a chunk-meshed layer this publishes/frees its meshes.
    // For an impostor-backed layer it gates only the real SDF root while
    // `impostorEnabled()` gates the billboards; the two gates are independent:
    //   Render on  + Impostor off = real geometry at every distance
    //   Render off + Impostor on  = billboards at every distance
    //   Render on  + Impostor on  = automatic near/far hand-off
    //   both off                  = neither representation
    bool enabled() const;
    void setEnabled(bool enabled);

    // A global layer is owned by MyApp and shared by every scene (the tree
    // layers). It is appended to each LocalScene but is skipped by per-scene
    // reset/stop/save/remove operations; the owning GlobalTrees service stops
    // its pools once at shutdown.
    bool isGlobal() const;
    void setGlobal(bool global);

    Octree* octree();
    const Octree* octree() const;
    // Worker-safe share: request* copies this under the scene lock and walks
    // without holding the layer mutex, so an Octree cannot be destroyed while
    // an in-flight task still references it.
    std::shared_ptr<Octree> octreeRef() const;
    bool hasOctree() const;

    // ── Far-distance impostor ──────────────────────────────────────────────
    // A loader that can represent its layer as billboards attaches the baked
    // CPU asset here (via SceneContentBuilder::layerImpostors). With both
    // gates on the layer's real octree keeps rendering near the camera and the
    // renderer culls it past the impostor distance, streaming these instances
    // instead. See the Render gate contract above for the independent modes.
    std::shared_ptr<const LayerImpostor> impostor() const;
    void setImpostor(std::shared_ptr<const LayerImpostor> impostor);
    // Per-layer gate for the impostor draw (editable in the Layers widget).
    // Independent of enabled(): see the Render gate contract above.
    bool impostorEnabled() const;
    void setImpostorEnabled(bool enabled);

    // ── Instanced tree foliage ─────────────────────────────────────────────
    // Loader-baked leaf cards plus the source tree/transforms used to rebuild
    // them when the foliage settings change.
    std::shared_ptr<const LayerFoliage> foliage() const;
    void setFoliage(std::shared_ptr<const LayerFoliage> foliage);

private:
    Id id_;
    std::string name_;
    LayerRendererType renderer_;
    bool enabled_ = true;
    bool global_ = false;
    bool impostorEnabled_ = true;
    std::shared_ptr<Octree> octree_;
    std::shared_ptr<const LayerImpostor> impostor_;
    std::shared_ptr<const LayerFoliage> foliage_;
    mutable std::mutex mutex_;
};
