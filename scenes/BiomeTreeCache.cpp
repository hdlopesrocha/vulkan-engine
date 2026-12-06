#include "BiomeTreeCache.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <semaphore>
#include <thread>
#include <vector>

#include "../models/tree/TreeHandler.hpp"
#include "../models/tree/foliage/FoliageTreeFamily.hpp"
#include "../utils/TreeBiomeCatalog.hpp"
#include "../utils/TreeBiomeFamily.hpp"
#include "../utils/TreeImpostor.hpp"

namespace sceneforest {
namespace {

bool cancelled(const std::atomic<bool>* cancel) {
    return cancel != nullptr && cancel->load(std::memory_order_acquire);
}

} // namespace

std::shared_ptr<const BiomeTreeCache::ModelSet> BiomeTreeCache::getOrBuild(
    const BuildSettings& settings, std::atomic<bool>* cancel,
    const char* logName) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (models_) return models_;
    }

    std::unique_lock<std::mutex> lock(mutex_);
    if (models_) return models_;
    if (building_) {
        cv_.wait(lock, [this]() { return models_ != nullptr || !building_; });
        return models_;
    }
    building_ = true;
    lock.unlock();

    std::shared_ptr<const ModelSet> built = build(settings, cancel, logName);

    lock.lock();
    if (built) models_ = built;
    building_ = false;
    cv_.notify_all();
    return built;
}

bool BiomeTreeCache::ready() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return models_ != nullptr;
}

std::shared_ptr<const BiomeTreeCache::ModelSet> BiomeTreeCache::build(
    const BuildSettings& settings, std::atomic<bool>* cancel,
    const char* logName) {
    const char* name = logName ? logName : "BiomeTreeCache";
    auto models = std::make_shared<ModelSet>();
    const auto start = std::chrono::steady_clock::now();

    auto workerLimit = [](const char* envName, size_t fallback) {
        if (const char* env = std::getenv(envName)) {
            const long value = std::atol(env);
            if (value >= 1 && value <= static_cast<long>(kLayerCount))
                return static_cast<size_t>(value);
        }
        return fallback;
    };
    const size_t buildUnits = workerLimit("VULKAN_TREE_BAKE_UNITS", 4);
    std::counting_semaphore<kLayerCount> slots(
        static_cast<std::ptrdiff_t>(buildUnits));
    struct SlotGuard {
        std::counting_semaphore<kLayerCount>& slots;
        explicit SlotGuard(std::counting_semaphore<kLayerCount>& s)
            : slots(s) { slots.acquire(); }
        ~SlotGuard() { slots.release(); }
    };

    std::cout << "[" << name << "] tree model cache build ("
              << buildUnits << " units)" << std::endl;

    std::vector<std::thread> workers;
    workers.reserve(kLayerCount);
    for (size_t family = 0; family < treebiome::kFamilyCount; ++family) {
        for (size_t generation = 0; generation < treebiome::kGenerations;
             ++generation) {
            const size_t index = family * treebiome::kGenerations + generation;
            workers.emplace_back([&models, &settings, &slots, cancel, index,
                                  family, generation, name]() {
                SlotGuard slot(slots);
                if (cancelled(cancel)) return;
                const auto familyId =
                    static_cast<treebiome::Family>(family);

                tree::TreeParameters treeSettings =
                    treebiome::parameters(familyId, generation);
                if (settings.treeLeafSize > 0.0f)
                    treeSettings.meshMinSize = settings.treeLeafSize;
                if (settings.treeNodeCap > 0)
                    treeSettings.maxNodes = settings.treeNodeCap;
                if (settings.treeClusterCap > 0)
                    treeSettings.foliage.maxClusters = settings.treeClusterCap;
                if (settings.treeFoliageSize > 0.0f)
                    treeSettings.foliage.size = settings.treeFoliageSize;

                auto treeHandler = std::make_shared<tree::TreeHandler>();
                treeHandler->params = treeSettings;
                const auto unitStart = std::chrono::steady_clock::now();
                treeHandler->generate();
                if (cancelled(cancel)) return;

                auto atlas = treeimpostor::bakeAtlas(
                    *treeHandler,
                    static_cast<uint32_t>(treeSettings.seed) * 2654435761u,
                    treebiome::trunkBarkColor(familyId),
                    settings.foliage.tint *
                        foliage::defaultFamilyTint(
                            static_cast<foliage::TreeFamily>(family)),
                    familyId);
                if (!atlas) {
                    std::cerr << "[" << name << "] "
                              << treebiome::layerName(familyId, generation)
                              << ": no geometry" << std::endl;
                    return;
                }

                BiomeTreeModel& model = (*models)[index];
                model.tree = std::move(treeHandler);
                model.atlas = std::move(atlas);
                model.seedBase =
                    static_cast<uint32_t>(treeSettings.seed) * 2654435761u;
                model.worldHeight =
                    treebiome::worldHeight(familyId, generation);
                const double seconds = std::chrono::duration<double>(
                    std::chrono::steady_clock::now() - unitStart).count();
                std::cout << "\t[" << name << "] "
                          << treebiome::layerName(familyId, generation)
                          << ": " << model.tree->stats.nodes
                          << " nodes, " << model.tree->stats.foliageClusters
                          << " clusters, model+atlas " << seconds << " s"
                          << std::endl;
            });
        }
    }
    for (std::thread& worker : workers) worker.join();

    if (cancelled(cancel)) return nullptr;
    for (const BiomeTreeModel& model : *models) {
        if (!model.tree || !model.atlas) {
            std::cerr << "[" << name << "] cache build incomplete"
                      << std::endl;
            return nullptr;
        }
    }

    const double seconds = std::chrono::duration<double>(
        std::chrono::steady_clock::now() - start).count();
    std::cout << "[" << name << "] nine tree models cached in " << seconds
              << " s" << std::endl;
    return models;
}

} // namespace sceneforest
