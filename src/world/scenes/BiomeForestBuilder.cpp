#include "src/world/scenes/BiomeForestBuilder.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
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

#include <glm/glm.hpp>

#include "src/core/math/HeightMap.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/core/math/geometry/BoundingSphere.hpp"
#include "src/world/trees/TreeHandler.hpp"
#include "src/world/trees/TreeMaterialStampPlan.hpp"
#include "src/world/trees/TreeParameters.hpp"
#include "src/core/settings/FoliageCardLod.hpp"
#include "src/world/trees/foliage/FoliageSystem.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/world/trees/LayerFoliage.hpp"
#include "src/world/trees/TreeBiomeCatalog.hpp"
#include "src/world/trees/TreeBiomeFamily.hpp"
#include "src/world/trees/TreeImpostor.hpp"
#include "src/world/trees/TreeImpostorFamilyForest.hpp"
#include "src/world/trees/TreeImpostorSpot.hpp"

namespace sceneforest {
namespace {

struct Unit {
    size_t family = 0;
    size_t generation = 0;
    size_t index = 0;
    std::vector<treeimpostor::Spot> spots;
    std::shared_ptr<LayerFoliage> foliage;
    std::shared_ptr<const tree::TreeMaterialStampPlan> materialPlan;
    bool legacyRaw = false;
    int trunkMaterial = -1;
    float worldHeight = 0.0f;
    bool materialFailed = false;
    bool stampFailed = false;
    float foliageWindResponse = 1.0f;
    std::string materialError;
    std::string log;
    // Stamp measurement, filled by the worker that owns the unit. The tree
    // SDF apply and the leaf-card builder are timed separately; their sum is
    // the unit's stamp time.
    double stampSeconds = 0.0;
    double sdfSeconds = 0.0;
    double foliageSeconds = 0.0;
    size_t cards = 0;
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

double ratePerSecond(size_t count, double seconds) {
    return seconds > 1e-9 ? static_cast<double>(count) / seconds : 0.0;
}

// Optional builder-side card LOD (T13). The caller's policy is used when no
// override is set; its default keeps every card. `viewCenter` is the same
// point that drives the near-first unit order (the loader camera for
// Lisbon/Madeira, the map origin for the app-global Main forest), so the
// distance tier and the ordering agree on what "near" means.
void applyCardLodEnv(foliage::FoliageCardLod& lod, const glm::vec3& viewCenter,
                     const char* name) {
    auto parseRanks = [name](const char* envName) -> int {
        const char* env = std::getenv(envName);
        if (env == nullptr || *env == '\0') return 0;
        const long value = std::atol(env);
        if (value < 1 || value > foliage::kCardRankCount) {
            std::cerr << "[" << name << "] " << envName << "=" << env
                      << " ignored (expected 1.." << foliage::kCardRankCount
                      << ")" << std::endl;
            return 0;
        }
        return static_cast<int>(value);
    };

    if (const int ranks = parseRanks("VULKAN_FOLIAGE_CARD_RANKS"); ranks > 0) {
        lod.nearRanks = ranks;
    }

    if (const char* env = std::getenv("VULKAN_FOLIAGE_CARD_LOD")) {
        // "<metres>" or "<metres>:<far ranks>"; the bare distance keeps 4 of
        // the 16 ranks beyond the ring.
        float distance = 0.0f;
        int farRanks = 4;
        const int parsed = std::sscanf(env, "%f:%d", &distance, &farRanks);
        if (parsed >= 1 && std::isfinite(distance) && distance > 0.0f) {
            lod.distance = distance;
            lod.farRanks = std::clamp(farRanks, 1, foliage::kCardRankCount);
        } else {
            std::cerr << "[" << name << "] VULKAN_FOLIAGE_CARD_LOD=" << env
                      << " ignored (expected <metres>[:<ranks>])"
                      << std::endl;
        }
    }

    if (!lod.enabled()) {
        std::cout << "[" << name << "] card LOD: off (all "
                  << foliage::kCardRankCount << " ranks per cluster)"
                  << std::endl;
        return;
    }
    if (lod.distance > 0.0f) {
        std::cout << "[" << name << "] card LOD: " << lod.nearRanks
                  << " ranks within " << lod.distance << " m of ("
                  << viewCenter.x << ", " << viewCenter.y << ", "
                  << viewCenter.z << "), " << lod.farRanks << " ranks beyond"
                  << std::endl;
    } else {
        std::cout << "[" << name << "] card LOD: " << lod.nearRanks
                  << " ranks per cluster (global cap)" << std::endl;
    }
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

    // Card LOD is a build input for this call only. The env overlay is
    // deliberately not written back into `settings.foliage`: LayerFoliage's
    // settingsHash stays the caller's live snapshot, so MyApp reuses the
    // reduced worker-built vector instead of rebuilding full cards.
    foliage::FoliageSettings foliageSettings = settings.foliage;
    applyCardLodEnv(foliageSettings.cardLod, settings.preferredCenter, name);

    try {
        const auto start = std::chrono::steady_clock::now();

        const std::shared_ptr<const BiomeTreeCache::ModelSet> models =
            treeCache->getOrBuild(settings, cancel, name);
        if (!models) {
            std::cerr << "[" << name << "] no baked tree models" << std::endl;
            return assets;
        }

        auto workerLimit = [name](const char* envName, size_t fallback,
                                  bool* usedEnv) {
            if (const char* env = std::getenv(envName)) {
                const long value = std::atol(env);
                if (value >= 1 && value <= static_cast<long>(kLayerCount)) {
                    *usedEnv = true;
                    return static_cast<size_t>(value);
                }
                std::cerr << "[" << name << "] " << envName << "=" << env
                          << " ignored (expected 1.." << kLayerCount << ")"
                          << std::endl;
            }
            return fallback;
        };
        // One worker per (family, generation) unit, capped by the hardware
        // thread count. The units are already the independent work split; the
        // stamp tail is set by the slowest unit, so leaving units queued behind
        // a smaller cap only lengthens the phase. The phase log reports busy
        // time, effective concurrency and the worst unit so the next A/B can
        // show whether the extra slots pay off; VULKAN_TREE_STAMP_UNITS=6
        // restores the historical six-slot cap.
        bool stampUnitsOverridden = false;
        const size_t defaultStampUnits = std::min<size_t>(
            kLayerCount,
            std::max<size_t>(1, std::thread::hardware_concurrency()));
        const size_t stampUnits = workerLimit("VULKAN_TREE_STAMP_UNITS",
                                              defaultStampUnits,
                                              &stampUnitsOverridden);
        std::cout << "[" << name << "] worker budget: stamp " << stampUnits
                  << " units ("
                  << (stampUnitsOverridden ? "VULKAN_TREE_STAMP_UNITS"
                                           : "default: up to one per unit")
                  << ")" << std::endl;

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
                                           settings.forestMask,
                                           settings.vegetation,
                                           settings.fullDensity,
                                           settings.vegetationDensity.get(),
                                           settings.linearFeatures.get(),
                                           settings.ecosystem.get(),
                                           settings.ecologicalSnapshot.get());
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
                unit.materialFailed = true;
                continue;
            }

            // Preflight semantic material availability before creating any
            // runtime assets or writing the target octree. Non-empty bindings
            // are strict: unavailable/invalid identities skip the complete
            // unit (no partial octree and no published unit assets).
            if (!model.materials.empty()) {
                auto plan = std::make_shared<tree::TreeMaterialStampPlan>();
                std::string planError;
                if (!tree::TreeMaterialStampPlan::build(
                        model.materials, *plan, &planError)) {
                    unit.materialFailed = true;
                    unit.materialError = planError;
                    unit.log = "\t[" + std::string(name) + "] " +
                        treebiome::layerName(
                            static_cast<treebiome::Family>(unit.family),
                            unit.generation) +
                        ": semantic material preflight failed: " +
                        planError + "\n";
                    std::cerr << unit.log;
                    continue;
                }
                unit.materialPlan = std::move(plan);
                if (treeCache)
                    treeCache->requestMaterialActivation(*unit.materialPlan);
            } else {
                unit.legacyRaw = true;
                unit.trunkMaterial =
                    model.trunkMaterial >= 0
                        ? model.trunkMaterial
                        : treebiome::trunkMaterial(
                              static_cast<treebiome::Family>(unit.family));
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
            foliageAsset->tint = glm::vec3(1.0f);
            // Hash the caller's snapshot, not `foliageSettings`: the env card
            // LOD overlay is a build override, so MyApp must see its live hash
            // unchanged and reuse the reduced worker-built vector instead of
            // rebuilding full cards on the render thread.
            foliageAsset->settingsHash =
                foliage::hashSettings(settings.foliage);
            foliageAsset->revision =
                model.atlas->revision ^
                static_cast<uint64_t>(unit.generation + 1u);
            assets.foliage[unit.index] = foliageAsset;
            unit.foliage = std::move(foliageAsset);
            unit.worldHeight = model.worldHeight;
            unit.foliageWindResponse = model.foliageWindResponse;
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

            // One local-space card set for this tree model. Every instance
            // below reuses it through its own Transformation; the per-instance
            // seed no longer creates a private copy of the cards.
            const auto stampUnitStart = std::chrono::steady_clock::now();
            const auto foliageStart = std::chrono::steady_clock::now();
            foliageAsset->cards = foliage::FoliageSystem::buildTemplate(
                treeHandler, foliageAsset->family, foliageSettings,
                foliageAsset->seedBase, -1, foliageAsset->tint,
                unit.foliageWindResponse);
            const auto foliageEnd = std::chrono::steady_clock::now();
            unit.foliageSeconds += std::chrono::duration<double>(
                foliageEnd - foliageStart).count();
            const size_t sharedCards =
                foliageAsset->cards ? foliageAsset->cards->size() : 0;

            foliageAsset->transforms.reserve(instanceCount);
            for (size_t i = 0; i < instanceCount; ++i) {
                if (cancelled(cancel)) return false;
                const LayerImpostorInstance& inst = impostor->instances[i];
                const Transformation treeModel(
                    glm::vec3(inst.scale), inst.position,
                    glm::degrees(inst.yaw), 0.0f, 0.0f);
                const auto sdfStart = std::chrono::steady_clock::now();
                if (unit.materialPlan) {
                    std::string stampError;
                    const bool stamped = treeHandler.applyToOctree(
                        treeLayer, noop, noop, treeModel, *unit.materialPlan,
                        Simplifier(0.05f), settings.treeUvScale, &stampError);
                    if (!stamped) {
                        unit.stampFailed = true;
                        unit.materialFailed = true;
                        unit.materialError = stampError;
                        return false;
                    }
                } else if (unit.legacyRaw) {
                    treeHandler.applyToOctree(
                        treeLayer, noop, noop, treeModel,
                        unit.trunkMaterial, Simplifier(0.05f),
                        settings.treeUvScale);
                } else {
                    unit.stampFailed = true;
                    unit.materialFailed = true;
                    unit.materialError =
                        "tree unit has neither semantic plan nor explicit "
                        "legacy raw material policy";
                    return false;
                }
                unit.sdfSeconds += std::chrono::duration<double>(
                    std::chrono::steady_clock::now() - sdfStart).count();
                foliageAsset->transforms.push_back(treeModel);
            }
            const double stampSeconds = std::chrono::duration<double>(
                std::chrono::steady_clock::now() - stampUnitStart).count();
            unit.cards = sharedCards * instanceCount;
            const size_t branchCapsules =
                instanceCount * static_cast<size_t>(
                    std::max(0, treeHandler.stats.segments));
            std::ostringstream log;
            log << "\t[" << name << "] "
                << treebiome::layerName(familyId, generation) << ": "
                << instanceCount << " instances, " << instanceCount
                << " tree unions (" << branchCapsules
                << " branch capsules), " << treeHandler.stats.nodes
                << " source nodes, " << treeHandler.stats.foliageClusters
                << " foliage clusters, " << sharedCards
                << " shared cards x " << instanceCount << " = "
                << unit.cards << " rendered cards, height "
                << (unit.worldHeight > 0.0f
                        ? unit.worldHeight
                        : treebiome::worldHeight(familyId, generation))
                << " m, leaf "
                << treeHandler.params.meshMinSize << " m, stamped in "
                << stampSeconds << " s (sdf " << unit.sdfSeconds
                << " s, foliage " << unit.foliageSeconds << " s, "
                << ratePerSecond(instanceCount, stampSeconds)
                << " inst/s, " << ratePerSecond(branchCapsules, stampSeconds)
                << " capsules/s)\n";
            unit.stampSeconds = stampSeconds;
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
                    // `outstanding < stampUnits` already bounds the live
                    // workers, so this path needs no second slot counter; the
                    // historical all-at-once path keeps the semaphore.
                    stampWorkers.emplace_back(
                        [&stampUnit, &unit, &completionMutex, &completionCv,
                         &completionQueue]() {
                            const bool stamped = stampUnit(unit);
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

        // A unit that failed during semantic stamping must not be published via
        // the final assets snapshot even if earlier instances/units succeeded.
        for (Unit& unit : units) {
            if (unit.stampFailed) {
                const std::size_t index = unit.index;
                if (index < assets.impostors.size())
                    assets.impostors[index].reset();
                if (index < assets.foliage.size())
                    assets.foliage[index].reset();
                unit.foliage.reset();
                if (!unit.materialError.empty()) {
                    unit.log = "\t[" + std::string(name) + "] " +
                        treebiome::layerName(
                            static_cast<treebiome::Family>(unit.family),
                            unit.generation) +
                        ": semantic stamp failed: " + unit.materialError +
                        "\n";
                    std::cerr << unit.log;
                }
            }
        }

        const double stampSeconds = std::chrono::duration<double>(
            std::chrono::steady_clock::now() - stampStart).count();
        // Busy time is the sum of the units' own stamp loops. Effective
        // concurrency below the slot count means the phase ran out of runnable
        // units (the nine-unit tail), not that workers idled. The worst unit is
        // the floor when every unit can start at once.
        double busySeconds = 0.0;
        double worstUnitSeconds = 0.0;
        double sdfSeconds = 0.0;
        double foliageSeconds = 0.0;
        size_t stampedUnits = 0;
        size_t totalCards = 0;
        for (const Unit& unit : units) {
            if (unit.stampSeconds <= 0.0) continue;
            busySeconds += unit.stampSeconds;
            worstUnitSeconds = std::max(worstUnitSeconds, unit.stampSeconds);
            sdfSeconds += unit.sdfSeconds;
            foliageSeconds += unit.foliageSeconds;
            totalCards += unit.cards;
            ++stampedUnits;
        }
        const double effectiveConcurrency =
            stampSeconds > 1e-9 ? busySeconds / stampSeconds : 0.0;
        std::cout << "[load] " << phase << " stamp "
                  << stampSeconds * 1000.0 << " ms (" << stampedUnits
                  << " units, busy " << busySeconds * 1000.0
                  << " ms, effective concurrency " << effectiveConcurrency
                  << " of " << stampUnits << ", worst unit "
                  << worstUnitSeconds * 1000.0 << " ms)" << std::endl;
        for (const Unit& unit : units) std::cout << unit.log;

        const double totalSeconds = std::chrono::duration<double>(
            std::chrono::steady_clock::now() - start).count();
        std::cout << "[" << name << "] placed and stamped in " << totalSeconds
                  << " s (instances " << instanceSeconds << " s, stamp "
                  << stampSeconds << " s, cards " << totalCards
                  << ", sdf " << sdfSeconds << " s (busy), foliage "
                  << foliageSeconds << " s (busy))"
                  << std::endl;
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

// ── Late-binding scene forest ───────────────────────────────────────────────
// A scene loader (Lisbon/Madeira) starts one of these instead of calling
// build() on the content thread, so loadScene() can return once the terrain is
// stamped. The near-first unit order and the completion callback are the same
// ones GlobalTrees uses; the difference is only who owns the finished units
// (the scene's late-binding drain instead of a per-unit Layer attach here,
// because a loader has no Layer access).

SceneForestBuild::SceneForestBuild(Request request)
    : request_(std::move(request)),
      targets_(request_.targets),
      logName_(request_.logName ? request_.logName : "BiomeForest") {}

SceneForestBuild::~SceneForestBuild() { stop(); }

std::shared_ptr<SceneForestBuild> SceneForestBuild::launch(Request request) {
    const char* name = request.logName ? request.logName : "BiomeForest";
    if (request.heightFunction == nullptr) {
        std::cerr << "[" << name
                  << "] scene forest build has no height function" << std::endl;
        return nullptr;
    }
    // reset() is unsynchronized against the renderer's shared tree walk, so the
    // reset happens here, on the content thread, while the scene still counts
    // as loading. The worker gets rootSize == 0 and never resets again. The
    // disabled cases skip it exactly like build() does (no forest, no reset).
    const bool willBuild = request.settings.treesPerFamily != 0 &&
                           request.treeCache != nullptr;
    if (request.rootSize > 0.0f && willBuild) {
        for (Octree* tree : request.targets) {
            if (tree == nullptr) continue;
            tree->setMin(request.rootMin);
            tree->setLength(request.rootSize);
            tree->reset();
        }
    }
    auto build = std::shared_ptr<SceneForestBuild>(
        new SceneForestBuild(std::move(request)));
    build->start();
    return build;
}

void SceneForestBuild::start() {
    startedAt_ = std::chrono::steady_clock::now();
    worker_ = std::thread([this]() { run(); });
    std::cout << "[" << logName_
              << "] scene forest build started off the content thread ("
              << treebiome::layerName(treebiome::Family::Cork, 0)
              << ".." << treebiome::layerName(treebiome::Family::Pine,
                                                treebiome::kGenerations - 1)
              << "); the scene drain attaches units as they finish"
              << std::endl;
}

void SceneForestBuild::run() {
    Assets built;
    size_t instances = 0;
    try {
        built = build(*request_.heightFunction, request_.heightBounds,
                      request_.heightStep, request_.mapVolume, targets_,
                      request_.treeCache, request_.settings, &cancel_,
                      logName_, request_.phaseName, glm::vec3(0.0f), 0.0f,
                      [this](size_t index,
                             std::shared_ptr<LayerImpostor> impostor,
                             std::shared_ptr<LayerFoliage> foliage) {
                          const double elapsedMs =
                              std::chrono::duration<double, std::milli>(
                                  std::chrono::steady_clock::now() -
                                  startedAt_).count();
                          {
                              std::lock_guard<std::mutex> lock(mutex_);
                              completed_.push_back({index,
                                                    std::move(impostor),
                                                    std::move(foliage)});
                          }
                          cv_.notify_all();
                          std::cout << "[" << logName_ << "] "
                                    << treebiome::layerName(
                                           static_cast<treebiome::Family>(
                                               index /
                                               treebiome::kGenerations),
                                           index % treebiome::kGenerations)
                                    << " completed at " << elapsedMs << " ms"
                                    << std::endl;
                      });
    } catch (const std::exception& e) {
        std::cerr << "[" << logName_ << "] scene forest build failed: "
                  << e.what() << std::endl;
    } catch (...) {
        std::cerr << "[" << logName_
                  << "] scene forest build failed (unknown error)" << std::endl;
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        instances = built.instances;
        assets_ = std::move(built);
        finished_ = true;
    }

    cv_.notify_all();
    const double elapsedMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - startedAt_).count();
    std::cout << "[" << logName_ << "] scene forest build "
              << (cancel_.load(std::memory_order_acquire) ? "cancelled"
                                                          : "finished")
              << " at " << elapsedMs << " ms (" << instances
              << " instances)" << std::endl;
}

bool SceneForestBuild::complete() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return finished_;
}

void SceneForestBuild::waitForUnit() {
    std::unique_lock<std::mutex> lock(mutex_);
    cv_.wait(lock, [this]() { return !completed_.empty() || finished_; });
}

std::vector<SceneForestBuild::CompletedUnit>
SceneForestBuild::takeCompleted() {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<CompletedUnit> out;
    out.swap(completed_);
    return out;
}

void SceneForestBuild::joinWorker() {
    std::lock_guard<std::mutex> lock(joinMutex_);
    if (worker_.joinable()) worker_.join();
}

Assets SceneForestBuild::finish() {
    joinWorker();
    std::lock_guard<std::mutex> lock(mutex_);
    return assets_;
}

void SceneForestBuild::stop() {
    cancel_.store(true, std::memory_order_release);
    joinWorker();
}

} // namespace sceneforest
