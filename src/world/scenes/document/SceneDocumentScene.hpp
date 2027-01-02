#pragma once

#include <memory>
#include <string>
#include <vector>

#include "src/world/scenes/BiomeForestBuilder.hpp"
#include "src/world/scenes/LoadOptions.hpp"
#include "src/world/scenes/SceneContentBuilder.hpp"
#include "src/world/scenes/SceneCameraPose.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"

// Single generic `.vkscene` content builder. There are no per-scene C++
// builders: the document supplies every scene component (authored `objects`,
// a `program`, terrain/forest/landmark/plant recipe parameters or a runtime
// view such as the Test shape picker / Procedural Texture Lab viewer). This
// class dispatches those generic components in deterministic order.
class EarthGlobalScene;
class HeightFunction;
class WildlifeWorld;
class WildlifeRenderSnapshot;
class InsectEcologyWorld;
class InsectRenderSnapshot;
class SceneDocumentScene : public SceneContentBuilder,
                           public sceneforest::SceneForestLateBinding {
public:
    SceneDocumentScene();
    explicit SceneDocumentScene(scene::LoadOptions options);
    ~SceneDocumentScene() override;

    void setSceneLayers(
        const std::vector<SceneContentBuilder::SceneLayerInfo>& layers) override;
    void loadScene(
        std::vector<Octree*>& octrees,
        std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
        std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) override;
    std::vector<LayerImpostorBinding> layerImpostors() const override;
    std::vector<LayerFoliageBinding> layerFoliage() const override;
    SceneCameraPose cameraPose() const override;

    // Forward the active component's read-only world fields so Open World
    // weather/climate/erosion/hydrology/vegetation widgets and the Phase 9
    // fog-map bridge see the same data whether the scene was generated
    // procedurally or loaded from a .vkscene document.
    std::shared_ptr<const EnvironmentalField> environmentField() const override;
    std::shared_ptr<const HeightFunction> terrainHeightSurface() const override;
    std::shared_ptr<const VegetationDensityField> vegetationDensityField() const override;
    std::shared_ptr<const LinearFeatureNetwork> linearFeatureNetwork() const override;
    std::shared_ptr<const HydrologyField> hydrologyField() const override;
    std::shared_ptr<const ClimateField> climateField() const override;
    std::shared_ptr<const ErosionField> erosionField() const override;
    std::shared_ptr<const EcosystemField> ecosystemField() const override;
    std::shared_ptr<EcologicalWorld> ecologicalWorld() const override;
    std::shared_ptr<const EcologicalRenderSnapshot>
    ecologicalRenderSnapshot() const override;
    std::shared_ptr<WildlifeWorld> wildlifeWorld() const override;
    std::shared_ptr<const WildlifeRenderSnapshot>
    wildlifeRenderSnapshot() const override;
    std::shared_ptr<InsectEcologyWorld> insectEcologyWorld() const override;
    std::shared_ptr<const InsectRenderSnapshot>
    insectRenderSnapshot() const override;
    std::shared_ptr<const SurfaceFormationField>
    surfaceFormationField() const override;
    std::shared_ptr<const WorldGenerationManifest>
    worldGenerationManifest() const override;
    std::shared_ptr<const WorldGenerationProgress>
    worldGenerationProgress() const override;
    std::shared_ptr<const GeologicalEvolutionResult> geologicalEvolution()
        const override;
    std::shared_ptr<const GeologicalState> geologicalState() const override;
    std::shared_ptr<const GeologicalHistoryDiagnostics>
    geologicalHistoryDiagnostics() const override;
    std::shared_ptr<const HydrologyEvolutionResult> hydrologicalEvolution()
        const override;
    std::shared_ptr<const HydrologyEvolutionField> hydrologyEvolutionField()
        const override;
    std::shared_ptr<const HydrologyEvolvedTerrainSurface>
    hydrologicalEvolvedSurface() const override;

    IEventHandler* eventHandler() override;
    void rebindEventHandlers(
        const std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
        const std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) override;
    Octree* eventLayerOctree() const override;
    bool hasPendingEvents() const override;
    std::vector<size_t> processPendingEvents() override;
    std::shared_ptr<sceneforest::SceneForestBuild> takePendingSceneForest()
        override;

    // Earth scene component accessor (null unless the active scene kind is
    // "earth-global"). Exposes the persistent Earth body, global representation
    // and terrain residency to the renderer/animation host.
    const EarthGlobalScene* earthGlobalScene() const override;

    const std::string& error() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
