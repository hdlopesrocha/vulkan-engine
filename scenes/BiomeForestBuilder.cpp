#include "BiomeForestBuilder.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <limits>
#include <mutex>
#include <semaphore>
#include <sstream>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "../math/HeightMap.hpp"
#include "../math/geometry/BoundingBox.hpp"
#include "../math/geometry/BoundingSphere.hpp"
#include "../models/tree/TreeHandler.hpp"
#include "../models/tree/TreeParameters.hpp"
#include "../models/tree/foliage/FoliageSystem.hpp"
#include "../space/Octree.hpp"
#include "../utils/LayerFoliage.hpp"
#include "../utils/TreeBiomeCatalog.hpp"
#include "../utils/TreeBiomeFamily.hpp"
#include "../utils/TreeImpostor.hpp"
#include "../utils/TreeImpostorFamilyForest.hpp"
#include "../utils/TreeImpostorSpot.hpp"

namespace sceneforest {
namespace {

struct Unit {
    size_t family = 0;
    size_t generation = 0;
    size_t index = 0;
    std::vector<treeimpostor::Spot> spots;
    std::shared_ptr<LayerFoliage> foliage;
    std::string log;
};

// One finished stamp unit as the coordinator sees it. `stamped` is false when
// the unit bailed out on cancellation; such a unit is never reported to the
// completion callback, but still counts as finished so the scheduler drains.
struct CompletedUnit {
    size_t index = 0;
    bool stamped = false;
};

bool cancelled(const std::atomic<bool>* cancel) {
    return cancel != nullptr && cancel->load(std::memory_order_acquire);
}

} // namespace

Assets build(const HeightFunction& heightFunction,
             const BoundingBox& heightBounds, float heightStep,
             const BoundingSphere& mapVolume,
             std::span<Octree* const> targetOctrees,
             const std::shared_ptr<BiomeTreeCache>& treeCache,
             const BuildSettings& settings, std::atomic<bool>* cancel,
             const char* logName, const char* phaseName,
             const glm::vec3& rootMin, float rootSize,
             const UnitCompleteCallback& onUnitComplete) {
    Assets assets;
    const char* name = logName ? logName : "BiomeForest";
    if (settings.treesPerFamily == 0) {
        std::cout << "[" << name << "] trees disabled; no forest built"
                  << std::endl;
        return assets;
    }
    if (!treeCache) {
        std::cerr << "[" << name << "] no tree model cache" << std::endl;
        return assets;
    }
    if (targetOctrees.size() != kLayerCount) {
        std::cerr << "[" << (logName ? logName : "BiomeForest")
                  << "] expected " << kLayerCount << " target layers, got "
                  << targetOctrees.size() << std::endl;
        return assets;
    }
    for (Octree* tree : targetOctrees) {
        if (tree == nullptr) {
            std::cerr << "[" << (logName ? logName : "BiomeForest")
                      << "] target layer octree is null" << std::endl;
            return assets;
        }
    }
    if (rootSize > 0.0f) {
        for (Octree* tree : targetOctrees) {
            tree->setMin(rootMin);
            tree->setLength(rootSize);
            tree->reset();
        }
    }

    const char* phase = phaseName ? phaseName : "biome forest";
    const float sampleStep = std::max(heightStep, 1.0f);

    try {
        const auto start = std::chrono::steady_clock::now();

        const std::shared_ptr<const BiomeTreeCache::ModelSet> models =
            treeCache->getOrBuild(settings, cancel, name);
        if (!models) {
            std::cerr << "[" << name << "] no baked tree models" << std::endl;
            return assets;
        }

        auto workerLimit = [](const char* envName, size_t fallback) {
            if (const char* env = std::getenv(envName)) {
                const long value = std::atol(env);
                if (value >= 1 && value <= static_cast<long>(kLayerCount))
                    return static_cast<size_t>(value);
            }
            return fallback;
        };
        const size_t stampUnits = workerLimit("VULKAN_TREE_STAMP_UNITS", 6);
        std::cout << "[" << name << "] worker budget: stamp " << stampUnits
                  << " units" << std::endl;

        std::counting_semaphore<kLayerCount> stampSlots(
            static_cast<std::ptrdiff_t>(stampUnits));
        struct SlotGuard {
            std::counting_semaphore<kLayerCount>& slots;
            explicit SlotGuard(std::counting_semaphore<kLayerCount>& s)
                : slots(s) { slots.acquire(); }
            ~SlotGuard() { slots.release(); }
        };

        const HeightMap heightMap(heightFunction, heightBounds, sampleStep);

        const auto placeStart = std::chrono::steady_clock::now();
        const treeimpostor::ForestLayout forest =
            treeimpostor::findBiomeForests(heightMap, mapVolume,
                                           settings.treesPerFamily,
                                           settings.forestMask);
        const double placeSeconds = std::chrono::duration<double>(
            std::chrono::steady_clock::now() - placeStart).count();
        std::cout << "[load] " << phase << " placement "
                  << placeSeconds * 1000.0 << " ms" << std::endl;

        std::vector<Unit> units;
        units.reserve(kLayerCount);
        for (size_t family = 0; family < treebiome::kFamilyCount; ++family) {
            const auto& familyForest = forest[family];
            std::array<std::vector<treeimpostor::Spot>,
                       treebiome::kGenerations>
                generationSpots;
            for (const auto& spot : familyForest.spots) {
                const int generation = std::clamp(
                    spot.generation, 0,
                    static_cast<int>(treebiome::kGenerations) - 1);
                generationSpots[static_cast<size_t>(generation)].push_back(
                    spot);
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

        assets.instances = 0;
        for (const Unit& unit : units) assets.instances += unit.spots.size();
        std::cout << "[" << name << "] " << assets.instances
                  << " instances across " << treebiome::kFamilyCount
                  << " families x " << treebiome::kGenerations
                  << " generations" << std::endl;

        const auto instanceStart = std::chrono::steady_clock::now();
        for (Unit& unit : units) {
            if (unit.spots.empty()) continue;
            if (cancelled(cancel)) return assets;
            const BiomeTreeModel& model = (*models)[unit.index];
            if (!model.tree || !model.atlas) {
                unit.log = "\t[" + std::string(name) + "] " +
                    treebiome::layerName(
                        static_cast<treebiome::Family>(unit.family),
                        unit.generation) +
                    ": baked model missing\n";
                continue;
            }

            auto impostor = std::make_shared<LayerImpostor>();
            impostor->atlasData = model.atlas;
            impostor->revision = model.atlas->revision;
            impostor->instances = treeimpostor::makeInstances(
                *model.atlas, unit.spots, model.worldHeight);
            assets.impostors[unit.index] = std::move(impostor);

            auto foliageAsset = std::make_shared<LayerFoliage>();
            foliageAsset->tree = model.tree;
            foliageAsset->family =
                static_cast<foliage::TreeFamily>(unit.family);
            foliageAsset->seedBase = model.seedBase;
            foliageAsset->settingsHash =
                foliage::hashSettings(settings.foliage);
            foliageAsset->revision =
                model.atlas->revision ^
                static_cast<uint64_t>(unit.generation + 1u);
            assets.foliage[unit.index] = foliageAsset;
            unit.foliage = std::move(foliageAsset);
        }
        const double instanceSeconds = std::chrono::duration<double>(
            std::chrono::steady_clock::now() - instanceStart).count();
        std::cout << "[load] " << phase << " instances "
                  << instanceSeconds * 1000.0 << " ms" << std::endl;

        // Stamping one unit: the unit owns its octree and its asset slice, so
        // the order units run in cannot change any stamped content. Returns
        // false when cancellation interrupted the unit.
        auto stampUnit = [&](Unit& unit) {
            const auto familyId =
                static_cast<treebiome::Family>(unit.family);
            const size_t generation = unit.generation;
            const std::shared_ptr<LayerFoliage>& foliageAsset =
                unit.foliage;
            const tree::TreeHandler& treeHandler = *foliageAsset->tree;
            Octree& treeLayer = *targetOctrees[unit.index];
            // Stamping supplies callable handlers: Octree::apply invokes them
            // for changed chunk nodes and an empty std::function throws. The
            // forest renders through the raymarch table, so a no-op sink is
            // correct.
            Octree::OctreeNodeDataHandler noop = [](const OctreeNodeData&) {};

            const auto& impostor = assets.impostors[unit.index];
            const size_t instanceCount =
                std::min(impostor->instances.size(), unit.spots.size());
            const auto stampUnitStart = std::chrono::steady_clock::now();
            for (size_t i = 0; i < instanceCount; ++i) {
                if (cancelled(cancel)) return false;
                const LayerImpostorInstance& inst = impostor->instances[i];
                Transformation treeModel(
                    glm::vec3(inst.scale), inst.position,
                    glm::degrees(inst.yaw), 0.0f, 0.0f);
                treeHandler.applyToOctree(
                    treeLayer, noop, noop, treeModel,
                    treebiome::trunkMaterial(familyId), Simplifier(0.05f));
                foliageAsset->transforms.push_back(treeModel);
                foliage::FoliageSystem::appendTree(
                    foliageAsset->instances, treeHandler, treeModel,
                    foliageAsset->family, settings.foliage,
                    foliageAsset->seedBase + static_cast<uint32_t>(i), -1,
                    glm::vec3(1.0f));
            }
            const double stampSeconds = std::chrono::duration<double>(
                std::chrono::steady_clock::now() - stampUnitStart).count();
            std::ostringstream log;
            log << "\t[" << name << "] "
                << treebiome::layerName(familyId, generation) << ": "
                << instanceCount << " instances, " << treeHandler.stats.nodes
                << " source nodes, " << treeHandler.stats.foliageClusters
                << " foliage clusters, height "
                << treebiome::worldHeight(familyId, generation) << " m, leaf "
                << treeHandler.params.meshMinSize << " m, stamped in "
                << stampSeconds << " s\n";
            unit.log = log.str();
            return true;
        };

        // Near-first unit order. The unit whose nearest trunk is closest to the
        // view position starts first; the placement, each layer's instance
        // order and the stamp work stay exactly as in the canonical path. The
        // env override disables only the ordering so the next load-time A/B can
        // isolate it.
        const bool viewOrdered =
            settings.prioritizeView &&
            std::getenv("VULKAN_TREE_NO_VIEW_ORDER") == nullptr;
        std::vector<size_t> stampOrder(units.size());
        for (size_t i = 0; i < stampOrder.size(); ++i) stampOrder[i] = i;
        if (viewOrdered) {
            std::vector<float> nearest(units.size(),
                                       std::numeric_limits<float>::max());
            for (size_t i = 0; i < units.size(); ++i) {
                for (const treeimpostor::Spot& spot : units[i].spots) {
                    const glm::vec3 delta =
                        spot.position - settings.preferredCenter;
                    nearest[i] =
                        std::min(nearest[i], glm::dot(delta, delta));
                }
            }
            std::stable_sort(stampOrder.begin(), stampOrder.end(),
                             [&nearest](size_t a, size_t b) {
                                 return nearest[a] < nearest[b];
                             });
            std::ostringstream orderLog;
            for (size_t i = 0; i < stampOrder.size(); ++i) {
                const Unit& unit = units[stampOrder[i]];
                if (i > 0) orderLog << ", ";
                orderLog << treebiome::layerName(
                    static_cast<treebiome::Family>(unit.family),
                    unit.generation);
            }
            std::cout << "[" << name << "] near-first stamp order from ("
                      << settings.preferredCenter.x << ", "
                      << settings.preferredCenter.y << ", "
                      << settings.preferredCenter.z << "): " << orderLog.str()
                      << std::endl;
        }

        const auto stampStart = std::chrono::steady_clock::now();
        std::vector<std::thread> stampWorkers;
        stampWorkers.reserve(units.size());
        if (!viewOrdered && !onUnitComplete) {
            // Historical path: one worker per unit in canonical order, all
            // contending for the stamp slots.
            for (Unit& unit : units) {
                if (!unit.foliage) continue;
                stampWorkers.emplace_back([&stampUnit, &unit, &stampSlots]() {
                    SlotGuard slot(stampSlots);
                    stampUnit(unit);
                });
            }
            for (std::thread& worker : stampWorkers) worker.join();
        } else {
            // Ordered path: at most `stampUnits` workers alive, started in the
            // near-first order, and the coordinator reports every unit as it
            // finishes. Completion is delivered on this thread, so a caller
            // never sees two units published concurrently.
            std::mutex completionMutex;
            std::condition_variable completionCv;
            std::vector<CompletedUnit> completionQueue;
            size_t nextToStart = 0;
            size_t outstanding = 0;
            while (nextToStart < stampOrder.size() || outstanding > 0) {
                while (nextToStart < stampOrder.size() &&
                       outstanding < stampUnits) {
                    Unit& unit = units[stampOrder[nextToStart++]];
                    if (!unit.foliage) continue;
                    stampWorkers.emplace_back(
                        [&stampUnit, &unit, &stampSlots, &completionMutex,
                         &completionCv, &completionQueue]() {
                            bool stamped = false;
                            {
                                SlotGuard slot(stampSlots);
                                stamped = stampUnit(unit);
                            }
                            {
                                std::lock_guard<std::mutex> lock(
                                    completionMutex);
                                completionQueue.push_back(
                                    {unit.index, stamped});
                            }
                            completionCv.notify_one();
                        });
                    ++outstanding;
                }
                if (outstanding == 0) break;
                CompletedUnit done;
                {
                    std::unique_lock<std::mutex> lock(completionMutex);
                    completionCv.wait(lock, [&completionQueue]() {
                        return !completionQueue.empty();
                    });
                    done = completionQueue.front();
                    completionQueue.erase(completionQueue.begin());
                }
                --outstanding;
                if (done.stamped && onUnitComplete) {
                    // A publisher bug must not abort a build whose workers are
                    // still joinable; report it and keep the far units going.
                    try {
                        onUnitComplete(done.index,
                                       assets.impostors[done.index],
                                       units[done.index].foliage);
                    } catch (const std::exception& e) {
                        std::cerr << "[" << name << "] unit publish failed: "
                                  << e.what() << std::endl;
                    } catch (...) {
                        std::cerr << "[" << name
                                  << "] unit publish failed (unknown error)"
                                  << std::endl;
                    }
                }
            }
            for (std::thread& worker : stampWorkers) worker.join();
        }
        const double stampSeconds = std::chrono::duration<double>(
            std::chrono::steady_clock::now() - stampStart).count();
        std::cout << "[load] " << phase << " stamp "
                  << stampSeconds * 1000.0 << " ms" << std::endl;
        for (const Unit& unit : units) std::cout << unit.log;

        const double totalSeconds = std::chrono::duration<double>(
            std::chrono::steady_clock::now() - start).count();
        std::cout << "[" << name << "] placed and stamped in " << totalSeconds
                  << " s (instances " << instanceSeconds << " s, stamp "
                  << stampSeconds << " s)" << std::endl;
        std::cout << "[load] " << phase << " total "
                  << totalSeconds * 1000.0 << " ms" << std::endl;
    } catch (const std::exception& e) {
        std::cerr << "[" << name << "] build failed: " << e.what()
                  << std::endl;
    } catch (...) {
        std::cerr << "[" << name << "] build failed (unknown error)"
                  << std::endl;
    }

    return assets;
}

} // namespace sceneforest
