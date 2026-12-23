#pragma once

#include <array>
#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include "src/core/settings/FoliageSettings.hpp"
#include "src/world/scenes/BiomeForestBuilder.hpp"
#include "src/world/scenes/SceneContentBuilder.hpp"
#include "src/world/scenes/SceneCameraPose.hpp"
#include "src/world/scenes/components/MadeiraTerrain.hpp"
#include "src/world/layers/LayerImpostor.hpp"
#include "src/world/trees/LayerFoliage.hpp"

// Madeira river cinematic scene component.
//
// Wraps the existing MadeiraTerrain (real 112 x 88 km Copernicus GLO-30 DSM,
// Atlantic ocean slab, OSM woodland scene forest and OSM inland water) and adds
// a deterministic, additive tropical foreground vegetation overlay around the
// Ribeira da Janela river corridor:
//   * "Madeira Tropical Canopy"   - prefers authored Madeira/laurisilva tree
//                                   assets (canary laurel / Madeira mahogany /
//                                   Madeira til); falls back to the existing
//                                   authored/generated broadleaf forest model.
//   * "Madeira Banana Plants"     - prefers an authored banana-plant asset (tree
//                                   library discovery); falls back to a
//                                   procedurally generated broadleaf banana-like
//                                   plant tuned for large paddle foliage.
//   * "Madeira Riverbank Trees"   - prefers authored til/heather/juniper assets;
//                                   falls back to willow/riparian broadleaf.
// Placements are sampled from the real OSM water polyline projected through
// the scene georeference and height-fitted with the same GDAL DEM mosaic as
// the terrain, so the foreground trees sit on the valley floor and banks.
class MadeiraCinematicScene : public SceneContentBuilder,
                              public sceneforest::SceneForestLateBinding {
public:
    static constexpr const char* kTropicalLayerName = "Madeira Tropical Canopy";
    static constexpr const char* kBananaLayerName = "Madeira Banana Plants";
    static constexpr const char* kRiparianLayerName = "Madeira Riverbank Trees";
    static constexpr size_t kForegroundLayerCount = 3;

    explicit MadeiraCinematicScene(
        const foliage::FoliageSettings& foliage = {},
        std::shared_ptr<sceneforest::BiomeTreeCache> treeCache = {});
    ~MadeiraCinematicScene() override = default;

    void setSceneLayers(const std::vector<SceneLayerInfo>& layers) override;
    void loadScene(
        std::vector<Octree*>& octrees,
        std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
        std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) override;
    std::vector<LayerImpostorBinding> layerImpostors() const override;
    std::vector<LayerFoliageBinding> layerFoliage() const override;
    SceneCameraPose cameraPose() const override;
    std::shared_ptr<sceneforest::SceneForestBuild> takePendingSceneForest()
        override;

    size_t foregroundLayerCount() const { return kForegroundLayerCount; }

private:
    struct ForegroundBuildResult {
        std::shared_ptr<const LayerImpostor> impostor;
        std::shared_ptr<const LayerFoliage> foliage;
        std::string source;
        bool authored = false;
        size_t instances = 0;
    };

    void buildForeground(std::vector<Octree*>& octrees);

    MadeiraTerrain inner_;
    foliage::FoliageSettings foliage_;
    std::shared_ptr<sceneforest::BiomeTreeCache> treeCache_;
    std::array<size_t, kForegroundLayerCount> foregroundLayerIndices_{};
    std::array<std::shared_ptr<const LayerImpostor>, kForegroundLayerCount>
        foregroundImpostors_{};
    std::array<std::shared_ptr<const LayerFoliage>, kForegroundLayerCount>
        foregroundFoliage_{};
};
