#include "src/world/scenes/PlantCache.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <semaphore>
#include <thread>
#include <vector>

#include "src/world/plants/PlantGenerator.hpp"
#include "src/world/plants/PlantInfo.hpp"
#include "src/world/trees/TreeHandler.hpp"
#include "src/world/trees/foliage/FoliageTreeFamily.hpp"
#include "src/world/trees/TreeImpostor.hpp"

std::shared_ptr<const PlantCache::ModelSet> PlantCache::getOrBuild(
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

    std::shared_ptr<const ModelSet> built = build(logName);

    lock.lock();
    if (built) models_ = built;
    building_ = false;
    cv_.notify_all();
    return built;
}

bool PlantCache::ready() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return models_ != nullptr;
}

std::shared_ptr<const PlantCache::ModelSet> PlantCache::build(
    const char* logName) {
    const char* name = logName ? logName : "PlantCache";
    auto models = std::make_shared<ModelSet>();
    const auto start = std::chrono::steady_clock::now();

    size_t buildUnits = std::min<size_t>(4, kLayerCount);
    if (const char* env = std::getenv("VULKAN_PLANT_BAKE_UNITS")) {
        const long value = std::atol(env);
        if (value >= 1 && value <= static_cast<long>(kLayerCount))
            buildUnits = static_cast<size_t>(value);
    }

    std::cout << "[" << name << "] plant model cache build (" << buildUnits
              << " units)" << std::endl;

    std::counting_semaphore<kLayerCount> slots(
        static_cast<std::ptrdiff_t>(buildUnits));
    struct SlotGuard {
        std::counting_semaphore<kLayerCount>& slots;
        explicit SlotGuard(std::counting_semaphore<kLayerCount>& s)
            : slots(s) { slots.acquire(); }
        ~SlotGuard() { slots.release(); }
    };

    std::vector<std::thread> workers;
    workers.reserve(kLayerCount);
    for (size_t family = 0; family < plantbiome::kPlantFamilyCount; ++family) {
        for (size_t generation = 0;
             generation < plantbiome::kPlantGenerations; ++generation) {
            const size_t index =
                family * plantbiome::kPlantGenerations + generation;
            workers.emplace_back([&models, &slots, index, family, generation,
                                  name]() {
                SlotGuard slot(slots);
                const auto familyId =
                    static_cast<plantbiome::PlantFamily>(family);
                const plantbiome::PlantInfo info =
                    plantbiome::plantInfo(familyId, generation);
                const uint32_t seedBase =
                    (0x9e3779b9u ^
                     static_cast<uint32_t>(index + 1u) * 2654435761u);

                auto handler = std::make_shared<tree::TreeHandler>();
                const auto unitStart = std::chrono::steady_clock::now();
                plantbiome::generatePlant(familyId, generation, seedBase,
                                          *handler);
                const glm::vec3 foliageTint =
                    info.foliageTint *
                    foliage::defaultFamilyTint(info.cardFamily);
                auto atlas = treeimpostor::bakeAtlas(
                    *handler, seedBase, info.stemColor, foliageTint,
                    info.leafCellBase);
                if (!atlas) {
                    std::cerr << "[" << name << "] "
                              << plantbiome::layerName(familyId, generation)
                              << ": no geometry" << std::endl;
                    return;
                }

                sceneforest::BiomeTreeModel& model = (*models)[index];
                model.tree = std::move(handler);
                model.atlas = std::move(atlas);
                model.seedBase = seedBase;
                model.worldHeight = info.worldHeight;
                const double seconds = std::chrono::duration<double>(
                    std::chrono::steady_clock::now() - unitStart).count();
                std::cout << "\t[" << name << "] "
                          << plantbiome::layerName(familyId, generation)
                          << ": " << model.tree->stats.nodes << " nodes, "
                          << model.tree->stats.segments << " capsules, "
                          << model.tree->stats.foliageClusters
                          << " clusters, model+atlas " << seconds << " s"
                          << std::endl;
            });
        }
    }
    for (std::thread& worker : workers) worker.join();

    for (const sceneforest::BiomeTreeModel& model : *models) {
        if (!model.tree || !model.atlas) {
            std::cerr << "[" << name << "] cache build incomplete"
                      << std::endl;
            return nullptr;
        }
    }

    const double seconds = std::chrono::duration<double>(
        std::chrono::steady_clock::now() - start).count();
    std::cout << "[" << name << "] " << kLayerCount
              << " desert plant models cached in " << seconds << " s"
              << std::endl;
    return models;
}
