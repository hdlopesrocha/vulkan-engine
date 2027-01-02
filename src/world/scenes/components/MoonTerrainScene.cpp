#include "src/world/scenes/components/MoonTerrainScene.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <utility>

#include "src/core/events/CameraMovedEvent.hpp"
#include "src/world/scenes/LoadOptions.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"

namespace {
float configFloat(const SceneDocument* document, const char* key,
                  float fallback) {
    double value = 0.0;
    if (document && document->configNumber(key, value) &&
        std::isfinite(value))
        return static_cast<float>(value);
    return fallback;
}
} // namespace

MoonTerrainScene::MoonTerrainScene() = default;
MoonTerrainScene::MoonTerrainScene(scene::LoadOptions options)
    : SceneContentBuilder() {
    if (options.document) setSceneDocument(options.document);
    // options is consumed by base configuration only; Moon terrain needs no
    // shared tree/foliage cache.
}

MoonTerrainScene::~MoonTerrainScene() = default;

void MoonTerrainScene::setSceneLayers(
    const std::vector<SceneContentBuilder::SceneLayerInfo>& layers) {
    layerIndex_ = 0;
    hasLayer_ = false;
    for (std::size_t i = 0; i < layers.size(); ++i) {
        if (layers[i].id == 0 || layers[i].name == "Opaque") {
            layerIndex_ = i;
            hasLayer_ = true;
            return;
        }
    }
    if (!layers.empty()) {
        layerIndex_ = 0;
        hasLayer_ = true;
    }
}

void MoonTerrainScene::applyDocumentConfiguration(
    const SceneDocument& document) {
    // Configuration is read directly in loadScene(); no octree/GPU state is
    // ever stored in the scene document.
    (void)document;
}

SceneCameraPose MoonTerrainScene::cameraPose() const { return {}; }

void MoonTerrainScene::loadScene(
    std::vector<Octree*>& octrees,
    std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
    std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) {
    error_.clear();
    moon_.reset();
    if (!hasLayer_ || octrees.empty() || layerIndex_ >= octrees.size() ||
        octrees[layerIndex_] == nullptr) {
        error_ = "MoonTerrainScene has no target opaque octree layer";
        std::cerr << "[MoonTerrainScene] " << error_ << "\n";
        return;
    }
    updateHandler_ = layerIndex_ < updateHandlers.size() && updateHandlers[layerIndex_]
        ? updateHandlers[layerIndex_]
        : Octree::OctreeNodeDataHandler([](const OctreeNodeData&) {});
    deleteHandler_ = layerIndex_ < deleteHandlers.size() && deleteHandlers[layerIndex_]
        ? deleteHandlers[layerIndex_]
        : Octree::OctreeNodeDataHandler([](const OctreeNodeData&) {});

    MoonTerrainParameters params;
    MoonLodSettings lod;
    if (const SceneDocument* document = sceneDocument()) {
        applyDocumentConfiguration(*document);
        const double seed = [&]() {
            double value = 0.0;
            if (document->configNumber("terrainSeed", value) &&
                std::isfinite(value) && value >= 0.0)
                return value;
            return static_cast<double>(document->seed);
        }();
        params.seed = static_cast<std::uint64_t>(std::max(0.0, seed));
        params.largeCraterCount = static_cast<int>(std::lround(
            configFloat(document, "largeCraterCount",
                        static_cast<float>(params.largeCraterCount))));
        params.mediumCraterCount = static_cast<int>(std::lround(
            configFloat(document, "mediumCraterCount",
                        static_cast<float>(params.mediumCraterCount))));
        params.smallCraterCount = static_cast<int>(std::lround(
            configFloat(document, "smallCraterCount",
                        static_cast<float>(params.smallCraterCount))));
        params.baseReliefScale = configFloat(document, "baseReliefScale",
                                             params.baseReliefScale);
        params.roughReliefScale = configFloat(document, "roughReliefScale",
                                              params.roughReliefScale);
        lod.globalCellSizeMeters = configFloat(
            document, "globalCellSizeMeters", lod.globalCellSizeMeters);
        lod.regionalCellSizeMeters = configFloat(
            document, "regionalCellSizeMeters", lod.regionalCellSizeMeters);
        lod.localCellSizeMeters = configFloat(
            document, "localCellSizeMeters", lod.localCellSizeMeters);
        lod.maximumCellSizeMeters = configFloat(
            document, "maximumCellSizeMeters", lod.maximumCellSizeMeters);
        lod.regionalRegionRadiusMeters = configFloat(
            document, "regionalRegionRadiusMeters",
            lod.regionalRegionRadiusMeters);
        lod.localRegionRadiusMeters = configFloat(
            document, "localRegionRadiusMeters", lod.localRegionRadiusMeters);
        lod.maximumRegionRadiusMeters = configFloat(
            document, "maximumRegionRadiusMeters",
            lod.maximumRegionRadiusMeters);
    }
    if (!params.isValid(&error_)) {
        std::cerr << "[MoonTerrainScene] invalid parameters: " << error_
                  << "; using deterministic defaults\n";
        params = MoonTerrainParameters{};
    }
    if (!lod.isValid()) lod = MoonLodSettings{};
    moon_ = std::make_unique<MoonTerrainOctree>(
        params, lod, octrees[layerIndex_]->memoryBudgetController(),
        octrees[layerIndex_]);
    std::string initError;
    if (!moon_->initialize(&initError)) {
        error_ = "Moon octree initialization failed: " + initError;
        std::cerr << "[MoonTerrainScene] " << error_ << "\n";
        moon_.reset();
        return;
    }
    // Initial camera-driven refinement when the document supplies a pose; the
    // normal camera-moved event path refines again for the live camera.
    if (const SceneDocument* document = sceneDocument();
        document && document->camera.valid) {
        const glm::vec3 position = document->camera.position;
        moon_->refineForCamera(position, updateHandler_, deleteHandler_);
    }
    pending_ = false;
    const OctreeMemoryStats stats = moon_->memoryStats();
    std::cout << "[MoonTerrainScene] persistent lunar octree initialized: "
              << moon_->nodeCount() << " live nodes, "
              << (stats.reservedBytes / 1024u) << " KiB reserved, world="
              << moon_->worldId() << "\n";
}

void MoonTerrainScene::rebindEventHandlers(
    const std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
    const std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) {
    updateHandler_ = layerIndex_ < updateHandlers.size() && updateHandlers[layerIndex_]
        ? updateHandlers[layerIndex_]
        : Octree::OctreeNodeDataHandler([](const OctreeNodeData&) {});
    deleteHandler_ = layerIndex_ < deleteHandlers.size() && deleteHandlers[layerIndex_]
        ? deleteHandlers[layerIndex_]
        : Octree::OctreeNodeDataHandler([](const OctreeNodeData&) {});
}

Octree* MoonTerrainScene::eventLayerOctree() const {
    return moon_ ? &moon_->octree() : nullptr;
}

void MoonTerrainScene::onEvent(const EventPtr& event) {
    const auto moved = std::dynamic_pointer_cast<CameraMovedEvent>(event);
    if (!moved) return;
    pendingCamera_ = moved->position;
    pending_ = true;
}

std::vector<std::size_t> MoonTerrainScene::processPendingEvents() {
    if (!pending_ || !moon_) return {};
    pending_ = false;
    const MoonRefinementStats stats = moon_->refineForCamera(
        pendingCamera_, updateHandler_, deleteHandler_);
    if (!stats.refined) return {};
    std::cout << "[MoonTerrainScene] LOD " << moonLodTierName(stats.tier)
              << " refined region r=" << stats.regionRadiusMeters
              << " m cell=" << stats.targetCellSizeMeters << " m nodes "
              << stats.nodesBefore << " -> " << stats.nodesAfter
              << " (projected error " << stats.projectedErrorPixels
              << " px)\n";
    return {layerIndex_};
}
