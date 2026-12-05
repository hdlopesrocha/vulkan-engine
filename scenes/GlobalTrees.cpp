#include "GlobalTrees.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <semaphore>
#include <sstream>
#include <thread>
#include <utility>

#include "../models/tree/foliage/FoliageSystem.hpp"
#include "../models/tree/foliage/FoliageTreeFamily.hpp"
#include "../math/GradientPerlinSurface.hpp"
#include "../math/HeightMap.hpp"
#include "../space/Octree.hpp"
#include "../types/Settings.hpp"
#include "../utils/LayerFoliage.hpp"
#include "../utils/TreeBiomeCatalog.hpp"
#include "../utils/TreeBiomeFamily.hpp"
#include "../utils/TreeImpostor.hpp"
#include "../utils/TreeImpostorFamilyForest.hpp"
#include "../utils/TreeImpostorSpot.hpp"
#include "../models/tree/TreeHandler.hpp"
#include "../models/tree/TreeParameters.hpp"
#include "Scene.hpp"

GlobalTrees::GlobalTrees() {
    static_assert(kLayerCount == treebiome::kFamilyCount * treebiome::kGenerations,
                  "global tree layer count diverged from the tree catalogue");
    static_assert(kLayerCount == static_cast<size_t>(LAYER_TREES_LAST - LAYER_TREES + 1),
                  "global tree layer ids diverged from GlobalTrees::kLayerCount");

    layers_.reserve(kLayerCount);
    for (size_t family = 0; family < treebiome::kFamilyCount; ++family) {
        for (size_t generation = 0; generation < treebiome::kGenerations;
             ++generation) {
            const auto familyId = static_cast<treebiome::Family>(family);
            auto octree = std::make_shared<Octree>(
                BoundingCube(glm::vec3(0.0f), 30.0f), 512.0f);
            auto layer = std::make_shared<Layer>(
                treeLayerId(family, generation),
                treebiome::layerName(familyId, generation),
                LayerRendererType::Solid, std::move(octree));
            layer->setEnabled(false);
            layer->setGlobal(true);
            layers_.push_back(std::move(layer));
        }
    }
}

GlobalTrees::~GlobalTrees() {
    stop();
}

void GlobalTrees::start(const Settings &settings) {
    if (running_.load(std::memory_order_acquire) ||
        complete_.load(std::memory_order_acquire)) {
        return;
    }

    Parameters parameters;
    parameters.foliage = settings.foliage;
    parameters.treesPerFamily = 36;
    if (std::getenv("VULKAN_NO_TREES") != nullptr) {
        parameters.treesPerFamily = 0;
    } else if (const char *env = std::getenv("VULKAN_TREES_PER_FAMILY")) {
        const long value = std::atol(env);
        if (value >= 0) parameters.treesPerFamily = static_cast<size_t>(value);
    }
    if (const char *env = std::getenv("VULKAN_TREE_MIN_SIZE")) {
        const float value = static_cast<float>(std::atof(env));
        if (value > 0.0f) parameters.treeLeafSize = value;
    }
    if (const char *env = std::getenv("VULKAN_TREE_NODES")) {
        const long value = std::atol(env);
        if (value > 0) parameters.treeNodeCap = static_cast<int>(value);
    }
    if (const char *env = std::getenv("VULKAN_TREE_CLUSTERS")) {
        const long value = std::atol(env);
        if (value > 0) parameters.treeClusterCap = static_cast<int>(value);
    }
    if (const char *env = std::getenv("VULKAN_TREE_FOLIAGE_SIZE")) {
        const float value = static_cast<float>(std::atof(env));
        if (value > 0.0f) parameters.treeFoliageSize = value;
    }

    startedAt_ = std::chrono::steady_clock::now();
    running_.store(true, std::memory_order_release);
    thread_ = std::thread([this, parameters]() { run(parameters); });
    std::cout << "[GlobalTrees] build started ("
              << parameters.treesPerFamily << " trees/family)" << std::endl;
}

void GlobalTrees::run(Parameters parameters) {
    try {
        const auto start = std::chrono::steady_clock::now();
        constexpr int kMainTileSize = 32;

        // Phase 1 L1/L3: the nine units used to run all at once, and each bake
        // launched four view workers, so nine units produced 36 runnable
        // raster threads on a 16-thread host. The Main loader then competed
        // with the stamp phase. Bound the unit-level concurrency and let the
        // per-unit view workers stay independent; the defaults fill the host
        // without oversubscribing it. Both knobs are diagnostics for A/Bs.
        auto workerLimit = [](const char* name, size_t fallback) {
            if (const char* env = std::getenv(name)) {
                const long value = std::atol(env);
                if (value >= 1 && value <= static_cast<long>(kLayerCount))
                    return static_cast<size_t>(value);
            }
            return fallback;
        };
        const size_t bakeUnits = workerLimit("VULKAN_TREE_BAKE_UNITS", 4);
        const size_t stampUnits = workerLimit("VULKAN_TREE_STAMP_UNITS", 6);
        std::ostringstream budgetLog;
        budgetLog << "[GlobalTrees] worker budget: bake " << bakeUnits
                  << " units, stamp " << stampUnits << " units\n";
        std::cout << budgetLog.str() << std::flush;

        std::counting_semaphore<kLayerCount> bakeSlots(
            static_cast<std::ptrdiff_t>(bakeUnits));
        std::counting_semaphore<kLayerCount> stampSlots(
            static_cast<std::ptrdiff_t>(stampUnits));
        struct SlotGuard {
            std::counting_semaphore<kLayerCount>& slots;
            explicit SlotGuard(std::counting_semaphore<kLayerCount>& s)
                : slots(s) { slots.acquire(); }
            ~SlotGuard() { slots.release(); }
        };
        constexpr int kMainTerrainHeight = 2048;
        constexpr float kMainMapRadius = 4096.0f;

        // The global trees must line up with MainSceneLoader's terrain. Both
        // use the same GradientPerlinSurface parameters and map sphere.
        GradientPerlinSurface heightFunction(
            kMainTerrainHeight, 1.0f / (256.0f * kMainTileSize), -64);
        const BoundingSphere mapVolume(glm::vec3(0.0f), kMainMapRadius);
        HeightMap heightMap(heightFunction, BoundingBox(mapVolume), kMainTileSize);

        const auto placeStart = std::chrono::steady_clock::now();
        const treeimpostor::ForestLayout forest =
            treeimpostor::findBiomeForests(heightMap, mapVolume,
                                           parameters.treesPerFamily);
        const double placeSeconds = std::chrono::duration<double>(
            std::chrono::steady_clock::now() - placeStart).count();
        std::cout << "[load] global trees placement " << placeSeconds * 1000.0
                  << " ms" << std::endl;

        struct Unit {
            size_t family = 0;
            size_t generation = 0;
            size_t index = 0;
            std::vector<treeimpostor::Spot> spots;
            std::shared_ptr<LayerFoliage> foliage;
            std::string log;
        };

        std::vector<Unit> units;
        units.reserve(kLayerCount);
        for (size_t family = 0; family < treebiome::kFamilyCount; ++family) {
            const auto &familyForest = forest[family];
            std::array<std::vector<treeimpostor::Spot>, treebiome::kGenerations>
                generationSpots;
            for (const auto &spot : familyForest.spots) {
                const int generation = std::clamp(
                    spot.generation, 0,
                    static_cast<int>(treebiome::kGenerations) - 1);
                generationSpots[static_cast<size_t>(generation)].push_back(spot);
            }
            for (size_t generation = 0; generation < treebiome::kGenerations;
                 ++generation) {
                Unit unit;
                unit.family = family;
                unit.generation = generation;
                unit.index = family * treebiome::kGenerations + generation;
                unit.spots = std::move(generationSpots[generation]);
                units.push_back(std::move(unit));
            }
        }

        size_t totalInstances = 0;
        for (const Unit &unit : units) totalInstances += unit.spots.size();
        std::cout << "[GlobalTrees] " << totalInstances
                  << " instances across " << treebiome::kFamilyCount
                  << " families x " << treebiome::kGenerations
                  << " generations" << std::endl;

        const auto bakeStart = std::chrono::steady_clock::now();
        std::vector<std::thread> bakeWorkers;
        bakeWorkers.reserve(units.size());
        for (Unit &unit : units) {
            if (unit.spots.empty()) continue;
            bakeWorkers.emplace_back([this, &unit, &parameters, &bakeSlots]() {
                SlotGuard slot(bakeSlots);
                const auto familyId =
                    static_cast<treebiome::Family>(unit.family);
                const size_t generation = unit.generation;

                tree::TreeParameters treeSettings =
                    treebiome::parameters(familyId, generation);
                if (parameters.treeLeafSize > 0.0f)
                    treeSettings.meshMinSize = parameters.treeLeafSize;
                if (parameters.treeNodeCap > 0)
                    treeSettings.maxNodes = parameters.treeNodeCap;
                if (parameters.treeClusterCap > 0)
                    treeSettings.foliage.maxClusters = parameters.treeClusterCap;
                if (parameters.treeFoliageSize > 0.0f)
                    treeSettings.foliage.size = parameters.treeFoliageSize;

                auto treeHandler = std::make_shared<tree::TreeHandler>();
                treeHandler->params = treeSettings;
                if (cancel_.load(std::memory_order_acquire)) return;
                treeHandler->generate();
                if (cancel_.load(std::memory_order_acquire)) return;

                const float worldHeight =
                    treebiome::worldHeight(familyId, generation);
                impostors_[unit.index] = treeimpostor::bake(
                    *treeHandler, unit.spots, worldHeight,
                    static_cast<uint32_t>(treeSettings.seed) * 2654435761u,
                    treebiome::trunkBarkColor(familyId),
                    parameters.foliage.tint *
                        foliage::defaultFamilyTint(
                            static_cast<foliage::TreeFamily>(unit.family)),
                    familyId);
                if (!impostors_[unit.index]) {
                    unit.log = "\t[GlobalTrees] " +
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
                    foliage::hashSettings(parameters.foliage);
                foliageAsset->revision =
                    static_cast<uint64_t>(treeSettings.seed) << 32 |
                    static_cast<uint64_t>(generation);
                foliage_[unit.index] = foliageAsset;
                unit.foliage = std::move(foliageAsset);
            });
        }
        for (std::thread &worker : bakeWorkers) worker.join();
        const double bakeSeconds = std::chrono::duration<double>(
            std::chrono::steady_clock::now() - bakeStart).count();
        std::cout << "[load] global trees bake " << bakeSeconds * 1000.0
                  << " ms" << std::endl;

        const auto stampStart = std::chrono::steady_clock::now();
        std::vector<std::thread> stampWorkers;
        stampWorkers.reserve(units.size());
        for (Unit &unit : units) {
            if (!unit.foliage) continue;
            stampWorkers.emplace_back([this, &unit, &parameters, &stampSlots]() {
                SlotGuard slot(stampSlots);
                const auto familyId =
                    static_cast<treebiome::Family>(unit.family);
                const size_t generation = unit.generation;
                const std::shared_ptr<LayerFoliage> &foliageAsset = unit.foliage;
                const tree::TreeHandler &treeHandler = *foliageAsset->tree;
                Octree &treeLayer = *layers_[unit.index]->octree();
                // Stamping must supply callable handlers: Octree::apply invokes
                // them for changed chunk nodes, and an empty std::function
                // throws. Global trees render through the raymarch table, so a
                // no-op sink is correct (no chunk collector/upload path).
                Octree::OctreeNodeDataHandler noop =
                    [](const OctreeNodeData &) {};

                const auto &impostor = impostors_[unit.index];
                const size_t instanceCount =
                    std::min(impostor->instances.size(), unit.spots.size());
                const auto stampUnitStart = std::chrono::steady_clock::now();
                for (size_t i = 0; i < instanceCount; ++i) {
                    if (cancel_.load(std::memory_order_acquire)) return;
                    const LayerImpostorInstance &inst = impostor->instances[i];
                    Transformation treeModel(glm::vec3(inst.scale),
                                             inst.position,
                                             glm::degrees(inst.yaw),
                                             0.0f, 0.0f);
                    treeHandler.applyToOctree(
                        treeLayer, noop, noop, treeModel,
                        treebiome::trunkMaterial(familyId), Simplifier(0.05f));
                    foliageAsset->transforms.push_back(treeModel);
                    foliage::FoliageSystem::appendTree(
                        foliageAsset->instances, treeHandler, treeModel,
                        foliageAsset->family, parameters.foliage,
                        foliageAsset->seedBase + static_cast<uint32_t>(i),
                        -1, glm::vec3(1.0f));
                }
                const double stampSeconds = std::chrono::duration<double>(
                    std::chrono::steady_clock::now() - stampUnitStart).count();
                std::ostringstream log;
                log << "\t[GlobalTrees] "
                    << treebiome::layerName(familyId, generation) << ": "
                    << instanceCount << " instances, "
                    << treeHandler.stats.nodes << " source nodes, "
                    << treeHandler.stats.foliageClusters
                    << " foliage clusters, height "
                    << treebiome::worldHeight(familyId, generation)
                    << " m, leaf " << treeHandler.params.meshMinSize
                    << " m, stamped in " << stampSeconds << " s\n";
                unit.log = log.str();
            });
        }
        for (std::thread &worker : stampWorkers) worker.join();
        const double stampSeconds = std::chrono::duration<double>(
            std::chrono::steady_clock::now() - stampStart).count();
        std::cout << "[load] global trees stamp " << stampSeconds * 1000.0
                  << " ms" << std::endl;
        for (const Unit &unit : units) std::cout << unit.log;

        const double totalSeconds = std::chrono::duration<double>(
            std::chrono::steady_clock::now() - start).count();
        std::cout << "[GlobalTrees] baked and stamped in " << totalSeconds
                  << " s (bake " << bakeSeconds << " s, stamp "
                  << stampSeconds << " s)" << std::endl;
        std::cout << "[load] global trees total " << totalSeconds * 1000.0
                  << " ms" << std::endl;
    } catch (const std::exception &e) {
        std::cerr << "[GlobalTrees] build failed: " << e.what() << std::endl;
    } catch (...) {
        std::cerr << "[GlobalTrees] build failed (unknown error)" << std::endl;
    }

    running_.store(false, std::memory_order_release);
    complete_.store(true, std::memory_order_release);
}

bool GlobalTrees::publish() {
    if (!complete_.load(std::memory_order_acquire) ||
        published_.exchange(true, std::memory_order_acq_rel)) {
        return false;
    }
    for (size_t i = 0; i < layers_.size(); ++i) {
        layers_[i]->setImpostor(impostors_[i]);
        layers_[i]->setFoliage(foliage_[i]);
        // Render + Impostor both on: the default near/far hand-off. A
        // no-tree build has no asset and keeps the layer hidden.
        if (impostors_[i]) layers_[i]->setEnabled(true);
    }
    const double publishMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - startedAt_).count();
    std::cout << "[GlobalTrees] published " << layers_.size()
              << " shared tree layers (" << publishMs
              << " ms after build start)" << std::endl;
    std::cout << "[load] global trees published " << publishMs << " ms"
              << std::endl;
    return true;
}

void GlobalTrees::stop() {
    cancel_.store(true, std::memory_order_release);
    if (thread_.joinable()) thread_.join();
    running_.store(false, std::memory_order_release);
    for (auto &layer : layers_) {
        if (!layer) continue;
        if (auto tree = layer->octreeRef()) tree->threadPool.stop();
    }
}
