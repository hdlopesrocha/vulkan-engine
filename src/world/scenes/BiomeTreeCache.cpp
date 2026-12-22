#include "src/world/scenes/BiomeTreeCache.hpp"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <semaphore>
#include <thread>
#include <vector>

#include "src/world/trees/TreeGenerationConfig.hpp"
#include "src/world/trees/TreeHandler.hpp"
#include "src/world/trees/TreeParameters.hpp"
#include "src/world/trees/foliage/FoliageTreeFamily.hpp"
#include "src/world/trees/species/TreeSpeciesPresets.hpp"
#include "src/world/trees/TreeBiomeCatalog.hpp"
#include "src/world/trees/TreeBiomeFamily.hpp"
#include "src/world/trees/TreeImpostor.hpp"
#include "src/world/trees/document/TreeDocument.hpp"
#include "src/world/trees/document/TreeDocumentLibrary.hpp"

namespace sceneforest {
namespace {

bool cancelled(const std::atomic<bool>* cancel) {
    return cancel != nullptr && cancel->load(std::memory_order_acquire);
}

void mix64(std::uint64_t& hash, std::uint64_t value) {
    hash ^= value;
    hash *= 1099511628211ull;
}

void mixFloat(std::uint64_t& hash, float value) {
    mix64(hash, static_cast<std::uint64_t>(std::bit_cast<std::uint32_t>(value)));
}

std::uint64_t authoredModelKey(const TreeDocument& document,
                               treebiome::Family family,
                               const BuildSettings& settings) {
    std::uint64_t key = 1469598103934665603ull;
    for (unsigned char c : document.treeType) {
        key ^= c;
        key *= 1099511628211ull;
    }
    mix64(key, static_cast<std::uint64_t>(document.nodes.size()));
    mix64(key, static_cast<std::uint64_t>(document.clusters.size()));
    mix64(key, static_cast<std::uint64_t>(document.parameters.seed));
    mix64(key, static_cast<std::uint64_t>(family));
    mixFloat(key, settings.foliage.tint.x);
    mixFloat(key, settings.foliage.tint.y);
    mixFloat(key, settings.foliage.tint.z);
    return key;
}

std::uint64_t modelKeyFor(const tree::TreeParameters& params,
                          treebiome::Family family,
                          const BuildSettings& settings) {
    std::uint64_t key = tree::treeGenerationConfig(params).hash;
    mix64(key, static_cast<std::uint64_t>(family));
    mixFloat(key, settings.foliage.tint.x);
    mixFloat(key, settings.foliage.tint.y);
    mixFloat(key, settings.foliage.tint.z);
    return key;
}

tree::TreeParameters parametersForUnit(const BuildSettings& settings,
                                       treebiome::Family family,
                                       size_t generation) {
    tree::TreeParameters p;
    if (settings.useSpeciesProfiles) {
        const size_t f = std::min(static_cast<size_t>(family),
                                  settings.familySpecies.size() - 1);
        const size_t g = std::min(generation,
                                  settings.familyAges[f].size() - 1);
        const int seed = 7100 + static_cast<int>(f) * 1000 +
                         static_cast<int>(g) * 37;
        p = tree::treeSpeciesParameters(settings.familySpecies[f],
                                        settings.familyAges[f][g], seed);
        // Forest generation LOD for the species path: keep silhouettes while
        // bounding per-model node/cluster memory like the legacy LOD.
        p.generationLod = tree::TreeGenerationLod::Medium;
        p.meshMinSize = treebiome::forestMeshMinSize(family, generation);
        p.maxNodes = std::min(p.maxNodes, 220);
        p.foliage.maxClusters = std::min(p.foliage.maxClusters, 180);
    } else {
        p = treebiome::parameters(family, generation);
    }
    if (settings.treeLeafSize > 0.0f) p.meshMinSize = settings.treeLeafSize;
    if (settings.treeNodeCap > 0) p.maxNodes = settings.treeNodeCap;
    if (settings.treeClusterCap > 0)
        p.foliage.maxClusters = settings.treeClusterCap;
    if (settings.treeFoliageSize > 0.0f)
        p.foliage.size = settings.treeFoliageSize;
    return p;
}

} // namespace

std::shared_ptr<const BiomeTreeCache::ModelSet> BiomeTreeCache::getOrBuild(
    const BuildSettings& settings, std::atomic<bool>* cancel,
    const char* logName) {
    const std::uint64_t key = modelSetKey(settings);
    for (;;) {
        std::unique_lock<std::mutex> lock(mutex_);
        if (models_ && hasModelsKey_ && modelsKey_ == key) return models_;
        if (building_) {
            cv_.wait(lock, [this]() { return !building_; });
            continue;
        }
        building_ = true;
        lock.unlock();
        std::shared_ptr<const ModelSet> built = build(settings, cancel, logName);
        lock.lock();
        if (built) {
            models_ = built;
            modelsKey_ = key;
            hasModelsKey_ = true;
        }
        building_ = false;
        cv_.notify_all();
        return built;
    }
}

std::uint64_t BiomeTreeCache::modelSetKey(const BuildSettings& settings) const {
    std::uint64_t key = 1469598103934665603ull;
    mix64(key, settings.useSpeciesProfiles ? 1ull : 0ull);
    for (tree::TreeSpeciesId id : settings.familySpecies)
        mix64(key, static_cast<std::uint64_t>(id));
    for (const auto& ages : settings.familyAges)
        for (tree::TreeAgeStage stage : ages)
            mix64(key, static_cast<std::uint64_t>(stage));
    mixFloat(key, settings.treeLeafSize);
    mix64(key, static_cast<std::uint64_t>(
        static_cast<std::uint32_t>(settings.treeNodeCap)));
    mix64(key, static_cast<std::uint64_t>(
        static_cast<std::uint32_t>(settings.treeClusterCap)));
    mixFloat(key, settings.treeFoliageSize);
    mixFloat(key, settings.foliage.tint.x);
    mixFloat(key, settings.foliage.tint.y);
    mixFloat(key, settings.foliage.tint.z);
    return key;
}

std::shared_ptr<const BiomeTreeModel> BiomeTreeCache::getOrBuildModel(
    const tree::TreeParameters& params, float worldHeight,
    treebiome::Family family, const BuildSettings& settings,
    std::atomic<bool>* cancel, const char* logName) {
    const char* name = logName ? logName : "BiomeTreeCache";
    const std::uint64_t key = modelKeyFor(params, family, settings);
    for (;;) {
        std::unique_lock<std::mutex> lock(mutex_);
        if (const auto it = modelCache_.find(key); it != modelCache_.end()) {
            return it->second;
        }
        if (buildingModels_.count(key) != 0u) {
            cv_.wait(lock, [this, key]() {
                return modelCache_.count(key) != 0u ||
                       buildingModels_.count(key) == 0u;
            });
            continue;
        }
        buildingModels_.insert(key);
        lock.unlock();

        std::shared_ptr<BiomeTreeModel> built;
        try {
            auto treeHandler = std::make_shared<tree::TreeHandler>();
            treeHandler->params = params;
            treeHandler->generate();
            if (!cancelled(cancel)) {
                const std::uint32_t seedBase =
                    static_cast<std::uint32_t>(params.seed) * 2654435761u;
                auto atlas = treeimpostor::bakeAtlas(
                    *treeHandler, seedBase,
                    treebiome::trunkBarkColor(family),
                    settings.foliage.tint *
                        foliage::defaultFamilyTint(
                            static_cast<foliage::TreeFamily>(family)),
                    family);
                if (atlas) {
                    built = std::make_shared<BiomeTreeModel>();
                    built->tree = std::move(treeHandler);
                    built->atlas = std::move(atlas);
                    built->seedBase = seedBase;
                    built->worldHeight = worldHeight;
                }
            }
        } catch (const std::exception& e) {
            std::cerr << "[" << name << "] model build failed: " << e.what()
                      << std::endl;
        } catch (...) {
            std::cerr << "[" << name << "] model build failed (unknown error)"
                      << std::endl;
        }

        lock.lock();
        if (built) modelCache_[key] = built;
        buildingModels_.erase(key);
        cv_.notify_all();
        return built;
    }
}

std::shared_ptr<const BiomeTreeModel> BiomeTreeCache::getOrBuildAuthoredModel(
    const TreeDocument& document, treebiome::Family family,
    const BuildSettings& settings, std::atomic<bool>* cancel,
    const char* logName) {
    const char* name = logName ? logName : "BiomeTreeCache";
    const std::uint64_t key = authoredModelKey(document, family, settings);
    for (;;) {
        std::unique_lock<std::mutex> lock(mutex_);
        if (const auto it = modelCache_.find(key); it != modelCache_.end()) {
            return it->second;
        }
        if (buildingModels_.count(key) != 0u) {
            cv_.wait(lock, [this, key]() {
                return modelCache_.count(key) != 0u ||
                       buildingModels_.count(key) == 0u;
            });
            continue;
        }
        buildingModels_.insert(key);
        lock.unlock();

        std::shared_ptr<BiomeTreeModel> built;
        try {
            auto treeHandler = std::make_shared<tree::TreeHandler>();
            document.applyToHandler(*treeHandler);
            if (!cancelled(cancel)) {
                const std::uint32_t seedBase = document.impostorSeed != 0u
                    ? document.impostorSeed
                    : static_cast<std::uint32_t>(std::max(1, treeHandler->params.seed)) * 2654435761u;
                auto atlas = treeimpostor::bakeAtlas(
                    *treeHandler, seedBase,
                    treebiome::trunkBarkColor(family),
                    settings.foliage.tint *
                        foliage::defaultFamilyTint(
                            static_cast<foliage::TreeFamily>(family)),
                    family);
                if (atlas) {
                    built = std::make_shared<BiomeTreeModel>();
                    built->tree = std::move(treeHandler);
                    built->atlas = std::move(atlas);
                    built->seedBase = seedBase;
                    built->worldHeight = document.worldHeight;
                    built->trunkMaterial = document.trunkMaterial;
                }
            }
        } catch (const std::exception& e) {
            std::cerr << "[" << name << "] authored model build failed: "
                      << e.what() << std::endl;
        } catch (...) {
            std::cerr << "[" << name << "] authored model build failed (unknown error)"
                      << std::endl;
        }

        lock.lock();
        if (built) modelCache_[key] = built;
        buildingModels_.erase(key);
        cv_.notify_all();
        return built;
    }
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
              << buildUnits << " units" << (settings.useSpeciesProfiles
                                                ? ", species profiles" : "")
              << ")" << std::endl;

    // Authored `.vktree` assets are authoritative for the nine canonical
    // biome units. Their skeleton/cluster snapshots are loaded directly; the
    // generator only runs as a fallback when an asset is absent, a species
    // override is active, or explicit tree overrides request a new bake.
    TreeDocumentLibrary authoredLibrary;
    std::string authoredError;
    const bool hasAuthoredTrees =
        !settings.useSpeciesProfiles &&
        authoredLibrary.loadBuiltins(&authoredError);
    if (hasAuthoredTrees) {
        std::cout << "[" << name << "] authored trees: "
                  << authoredLibrary.documents().size()
                  << " .vktree asset(s)" << std::endl;
    } else if (!settings.useSpeciesProfiles && !authoredError.empty()) {
        std::cout << "[" << name << "] authored tree library unavailable ("
                  << authoredError << "); using generator fallback"
                  << std::endl;
    }
    const bool explicitTreeOverrides =
        settings.treeLeafSize > 0.0f || settings.treeNodeCap > 0 ||
        settings.treeClusterCap > 0 || settings.treeFoliageSize > 0.0f;

    std::vector<std::thread> workers;
    workers.reserve(kLayerCount);
    for (size_t family = 0; family < treebiome::kFamilyCount; ++family) {
        for (size_t generation = 0; generation < treebiome::kGenerations;
             ++generation) {
            const size_t index = family * treebiome::kGenerations + generation;
            workers.emplace_back([this, &models, &settings, &slots, cancel,
                                  &authoredLibrary, hasAuthoredTrees,
                                  explicitTreeOverrides, index, family,
                                  generation, name]() {
                SlotGuard slot(slots);
                if (cancelled(cancel)) return;
                const auto familyId =
                    static_cast<treebiome::Family>(family);
                const auto unitStart = std::chrono::steady_clock::now();
                const TreeDocument* authored = nullptr;
                if (hasAuthoredTrees && !explicitTreeOverrides) {
                    authored = authoredLibrary.findByType(
                        treebiome::treeTypeName(familyId, generation));
                }
                std::shared_ptr<const BiomeTreeModel> model;
                if (authored) {
                    model = getOrBuildAuthoredModel(
                        *authored, familyId, settings, cancel, name);
                } else {
                    const tree::TreeParameters params =
                        parametersForUnit(settings, familyId, generation);
                    model = getOrBuildModel(
                        params, treebiome::worldHeight(familyId, generation),
                        familyId, settings, cancel, name);
                }
                if (!model || cancelled(cancel)) return;

                (*models)[index] = *model;
                const double seconds = std::chrono::duration<double>(
                    std::chrono::steady_clock::now() - unitStart).count();
                std::cout << "\t[" << name << "] "
                          << treebiome::layerName(familyId, generation)
                          << ": " << model->tree->stats.nodes
                          << " nodes, " << model->tree->stats.foliageClusters
                          << " clusters, "
                          << (authored ? "authored .vktree" : "generated")
                          << ", model+atlas " << seconds << " s"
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
