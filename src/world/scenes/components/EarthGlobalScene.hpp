#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/events/IEventHandler.hpp"
#include "src/world/planetary/EarthChunkResidency.hpp"
#include "src/world/planetary/EarthPlanetaryBody.hpp"
#include "src/world/planetary/EarthRefinementStats.hpp"
#include "src/world/planetary/EarthTerrainOctree.hpp"
#include "src/world/scenes/LoadOptions.hpp"
#include "src/world/scenes/SceneContentBuilder.hpp"

// Document-driven Earth scene component (`sceneKind = "earth-global"`). It
// owns the persistent Earth planetary body (stable identity, ~6,371 km radius,
// orientation/rotation state, always-available Level-A global spherical
// representation) and wraps the live opaque layer Octree non-owningly as the
// persistent Earth-local terrain octree. Level-A global map generation does
// not touch the octree: a far-space camera keeps zero terrain chunks while the
// complete Earth renders. Camera-driven regional/local refinement creates only
// bounded prioritized Earth-local regions through the existing octree/SDF
// path when the camera approaches. Optional EarthChunkResidency integrates the
// existing disk paging manager for bounded persistent regional residency.
class EarthGlobalScene : public SceneContentBuilder, public IEventHandler {
public:
    EarthGlobalScene();
    explicit EarthGlobalScene(scene::LoadOptions options);
    ~EarthGlobalScene() override;

    void setSceneLayers(
        const std::vector<SceneContentBuilder::SceneLayerInfo>& layers) override;
    void loadScene(
        std::vector<Octree*>& octrees,
        std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
        std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) override;
    SceneCameraPose cameraPose() const override;

    IEventHandler* eventHandler() override { return this; }
    void rebindEventHandlers(
        const std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
        const std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) override;
    Octree* eventLayerOctree() const override;
    bool hasPendingEvents() const override { return pending_; }
    std::vector<std::size_t> processPendingEvents() override;

    void onEvent(const EventPtr& event) override;

    const EarthPlanetaryBody* earthBody() const { return body_.get(); }
    EarthPlanetaryBody* earthBody() { return body_.get(); }
    const EarthTerrainOctree* terrainOctree() const { return earth_.get(); }
    EarthTerrainOctree* terrainOctree() { return earth_.get(); }
    const EarthGlobalRepresentation* globalRepresentation() const {
        return body_ ? &body_->global() : nullptr;
    }
    const EarthChunkResidency* residency() const { return residency_.get(); }
    EarthChunkResidency* residency() { return residency_.get(); }
    const EarthRefinementStats& lastRefinementStats() const {
        return lastStats_;
    }
    bool terrainInitialized() const {
        return earth_ && earth_->isInitialized();
    }
    std::uint64_t terrainNodeCount() const;
    std::uint64_t surfaceChunkCount() const;
    const std::string& error() const { return error_; }
    std::size_t layerIndex() const { return layerIndex_; }

private:
    std::unique_ptr<EarthPlanetaryBody> body_;
    std::unique_ptr<EarthTerrainOctree> earth_;
    std::unique_ptr<EarthChunkResidency> residency_;
    std::size_t layerIndex_ = 0;
    bool hasLayer_ = false;
    Octree::OctreeNodeDataHandler updateHandler_;
    Octree::OctreeNodeDataHandler deleteHandler_;
    bool pending_ = false;
    glm::vec3 pendingCamera_{0.0f};
    EarthRefinementStats lastStats_{};
    bool terrainInitializedLogged_ = false;
    std::string error_;
};
