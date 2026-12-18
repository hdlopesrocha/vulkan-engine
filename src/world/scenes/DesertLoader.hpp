#pragma once

#include <array>
#include <memory>
#include <vector>

#include "src/world/plants/PlantFamily.hpp"
#include "src/core/settings/FoliageSettings.hpp"
#include "src/world/trees/LayerFoliage.hpp"
#include "src/world/scenes/SceneLoaderCallback.hpp"

class PlantCache;

// Procedural desert biome scene loader. Stamps a dune heightfield painted as
// sand, deterministic canyon-rock outcrops and a scene-local population of
// four Fibonacci-patterned plant families (cactus, agave, yucca, sunflower)
// x two generations. Plants use the same technique as the biome trees:
//   * one generated model per (family, generation), shared by every instance,
//   * one whole-plant capsule union stamped once per instance into its layer
//     octree,
//   * one shared local-space leaf-card template per layer (FoliageSystem),
//   * one baked 12x4 impostor atlas per layer (treeimpostor::bakeAtlas) and
//     per-placement instances rendered by the existing TreeImpostorRenderer.
//
// The eight plant layers are created by MyApp before the content load (name
// lookup in setSceneLayers); the loader only stamps geometry and returns the
// baked impostor/foliage bindings, exactly like Lisbon/Madeira.
class DesertLoader : public SceneLoaderCallback {
public:
    static constexpr float kHalfExtent = 800.0f;
    static constexpr float kMinY = -64.0f;
    static constexpr float kMaxY = 192.0f;
    static constexpr float kTileSize = 16.0f;
    static constexpr float kRootSize = 2048.0f;
    static constexpr float kRootMinY = -512.0f;
    static constexpr int kDefaultPlantsPerLayer = 10;

    static constexpr size_t kPlantLayerCount =
        plantbiome::kPlantFamilyCount * plantbiome::kPlantGenerations;

    DesertLoader() = default;
    DesertLoader(foliage::FoliageSettings foliageSettings,
                 std::shared_ptr<PlantCache> plantCache = {});

    void setSceneLayers(const std::vector<SceneLayerInfo>& layers) override;
    void loadScene(
        std::vector<Octree*>& octrees,
        std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
        std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) override;

    std::vector<LayerImpostorBinding> layerImpostors() const override;
    std::vector<LayerFoliageBinding> layerFoliage() const override;
    SceneCameraPose cameraPose() const override;

private:
    foliage::FoliageSettings foliageSettings_;
    std::shared_ptr<PlantCache> plantCache_;
    std::array<size_t, kPlantLayerCount> plantLayerIndices_{};
    std::array<std::shared_ptr<LayerImpostor>, kPlantLayerCount> impostors_{};
    std::array<std::shared_ptr<LayerFoliage>, kPlantLayerCount> foliage_{};
};
