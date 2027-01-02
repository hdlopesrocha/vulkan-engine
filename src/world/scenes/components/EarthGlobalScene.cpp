#include "src/world/scenes/components/EarthGlobalScene.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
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

std::string configString(const SceneDocument* document, const char* key,
                         const std::string& fallback) {
    std::string value;
    if (!document) return fallback;
    if (const geojson::Value* node = document->configMember(key)) {
        if (node->type == geojson::Value::Type::String) return node->string;
    }
    return fallback;
}

} // namespace

EarthGlobalScene::EarthGlobalScene() = default;
EarthGlobalScene::EarthGlobalScene(scene::LoadOptions options)
    : SceneContentBuilder() {
    if (options.document) setSceneDocument(options.document);
}

EarthGlobalScene::~EarthGlobalScene() = default;

void EarthGlobalScene::setSceneLayers(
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

SceneCameraPose EarthGlobalScene::cameraPose() const { return {}; }

void EarthGlobalScene::loadScene(
    std::vector<Octree*>& octrees,
    std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
    std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) {
    error_.clear();
    residency_.reset();
    earth_.reset();
    body_.reset();
    terrainInitializedLogged_ = false;
    lastStats_ = EarthRefinementStats{};
    if (!hasLayer_ || octrees.empty() || layerIndex_ >= octrees.size() ||
        octrees[layerIndex_] == nullptr) {
        error_ = "EarthGlobalScene has no target opaque octree layer";
        std::cerr << "[EarthGlobalScene] " << error_ << "\n";
        return;
    }
    updateHandler_ = layerIndex_ < updateHandlers.size() && updateHandlers[layerIndex_]
        ? updateHandlers[layerIndex_]
        : Octree::OctreeNodeDataHandler([](const OctreeNodeData&) {});
    deleteHandler_ = layerIndex_ < deleteHandlers.size() && deleteHandlers[layerIndex_]
        ? deleteHandlers[layerIndex_]
        : Octree::OctreeNodeDataHandler([](const OctreeNodeData&) {});

    EarthTerrainParameters params;
    EarthLodSettings lod;
    const SceneDocument* document = sceneDocument();
    if (document) {
        const double seed = [&]() {
            double value = 0.0;
            if (document->configNumber("terrainSeed", value) &&
                std::isfinite(value) && value >= 0.0)
                return value;
            return static_cast<double>(document->seed);
        }();
        params.seed = static_cast<std::uint64_t>(std::max(0.0, seed));
        params.continentReliefScale = configFloat(
            document, "continentReliefScale", params.continentReliefScale);
        params.mountainReliefScale = configFloat(
            document, "mountainReliefScale", params.mountainReliefScale);
        params.detailReliefScale = configFloat(
            document, "detailReliefScale", params.detailReliefScale);
        params.oceanDepthScale = configFloat(
            document, "oceanDepthScale", params.oceanDepthScale);
        params.globalMapWidth = static_cast<int>(std::lround(
            configFloat(document, "globalMapWidth",
                        static_cast<float>(params.globalMapWidth))));
        params.globalMapHeight = static_cast<int>(std::lround(
            configFloat(document, "globalMapHeight",
                        static_cast<float>(params.globalMapHeight))));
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
            document, "localRegionRadiusMeters",
            lod.localRegionRadiusMeters);
        lod.maximumRegionRadiusMeters = configFloat(
            document, "maximumRegionRadiusMeters",
            lod.maximumRegionRadiusMeters);
        lod.visibleRegionRadiusMeters = configFloat(
            document, "visibleRegionRadiusMeters",
            lod.visibleRegionRadiusMeters);
    }
    if (!params.isValid(&error_)) {
        std::cerr << "[EarthGlobalScene] invalid parameters: " << error_
                  << "; using deterministic defaults\n";
        params = EarthTerrainParameters{};
    }
    if (!lod.isValid()) lod = EarthLodSettings{};

    body_ = std::make_unique<EarthPlanetaryBody>(params);
    // Level-A global representation is completed immediately; this never
    // creates octree surface chunks.
    const auto mapStart = std::chrono::steady_clock::now();
    body_->global().buildGlobalMap(params.globalMapWidth, params.globalMapHeight);
    const auto mapEnd = std::chrono::steady_clock::now();
    const EarthGlobalStats& stats = body_->global().stats();
    std::cout << "[EarthGlobalScene] persistent Earth global representation: "
              << "body=" << body_->persistentBodyId()
              << " radius=" << body_->radiusMeters() << " m"
              << " world=" << body_->worldId()
              << " map=" << stats.mapWidth << "x" << stats.mapHeight
              << " texels=" << stats.texelCount
              << " land=" << (stats.landFraction * 100.0f) << "%"
              << " ocean=" << (stats.oceanFraction * 100.0f) << "%"
              << " elev=[" << stats.minElevationMeters << ", "
              << stats.maxElevationMeters << "] m"
              << " coverage=" << (stats.completeCoverage ? "complete" : "incomplete")
              << " source=" << body_->global().sourceDescription()
              << " mapMs="
              << std::chrono::duration<double, std::milli>(mapEnd - mapStart).count()
              << " chunks=0 terrainInitialized=0\n";

    earth_ = std::make_unique<EarthTerrainOctree>(
        params, lod, octrees[layerIndex_]->memoryBudgetController(),
        octrees[layerIndex_]);

    const std::string residencyPath = configString(
        document, "residencyStorePath", std::string{});
    if (!residencyPath.empty()) {
        std::string initError;
        if (!earth_->initialize(&initError)) {
            error_ = "Earth octree initialization failed: " + initError;
            std::cerr << "[EarthGlobalScene] " << error_ << "\n";
            earth_.reset();
            return;
        }
        terrainInitializedLogged_ = true;
        residency_ = std::make_unique<EarthChunkResidency>(
            *earth_, residencyPath,
            ChunkResidencyConfig{},
            octrees[layerIndex_]->memoryBudgetController());
        if (!residency_->init(&initError).success) {
            std::cerr << "[EarthGlobalScene] Earth residency unavailable: "
                      << initError << "\n";
            residency_.reset();
        }
    }

    pending_ = false;
    // Optional atmosphere/cloud capture isolation: keep Level-A global Earth
    // with zero detailed terrain chunks at every camera altitude (also proves
    // the atmosphere/cloud pass is independent of terrain chunk residency).
    const bool disableTerrainChunks =
        std::getenv("VULKAN_EARTH_ZERO_TERRAIN") != nullptr &&
        std::getenv("VULKAN_EARTH_ZERO_TERRAIN")[0] != '0';
    // If the document supplies an initial near-Earth camera, refine lazily for
    // it now; a far (global) pose deliberately leaves zero terrain chunks.
    if (!disableTerrainChunks && document && document->camera.valid) {
        const glm::vec3 position = document->camera.position;
        const std::vector<EarthRefinementRegion> regions =
            earth_->planRefinement([&]() {
                EarthRefinementPlanner::Request request;
                request.cameraPlanetFixed = glm::dvec3(position);
                const glm::dvec3 len = glm::length(request.cameraPlanetFixed) > 1.0e-6
                    ? glm::normalize(request.cameraPlanetFixed)
                    : glm::dvec3(0.0, 0.0, 1.0);
                request.cameraLookDirectionPlanetFixed = -len;
                return request;
            }());
        if (!regions.empty()) {
            std::string initError;
            if (!earth_->initialize(&initError)) {
                error_ = "Earth octree initialization failed: " + initError;
                std::cerr << "[EarthGlobalScene] " << error_ << "\n";
                earth_.reset();
                return;
            }
            terrainInitializedLogged_ = true;
            lastStats_ = earth_->refineForCamera(position, updateHandler_,
                                                 deleteHandler_);
        }
    }
}

void EarthGlobalScene::rebindEventHandlers(
    const std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
    const std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) {
    updateHandler_ = layerIndex_ < updateHandlers.size() && updateHandlers[layerIndex_]
        ? updateHandlers[layerIndex_]
        : Octree::OctreeNodeDataHandler([](const OctreeNodeData&) {});
    deleteHandler_ = layerIndex_ < deleteHandlers.size() && deleteHandlers[layerIndex_]
        ? deleteHandlers[layerIndex_]
        : Octree::OctreeNodeDataHandler([](const OctreeNodeData&) {});
}

Octree* EarthGlobalScene::eventLayerOctree() const {
    return earth_ ? &earth_->octree() : nullptr;
}

void EarthGlobalScene::onEvent(const EventPtr& event) {
    const auto moved = std::dynamic_pointer_cast<CameraMovedEvent>(event);
    if (!moved) return;
    pendingCamera_ = moved->position;
    pending_ = true;
}

std::vector<std::size_t> EarthGlobalScene::processPendingEvents() {
    if (!pending_ || !earth_ || !body_) return {};
    pending_ = false;
    if (const char* env = std::getenv("VULKAN_EARTH_ZERO_TERRAIN");
        env && env[0] != '0') {
        return {};
    }
    EarthRefinementPlanner::Request request;
    request.cameraPlanetFixed = glm::dvec3(pendingCamera_);
    const glm::dvec3 len = glm::length(request.cameraPlanetFixed) > 1.0e-6
        ? glm::normalize(request.cameraPlanetFixed)
        : glm::dvec3(0.0, 0.0, 1.0);
    request.cameraLookDirectionPlanetFixed = -len;
    const std::vector<EarthRefinementRegion> regions =
        earth_->planRefinement(request);
    if (regions.empty()) {
        // Level-A global only: keep zero terrain chunks for a far camera.
        if (lastStats_.tier != EarthLodTier::Global) {
            lastStats_ = EarthRefinementStats{};
            lastStats_.tier = EarthLodTier::Global;
        }
        return {};
    }
    if (!earth_->isInitialized()) {
        std::string initError;
        if (!earth_->initialize(&initError)) {
            error_ = "Earth octree initialization failed: " + initError;
            std::cerr << "[EarthGlobalScene] " << error_ << "\n";
            return {};
        }
    }
    if (!terrainInitializedLogged_) {
        std::cout << "[EarthGlobalScene] persistent Earth octree initialized: "
                  << earth_->nodeCount() << " live nodes, "
                  << earth_->surfaceNodeCount() << " surface nodes, world="
                  << earth_->worldId() << "\n";
        terrainInitializedLogged_ = true;
    }
    const EarthRefinementStats stats =
        earth_->refineForCamera(pendingCamera_, updateHandler_, deleteHandler_);
    lastStats_ = stats;
    if (!stats.refined) return {};
    std::cout << "[EarthGlobalScene] LOD " << earthLodTierName(stats.tier)
              << " regions=" << stats.regionsRefined << "/"
              << stats.regionsRequested << " r=" << stats.regionRadiusMeters
              << " m cell=" << stats.targetCellSizeMeters << " m nodes "
              << stats.nodesBefore << " -> " << stats.nodesAfter
              << " surfaceChunks=" << earth_->chunkNodeCount()
              << " (projected error " << stats.projectedErrorPixels
              << " px, highest="
              << earthRefinementPriorityName(stats.highestPriority)
              << ")\n";
    return {layerIndex_};
}

std::uint64_t EarthGlobalScene::terrainNodeCount() const {
    return earth_ && earth_->isInitialized() ? earth_->nodeCount() : 0u;
}

std::uint64_t EarthGlobalScene::surfaceChunkCount() const {
    return earth_ && earth_->isInitialized() ? earth_->chunkNodeCount() : 0u;
}
