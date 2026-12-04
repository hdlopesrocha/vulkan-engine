#pragma once

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <limits>
#include <memory>
#include <sstream>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "InfiniteTerrainListener.hpp"
#include "Scene.hpp"
#include "SceneLoaderCallback.hpp"
#include "TestObjectCatalog.hpp"
#include "../utils/TreeBiomeCatalog.hpp"
#include "../utils/TreeImpostor.hpp"
#include "../utils/LayerFoliage.hpp"

// Additional content used by the full procedural loader's terrain/water/fire/
// road sections (the shared catalogue lives in TestObjectCatalog.hpp).
#include "../foliage/FoliageSystem.hpp"
#include "../types/Settings.hpp"
#include "../foliage/FoliageTreeFamily.hpp"
#include "../math/HeightMap.hpp"
#include "../math/GradientPerlinSurface.hpp"
#include "../sdf/primitives/HeightMapDistanceFunction.hpp"
#include "../sdf/primitives/OctreeDifferenceFunction.hpp"
#include "../sdf/primitives/RoadSpline.hpp"
#include "../sdf/primitives/RoadDistanceFunction.hpp"
#include "../sdf/primitives/TriangleStripDistanceFunction.hpp"
#include "../sdf/operations/DeleteSignedDistanceOperation.hpp"
#include "../sdf/operations/PaintSignedDistanceOperation.hpp"
#include "../sdf/operations/IntersectedDistanceFunction.hpp"
#include "../painters/brush/LandBrush.hpp"
#include "../painters/brush/NormalBrush.hpp"

class Settings;

// Full procedural scene loader: terrain/water/fire/road content plus the
// shared TestShape catalogue. The catalogue itself lives in
// TestObjectCatalog.hpp so TestSceneLoader can use it independently.
class MainSceneLoader : public SceneLoaderCallback, public TestObjectCatalog {
public:
    MainSceneLoader() = default;
    explicit MainSceneLoader(Settings* settings) : settings_(settings) {}
    void setSettings(Settings* settings) { settings_ = settings; }

    // Live camera-following terrain. The host keeps this loader alive for the
    // tab and subscribes the handler while the tab is active, so camera-move
    // events can extend the finite Main map without bounds.
    IEventHandler* eventHandler() override {
        return infiniteTerrainListener_.get();
    }
    void rebindEventHandlers(
        const std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
        const std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) override {
        if (!infiniteTerrainListener_) return;
        Octree::OctreeNodeDataHandler updateHandler =
            updateHandlers.empty() ? Octree::OctreeNodeDataHandler{} : updateHandlers[0];
        Octree::OctreeNodeDataHandler deleteHandler =
            deleteHandlers.empty() ? Octree::OctreeNodeDataHandler{} : deleteHandlers[0];
        infiniteTerrainListener_->setLayerHandlers(std::move(updateHandler),
                                                   std::move(deleteHandler));
    }
    Octree* eventLayerOctree() const override {
        return infiniteTerrainListener_ ? &infiniteTerrainListener_->opaqueLayer()
                                        : nullptr;
    }
    bool hasPendingEvents() const override {
        return infiniteTerrainListener_ && infiniteTerrainListener_->hasPending();
    }
    std::vector<size_t> processPendingEvents() override {
        if (!infiniteTerrainListener_ || !infiniteTerrainListener_->applyPending())
            return {};
        // MainSceneLoader only adds terrain to the opaque layer (0).
        return {0};
    }

    // The hidden tree layers' baked far-distance assets. LocalScene applies
    // each binding to its generation layer after loadScene().
    std::vector<LayerFoliageBinding> layerFoliage() const override {
        std::vector<LayerFoliageBinding> bindings;
        bindings.reserve(treeFoliage_.size());
        for (size_t i = 0; i < treeFoliage_.size(); ++i) {
            if (!treeFoliage_[i]) continue;
            bindings.push_back(
                {static_cast<size_t>(LAYER_TREES +
                                     static_cast<Layer::Id>(i)),
                 treeFoliage_[i]});
        }
        return bindings;
    }

    std::vector<LayerImpostorBinding> layerImpostors() const override {
        std::vector<LayerImpostorBinding> bindings;
        bindings.reserve(treeImpostors_.size());
        for (size_t i = 0; i < treeImpostors_.size(); ++i) {
            if (!treeImpostors_[i]) continue;
            bindings.push_back(
                {static_cast<size_t>(LAYER_TREES +
                                     static_cast<Layer::Id>(i)),
                 treeImpostors_[i]});
        }
        return bindings;
    }

    SceneCameraPose cameraPose() const override {
        // Wide procedural-map view: same start pose the app used before the
        // scene loaders owned camera selection.
        return makeSceneCameraPose(glm::vec3(-512.0f, 2048.0f, 0.0f),
                                   -90.0f, 0.0f, 0.0f);
    }

    void loadScene(
        std::vector<Octree*>& octrees,
        std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
        std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers
        ) override {
        // Dynamic layers: layer 0 = opaque terrain, layer 1 = transparent
        // water when present. Extra layers start empty (brushes populate them).
        if (octrees.empty() || !octrees[0]) return;
        Octree& opaqueLayer = *octrees[0];
        Octree::OctreeNodeDataHandler opaqueUpdateHandler;
        Octree::OctreeNodeDataHandler opaqueDeleteHandler;
        if (!updateHandlers.empty()) opaqueUpdateHandler = updateHandlers[0];
        if (!deleteHandlers.empty()) opaqueDeleteHandler = deleteHandlers[0];
        Octree* transparentPtr = octrees.size() > 1 ? octrees[1] : nullptr;
        
        Octree::OctreeNodeDataHandler transparentUpdateHandler;
        Octree::OctreeNodeDataHandler transparentDeleteHandler;
        if (updateHandlers.size() > 1) transparentUpdateHandler = updateHandlers[1];
        if (deleteHandlers.size() > 1) transparentDeleteHandler = deleteHandlers[1];
        const bool hasTransparent = (transparentPtr != nullptr);
        Octree& transparentLayer = hasTransparent ? *transparentPtr : opaqueLayer;

        Octree::OctreeNodeDataHandler videoUpdateHandler = opaqueUpdateHandler;
        Octree::OctreeNodeDataHandler videoDeleteHandler = opaqueDeleteHandler;
        if (updateHandlers.size() > 2) videoUpdateHandler = updateHandlers[2];
        if (deleteHandlers.size() > 2) videoDeleteHandler = deleteHandlers[2];

        int tileSize = 32;
        int height = 2048;

        // The map is a ball. Using the old square map's half-width as the
        // radius keeps the same 8 km span and terrain-node budget while the
        // island itself becomes round.
        const float mapRadius = 4096.0f;
        BoundingSphere mapBoundingVolume = BoundingSphere(glm::vec3(0.0f), mapRadius);

        {
            std::cout << "\tGradientPerlinSurface"<< std::endl;
            GradientPerlinSurface heightFunction = GradientPerlinSurface(height, 1.0/(256.0f*tileSize), -64);
            std::cout << "\tHeightMap"<< std::endl;
            // HeightMap is still a BoundingBox: the sphere only contributes
            // the sampling domain, the terrain clip below is the sphere.
            HeightMap heightMap = HeightMap(heightFunction, BoundingBox(mapBoundingVolume), tileSize);
            std::cout << "\tHeightMapDistanceFunction"<< std::endl;
            // The heightmap SDF is infinite. Finite landscapes are expressed
            // as intersections with clip shapes below, all sharing this
            // heightmap and the land material.
            HeightMapDistanceFunction heightMapFunction = HeightMapDistanceFunction(&heightMap);
            LandBrush landBrush;
            TriplanarMappingPainter painter;

            // Main terrain: the infinite heightmap limited to the map ball.
            {
                std::cout << "\topaqueLayer.add(heightmap ^ mapBoundingVolume)"<< std::endl;
                Transformation model = Transformation(glm::vec3(mapBoundingVolume.radius), mapBoundingVolume.center, 0, 0, 0);
                SphereDistanceFunction sphere = SphereDistanceFunction(model, tileSize);
                IntersectedDistanceFunction function = IntersectedDistanceFunction(heightMapFunction, sphere);
                opaqueLayer.apply(AddSignedDistanceOperation(), function, landBrush, painter, tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
            }


            // ── Tree forests: 3 families x 3 generations, each on its own
            // hidden SDF layer with a baked impostor atlas. Placement is
            // family-aware (cork/eucalyptus/pine have separate material gates
            // and grove fields), and the three generations of a family are
            // mixed inside every grove.
            //
            // The forest LOD keeps the shared raymarch node table usable:
            // terrain alone is ~414k of the raised 786k node cap, and the nine
            // tree layers fill the rest. Each generation layer generates
            // exactly one tree and reuses it for all its instances.
            for (auto& impostor : treeImpostors_) impostor.reset();
            for (auto& foliage : treeFoliage_) foliage.reset();
            const foliage::FoliageSettings foliageSettings =
                settings_ ? settings_->foliage : foliage::FoliageSettings{};

            size_t treesPerFamily = 36;
            if (std::getenv("VULKAN_NO_TREES") != nullptr) {
                treesPerFamily = 0;
            } else if (const char* env = std::getenv("VULKAN_TREES_PER_FAMILY")) {
                const long value = std::atol(env);
                if (value >= 0) treesPerFamily = static_cast<size_t>(value);
            }
            float treeLeafSize = 0.0f;
            if (const char* env = std::getenv("VULKAN_TREE_MIN_SIZE")) {
                const float value = static_cast<float>(std::atof(env));
                if (value > 0.0f) treeLeafSize = value;
            }
            int treeNodeCap = 0;
            if (const char* env = std::getenv("VULKAN_TREE_NODES")) {
                const long value = std::atol(env);
                if (value > 0) treeNodeCap = static_cast<int>(value);
            }
            int treeClusterCap = 0;
            if (const char* env = std::getenv("VULKAN_TREE_CLUSTERS")) {
                const long value = std::atol(env);
                if (value > 0) treeClusterCap = static_cast<int>(value);
            }
            float treeFoliageSize = 0.0f;
            if (const char* env = std::getenv("VULKAN_TREE_FOLIAGE_SIZE")) {
                const float value = static_cast<float>(std::atof(env));
                if (value > 0.0f) treeFoliageSize = value;
            }

            const treeimpostor::ForestLayout forest =
                treeimpostor::findBiomeForests(heightMap, mapBoundingVolume, treesPerFamily);
            size_t totalInstances = 0;
            for (const auto& familyForest : forest)
                totalInstances += familyForest.spots.size();
            std::cout << "\ttrees: " << totalInstances << " instances across "
                      << treebiome::kFamilyCount << " families x "
                      << treebiome::kGenerations << " generations" << std::endl;

            const auto forestStart = std::chrono::steady_clock::now();

            // Nine (family, generation) units own independent layers, trees,
            // allocators and impostor slots. Build the unit list first so the
            // worker vector is stable, then stamp the units concurrently. Each
            // unit keeps its twelve instances in the original order: instance
            // i+1 may overwrite what instance i wrote, and that order is part
            // of the content. The join is before layerImpostors() is consumed;
            // the terrain/water section is independent of the forest.
            struct ForestUnit {
                size_t family = 0;
                size_t generation = 0;
                Layer::Id layerId = 0;
                Octree* tree = nullptr;
                std::vector<treeimpostor::Spot> spots;
                std::shared_ptr<LayerFoliage> foliage;
                std::string log;
            };
            std::vector<ForestUnit> units;
            units.reserve(treebiome::kFamilyCount * treebiome::kGenerations);
            for (size_t family = 0; family < treebiome::kFamilyCount; ++family) {
                const auto familyId = static_cast<treebiome::Family>(family);
                const auto& familyForest = forest[family];

                // Group this family's mixed-generation spots by generation so
                // each layer gets exactly one generated tree + one impostor.
                std::array<std::vector<treeimpostor::Spot>,
                           treebiome::kGenerations>
                    generationSpots;
                for (const auto& spot : familyForest.spots) {
                    const int generation = std::clamp(
                        spot.generation, 0,
                        static_cast<int>(treebiome::kGenerations) - 1);
                    generationSpots[static_cast<size_t>(generation)].push_back(spot);
                }

                for (size_t generation = 0;
                     generation < treebiome::kGenerations; ++generation) {
                    ForestUnit unit;
                    unit.family = family;
                    unit.generation = generation;
                    unit.layerId = treeLayerId(family, generation);
                    unit.tree = octrees.size() > static_cast<size_t>(unit.layerId)
                        ? octrees[static_cast<size_t>(unit.layerId)] : nullptr;
                    unit.spots = generationSpots[generation];
                    if (unit.spots.empty() || unit.tree == nullptr) {
                        std::ostringstream log;
                        log << "\t\t" << treebiome::layerName(familyId, generation)
                            << ": skipped (no instances)";
                        if (unit.tree == nullptr) log << " [layer missing]";
                        log << "\n";
                        unit.log = log.str();
                    }
                    units.push_back(std::move(unit));
                }
            }

            // Phase 1: generate and bake. The bake is CPU-bound and must not
            // compete with the octree thread pools that the stamp phase
            // spawns; keeping the two phases separate avoids the 4-6x
            // oversubscription slowdown of interleaved bakes and stamps.
            // The phase split is timed separately: the 36-view atlas bake is
            // now a real load cost and must be attributable from the log.
            const auto bakeStart = std::chrono::steady_clock::now();
            std::vector<std::thread> bakeWorkers;
            bakeWorkers.reserve(units.size());
            for (ForestUnit& unit : units) {
                if (unit.spots.empty() || unit.tree == nullptr) continue;
                bakeWorkers.emplace_back(
                    [this, &unit, treeLeafSize, treeNodeCap, treeClusterCap,
                     treeFoliageSize, foliageSettings]() {
                    const auto familyId = static_cast<treebiome::Family>(unit.family);
                    const size_t generation = unit.generation;

                    tree::TreeParameters treeSettings =
                        treebiome::parameters(familyId, generation);
                    if (treeLeafSize > 0.0f)
                        treeSettings.meshMinSize = treeLeafSize;
                    if (treeNodeCap > 0) treeSettings.maxNodes = treeNodeCap;
                    if (treeClusterCap > 0)
                        treeSettings.foliage.maxClusters = treeClusterCap;
                    if (treeFoliageSize > 0.0f)
                        treeSettings.foliage.size = treeFoliageSize;

                    auto treeHandler = std::make_shared<tree::TreeHandler>();
                    treeHandler->params = treeSettings;
                    treeHandler->generate();

                    const float worldHeight =
                        treebiome::worldHeight(familyId, generation);
                    const size_t assetIndex =
                        unit.family * treebiome::kGenerations + generation;
                    treeImpostors_[assetIndex] = treeimpostor::bake(
                        *treeHandler, unit.spots, worldHeight,
                        static_cast<uint32_t>(treeSettings.seed) *
                            2654435761u,
                        treebiome::trunkBarkColor(familyId),
                        foliageSettings.tint *
                            foliage::defaultFamilyTint(
                                static_cast<foliage::TreeFamily>(unit.family)),
                        familyId);
                    if (!treeImpostors_[assetIndex]) {
                        unit.log = "\t\t" +
                            std::string(treebiome::layerName(familyId, generation)) +
                            ": no geometry\n";
                        return;
                    }

                    auto foliageAsset = std::make_shared<LayerFoliage>();
                    foliageAsset->tree = std::move(treeHandler);
                    foliageAsset->family =
                        static_cast<foliage::TreeFamily>(unit.family);
                    foliageAsset->seedBase =
                        static_cast<uint32_t>(treeSettings.seed) * 2654435761u;
                    foliageAsset->settingsHash =
                        foliage::hashSettings(foliageSettings);
                    foliageAsset->revision =
                        static_cast<uint64_t>(treeSettings.seed) << 32 |
                        static_cast<uint64_t>(generation);
                    treeFoliage_[assetIndex] = foliageAsset;
                    unit.foliage = std::move(foliageAsset);
                });
            }
            for (std::thread& worker : bakeWorkers) worker.join();
            const double bakeSeconds =
                std::chrono::duration<double>(
                    std::chrono::steady_clock::now() - bakeStart)
                    .count();

            // Phase 2: stamp the generated tree into the SDF octree and build
            // the instanced leaf cards from the same transforms. The impostor
            // instances define the exact per-spot transform order.
            const auto stampPhaseStart = std::chrono::steady_clock::now();
            std::vector<std::thread> stampWorkers;
            stampWorkers.reserve(units.size());
            for (ForestUnit& unit : units) {
                if (!unit.foliage || unit.tree == nullptr) continue;
                stampWorkers.emplace_back(
                    [this, &unit, &updateHandlers, &deleteHandlers,
                     foliageSettings]() {
                    const auto familyId = static_cast<treebiome::Family>(unit.family);
                    const size_t generation = unit.generation;
                    const Layer::Id layerId = unit.layerId;
                    Octree& treeLayer = *unit.tree;
                    const std::shared_ptr<LayerFoliage>& foliageAsset = unit.foliage;
                    const tree::TreeHandler& treeHandler = *foliageAsset->tree;

                    Octree::OctreeNodeDataHandler treeUpdateHandler;
                    Octree::OctreeNodeDataHandler treeDeleteHandler;
                    if (updateHandlers.size() > static_cast<size_t>(layerId))
                        treeUpdateHandler =
                            updateHandlers[static_cast<size_t>(layerId)];
                    if (deleteHandlers.size() > static_cast<size_t>(layerId))
                        treeDeleteHandler =
                            deleteHandlers[static_cast<size_t>(layerId)];

                    const size_t assetIndex =
                        unit.family * treebiome::kGenerations + generation;
                    const auto stampStart = std::chrono::steady_clock::now();
                    const auto& impostor = treeImpostors_[assetIndex];
                    const size_t instanceCount =
                        std::min(impostor->instances.size(), unit.spots.size());
                    for (size_t i = 0; i < instanceCount; ++i) {
                        const LayerImpostorInstance& inst = impostor->instances[i];
                        Transformation treeModel(glm::vec3(inst.scale),
                                                 inst.position,
                                                 glm::degrees(inst.yaw),
                                                 0.0f, 0.0f);
                        treeHandler.applyToOctree(
                            treeLayer, treeUpdateHandler, treeDeleteHandler,
                            treeModel, treebiome::trunkMaterial(familyId),
                            simplifier);
                        foliageAsset->transforms.push_back(treeModel);
                        foliage::FoliageSystem::appendTree(
                            foliageAsset->instances, treeHandler, treeModel,
                            foliageAsset->family, foliageSettings,
                            foliageAsset->seedBase + static_cast<uint32_t>(i),
                            -1, glm::vec3(1.0f));
                    }
                    const double stampSeconds =
                        std::chrono::duration<double>(
                            std::chrono::steady_clock::now() - stampStart)
                            .count();
                    std::ostringstream log;
                    log << "\t\t" << treebiome::layerName(familyId, generation)
                        << ": " << instanceCount << " instances, "
                        << treeHandler.stats.nodes << " source nodes, "
                        << treeHandler.stats.foliageClusters
                        << " foliage clusters, height "
                        << treebiome::worldHeight(familyId, generation)
                        << " m, leaf " << treeHandler.params.meshMinSize
                        << " m, stamped in " << stampSeconds << " s\n";
                    unit.log = log.str();
                });
            }
            for (std::thread& worker : stampWorkers) worker.join();
            const double stampPhaseSeconds =
                std::chrono::duration<double>(
                    std::chrono::steady_clock::now() - stampPhaseStart)
                    .count();
            for (const ForestUnit& unit : units) std::cout << unit.log;

            const double forestSeconds =
                std::chrono::duration<double>(
                    std::chrono::steady_clock::now() - forestStart)
                    .count();
            std::cout << "\ttrees: baked and stamped in " << forestSeconds
                      << " s (bake " << bakeSeconds << " s, stamp "
                      << stampPhaseSeconds << " s)" << std::endl;
        }
        {
            std::cout << "\topaqueLayer.add(box)"<< std::endl;
            glm::vec3 min = glm::vec3(1500,0,500);
            glm::vec3 len = glm::vec3(512.0f);
            BoundingBox box = BoundingBox(min,min+len);
            Transformation model = Transformation(box.getLength()*0.5f, box.getCenter(), 0, 0, 0);
            BoxDistanceFunction function = BoxDistanceFunction(model, tileSize);
            opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(0), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
        }

        {
            std::cout << "\topaqueLayer.add(sphere)"<< std::endl;
            glm::vec3 min = glm::vec3(1500,0,500);
            glm::vec3 len = glm::vec3(512.0f);
            BoundingSphere sphere = BoundingSphere(min+3.0f*len/4.0f, 256);
            Transformation model = Transformation(glm::vec3(sphere.radius), sphere.center, 0, 0, 0);
            SphereDistanceFunction function = SphereDistanceFunction(model, tileSize);
            opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(5), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
        }

        {
            std::cout << "\topaqueLayer.del(sphere)"<< std::endl;
            glm::vec3 min = glm::vec3(1500,0,500);
            glm::vec3 len = glm::vec3(512.0f);
            BoundingSphere sphere = BoundingSphere(min+len, 128);
            Transformation model = Transformation(glm::vec3(sphere.radius), sphere.center, 0, 0, 0);
            SphereDistanceFunction function = SphereDistanceFunction(model, tileSize);
            opaqueLayer.apply(DeleteSignedDistanceOperation(), function, SimpleBrush(20), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
        }

        {
            std::cout << "\topaqueLayer.del(sphere)"<< std::endl;
            glm::vec3 min = glm::vec3(1500,0,500);
            glm::vec3 len = glm::vec3(512.0f);
            BoundingSphere sphere = BoundingSphere(min+3.0f*len/4.0f, 128);
            Transformation model = Transformation(glm::vec3(sphere.radius), sphere.center, 0, 0, 0);
            SphereDistanceFunction function = SphereDistanceFunction(model, tileSize);
            opaqueLayer.apply(DeleteSignedDistanceOperation(), function, SimpleBrush(4), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
        }
        
        {
            Transformation model = Transformation();
            std::cout << "\topaqueLayer.del(capsule)"<< std::endl;
            glm::vec3 a = glm::vec3(0,0, -3000);
            glm::vec3 b = glm::vec3(0,500,0);
            float r = 256.0f;
            CapsuleDistanceFunction function(a, b, r, model, tileSize);
            PerlinDistortDistanceEffect distortedFunction = PerlinDistortDistanceEffect(function, 64.0f, 0.1f/32.0f, kEffectOffset, kEffectBrightness, kEffectContrast, model, tileSize);
            opaqueLayer.apply(DeleteSignedDistanceOperation(), distortedFunction, SimpleBrush(7), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
        }

        if (hasTransparent) {
            std::cout << "\ttransparentLayer.add(sphere)"<< std::endl;
            glm::vec3 center = glm::vec3(1500+512.0f,512.0f,500+512.0f);
            BoundingSphere sphere = BoundingSphere(center, 64);
            Transformation model = Transformation(glm::vec3(sphere.radius), sphere.center, 0, 0, 0);
            SphereDistanceFunction function = SphereDistanceFunction(model, tileSize);
            transparentLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(1), TriplanarMappingPainter(), tileSize, simplifier, transparentUpdateHandler, transparentDeleteHandler);
        }

        if (hasTransparent) {
            std::cout << "\ttransparentLayer.add(sphere)"<< std::endl;
            glm::vec3 center = glm::vec3(1500+256.0f,256.0f,500+512.0f + 256.0f);
            BoundingSphere sphere = BoundingSphere(center, 128);
            Transformation model = Transformation(glm::vec3(sphere.radius), sphere.center, 0, 0, 0);
            SphereDistanceFunction function = SphereDistanceFunction(model, tileSize);
            transparentLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(2), TriplanarMappingPainter(), tileSize, simplifier, transparentUpdateHandler, transparentDeleteHandler);
        }

        {
            std::cout << "\topaqueLayer.add(box)"<< std::endl;
            glm::vec3 min = glm::vec3(1500,0,-1000);
            glm::vec3 len = glm::vec3(512.0f);
            BoundingBox box = BoundingBox(min,min+len);
            Transformation model = Transformation(box.getLength()*0.5f, box.getCenter(), 0, 0, 0);
            BoxDistanceFunction function = BoxDistanceFunction(model, tileSize);
            opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(0), TriplanarMappingPainter(), tileSize*4, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
        }
        
        {
            std::cout << "\topaqueLayer.add(box)"<< std::endl;
            glm::vec3 min = glm::vec3(2500,0,-1000);
            glm::vec3 len = glm::vec3(512.0f);
            BoundingBox box = BoundingBox(min,min+len);
            Transformation model = Transformation(box.getLength()*0.5f, box.getCenter(), 0, 0, 0);
            BoxDistanceFunction function = BoxDistanceFunction(model, tileSize);
            opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(0), TriplanarMappingPainter(), tileSize*0.25, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
        }
    
        if (hasTransparent) {
            std::cout << "\ttransparentLayer.add(water)"<< std::endl;
            const float waterLevel = 0.0f;
            const float bias = tileSize*2.0;
            // Sea = map ball clipped to the water plane, minus the opaque
            // terrain. The sphere keeps the shoreline round; the flat-topped
            // box stops the difference from wrapping a water dome over the
            // island (the ball's upper half is air, not sea).
            const BoundingSphere waterVolume(mapBoundingVolume.center,
                                             mapBoundingVolume.radius - bias);
            const glm::vec3 mapMin =
                mapBoundingVolume.center - glm::vec3(mapBoundingVolume.radius);
            const BoundingBox seaLevelBox(
                glm::vec3(mapMin.x, mapMin.y, mapMin.z),
                glm::vec3(mapBoundingVolume.center.x + mapBoundingVolume.radius,
                          waterLevel,
                          mapBoundingVolume.center.z + mapBoundingVolume.radius));
            Transformation seaModel(seaLevelBox.getLength()*0.5f,
                                    seaLevelBox.getCenter(), 0, 0, 0);
            BoxDistanceFunction seaLevel(seaModel, tileSize);
            OctreeDifferenceFunction belowTerrain(&opaqueLayer, waterVolume, bias);
            IntersectedDistanceFunction function(belowTerrain, seaLevel);
            NormalBrush waterBrush = NormalBrush(
                0, 
                glm::vec3(0.5f, 0.5f, 0.5f)
            );
            transparentLayer.apply(AddSignedDistanceOperation(), function, waterBrush, TriplanarMappingPainter(), tileSize, simplifier, transparentUpdateHandler, transparentDeleteHandler);
        }
    


        glm::vec3 fireSpotPosition(0.0f, 1200.0f, 0.0f);
        float fireSpotHeight = 64.0f;
        float fireSpotRadius = 128.0f;

        {
            std::cout << "\topaqueLayer.add(fire)"<< std::endl;
            BoundingSphere sphere = BoundingSphere(fireSpotPosition, fireSpotRadius);
            Transformation model = Transformation(glm::vec3(sphere.radius,fireSpotHeight,sphere.radius), sphere.center, 0, 0, 0);
            SphereDistanceFunction function = SphereDistanceFunction(model, tileSize);
            opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(4), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
        }


        {
            std::cout << "\topaqueLayer.add(road)"<< std::endl;
            std::vector<RoadSpline::ControlPoint> ctrlPts;
            glm::vec3 up(0.0f, 1.0f, 0.0f);
            int numPts = 32;
            for (int i = 0; i <= numPts; ++i) {
                float t = (float)i / (float)numPts;
                float angle = t * 2.0f * glm::pi<float>();
                float x = fireSpotRadius * glm::cos(angle);
                float y = fireSpotHeight;
                float z = fireSpotRadius * glm::sin(angle);
                ctrlPts.emplace_back(fireSpotPosition + glm::vec3(x, y, z), up);
            }

            RoadSpline roadSpline(ctrlPts);
            int numSegs = 24;
            float overlap = 0.05f;
            float halfDiag = glm::length(glm::vec2(fireSpotRadius, fireSpotRadius)) * 0.5f;
            for (int i = 0; i < numSegs; ++i) {
                float t0 = (float)i / (float)numSegs;
                float t1 = (float)(i + 1) / (float)numSegs;
                float tMin = std::max(0.0f, t0 - overlap / (float)numSegs);
                float tMax = std::min(1.0f, t1 + overlap / (float)numSegs);
                bool startCap = false;
                bool endCap   = false;
                BoundingSphere segSphere = roadSpline.boundingSphereInRange(tMin, tMax, halfDiag);
                RoadDistanceFunction roadFunc(&roadSpline, 32.0f, 96.0f,
                                              tMin, tMax, startCap, endCap,
                                              segSphere.center, segSphere.radius, Transformation(), tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), roadFunc,
                                  SimpleBrush(14), TriplanarMappingPainter(),
                                  tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
            }
        }
        glm::vec3 ringPosition(0.0f, 1000.0f, 0.0f);
        glm::vec3 ringSize(256.0f, 16.0f, 256.0f);
        float fireTileSize = tileSize * 0.125f;

        if (hasTransparent) {
            int numSegs = 12;
            float angleStep = 2.0f * glm::pi<float>() / numSegs;
            float overlap = 0.05f;
            float unitInner = 0.5f;
            float unitOuter = 1.00f;
            float unitHalfThick = 0.125f;

            Transformation tsModel = Transformation(ringSize,
                ringPosition, 0, 0, 0);
            for (int i = 0; i < numSegs; ++i) {
                std::cout << "\ttransparentLayer.add(triangleStrip " << i << ")" << std::endl;
                float a0 = i * angleStep;
                float a1 = (i + 1) * angleStep;

                glm::vec3 v0(unitInner * glm::cos(a0), 0.0f, unitInner * glm::sin(a0));
                glm::vec3 v1(unitOuter * glm::cos(a0), 0.0f, unitOuter * glm::sin(a0));
                glm::vec3 v2(unitInner * glm::cos(a1), 0.0f, unitInner * glm::sin(a1));
                glm::vec3 v3(unitOuter * glm::cos(a1), 0.0f, unitOuter * glm::sin(a1));

                float aMin = a0 - overlap * angleStep;
                float aMax = a1 + overlap * angleStep;
                float hh = unitHalfThick * ringSize.y;
                float y = ringPosition.y;
                BoundingBox aabb;
                aabb.setMin(glm::vec3(std::numeric_limits<float>::max()));
                aabb.setMax(glm::vec3(std::numeric_limits<float>::lowest()));
                int samples = 4;
                for (int j = 0; j <= samples; ++j) {
                    float a = aMin + (aMax - aMin) * ((float)j / (float)samples);
                    float rInner = unitInner * ringSize.x;
                    float rOuter = unitOuter * ringSize.x;
                    glm::vec3 inner(rInner * glm::cos(a), y - hh, rInner * glm::sin(a));
                    glm::vec3 outer(rOuter * glm::cos(a), y + hh, rOuter * glm::sin(a));
                    aabb.setMin(glm::min(aabb.getMin(), inner));
                    aabb.setMin(glm::min(aabb.getMin(), outer));
                    aabb.setMax(glm::max(aabb.getMax(), inner));
                    aabb.setMax(glm::max(aabb.getMax(), outer));
                }
                glm::vec3 segCenter = aabb.getCenter();
                float segRadius = glm::length(aabb.getLength()) * 0.5f;

                TriangleStripDistanceFunction tsFunc(v0, v1, v2, v3, unitHalfThick,
                                                        segCenter, segRadius, tsModel, tileSize);
                transparentLayer.apply(AddSignedDistanceOperation(), tsFunc,
                                    SimpleBrush(0), TriplanarMappingPainter(),
                                    fireTileSize, simplifier, transparentUpdateHandler, transparentDeleteHandler);
            }
        }


        {
            std::cout << "\topaqueLayer.paint(box)"<< std::endl;
            glm::vec3 min = glm::vec3(2500+128,256-128,-1000+128);
            glm::vec3 len = glm::vec3(256.0f, 512.0f, 512.0f);
            BoundingBox box = BoundingBox(min,min+len);
            Transformation model = Transformation(box.getLength()*0.5f, box.getCenter(), 0, 0, 0);
            BoxDistanceFunction function = BoxDistanceFunction(model, tileSize);
            opaqueLayer.apply(PaintSignedDistanceOperation(), function, SimpleBrush(1), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
        }
        
        {
            std::cout << "\topaqueLayer.paint(box)"<< std::endl;
            glm::vec3 min = glm::vec3(1500+128,256-128,-1000+128);
            glm::vec3 len = glm::vec3(256.0f, 512.0f, 512.0f);
            BoundingBox box = BoundingBox(min,min+len);
            Transformation model = Transformation(box.getLength()*0.5f, box.getCenter(), 0, 0, 0);
            BoxDistanceFunction function = BoxDistanceFunction(model, tileSize);
            opaqueLayer.apply(PaintSignedDistanceOperation(), function, SimpleBrush(1), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
        }

        // ── Infinite terrain camera listener ─────────────────────────────
        // The finite map above is the starting island. This listener keeps
        // stamping the same infinite heightmap around the camera as it moves.
        // It only ever unions new terrain (never replaces existing geometry),
        // so every shape built above and every later brush edit stays intact.
        if (settings_) {
            infiniteTerrainListener_ = std::make_shared<InfiniteTerrainListener>(
                opaqueLayer, opaqueUpdateHandler, opaqueDeleteHandler,
                *settings_, mapBoundingVolume, static_cast<float>(tileSize),
                static_cast<float>(height));
            std::cout << "\tinfinite terrain: camera listener attached"
                      << std::endl;
        }
    }

private:
    Settings* settings_ = nullptr;
    std::shared_ptr<InfiniteTerrainListener> infiniteTerrainListener_;
    // Index = family * kGenerations + generation; layer id is LAYER_TREES + i.
    std::array<std::shared_ptr<const LayerImpostor>,
               treebiome::kFamilyCount * treebiome::kGenerations>
        treeImpostors_{};
    // Same index mapping as treeImpostors_; one retained source tree per unit.
    std::array<std::shared_ptr<LayerFoliage>,
               treebiome::kFamilyCount * treebiome::kGenerations>
        treeFoliage_{};
};
