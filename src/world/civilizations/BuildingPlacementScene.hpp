#pragma once

#include <string>
#include <vector>

#include "src/world/civilizations/BuildingMultiRootStampResult.hpp"
#include "src/world/scenes/SceneContentBuilder.hpp"

// Minimal scene/layer integration for the A2 multi-root placement contract.
// Reads `sceneConfiguration.buildingPlacement.rootGroups` from the active
// `.vkscene`, resolves every building request through the A1
// BuildingTypologyResolver, converts each plan to a real `.vkmodel`
// ModelDocument, stamps each spatial root group into its declared scene layer
// octree via BuildingMultiRootStamper, and logs a diagnostic manifest. This is
// a controlled validation scene builder, not a city generator or streaming
// orchestrator.
class BuildingPlacementScene : public SceneContentBuilder {
public:
    void setSceneLayers(
        const std::vector<SceneContentBuilder::SceneLayerInfo>& layers) override;
    void loadScene(
        std::vector<Octree*>& octrees,
        std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
        std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) override;

    const std::string& error() const { return error_; }
    const BuildingMultiRootStampResult& result() const { return result_; }

private:
    std::vector<SceneContentBuilder::SceneLayerInfo> layers_;
    BuildingMultiRootStampResult result_;
    std::string error_;
};
