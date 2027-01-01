#include "src/world/scenes/GlobalTrees.hpp"

#include <chrono>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <thread>
#include <utility>

#include "src/core/math/GradientPerlinSurface.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/core/math/geometry/BoundingSphere.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/core/settings/Settings.hpp"
#include "src/world/trees/LayerFoliage.hpp"
#include "src/world/trees/TreeBiomeCatalog.hpp"
#include "src/world/trees/TreeBiomeFamily.hpp"
#include "src/world/scenes/BiomeForestBuilder.hpp"
#include "src/world/scenes/BiomeTreeCache.hpp"
#include "src/world/scenes/Scene.hpp"

GlobalTrees::GlobalTrees(
    std::shared_ptr<sceneforest::BiomeTreeCache> treeCache,
    MemoryBudgetController* memoryBudget)
    : treeCache_(std::move(treeCache)) {
    if (!treeCache_) treeCache_ = std::make_shared<sceneforest::BiomeTreeCache>();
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
                BoundingCube(glm::vec3(0.0f), 30.0f), 512.0f, memoryBudget);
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

    sceneforest::BuildSettings parameters =
        sceneforest::makeBuildSettings(settings.foliage);
    // Main keeps the historical 100 m texture cycle for the app-global forest;
    // other scenes use the real-world 1 m cycle default.
    parameters.treeUvScale = glm::vec2(0.01f);
    // The app-global forest has no loader camera: it is built once for Main
    // before/independently of the tab's content and only Main (and Open World,
    // which uses the same map) adopts it. Order the units from the map origin,
    // the default Main view's framing point (HeightmapIslandTerrain's camera sits
    // 512 m from it, 2048 m up), so the families inside the default view stamp
    // and publish before the ones it culls.
    parameters.prioritizeView = true;
    parameters.preferredCenter = glm::vec3(0.0f);
    parameters.vegetation = vegetationContext_;
    // Main uses the same one-candidate-per-32 m-cell density as the mapped
    // scene forests. The app-global map has no OSM mask, so the
    // material/forest-potential gates select the lattice cells. Keep the
    // environment override authoritative. The authored cap is additionally
    // clamped by the host-memory guard so a 5,000/family request cannot
    // exhaust a workstation that is already running the editor + GPU driver;
    // see memorySafeTreesPerFamily(). Open World builds its own scene-local
    // forest from the OpenWorldSurface heightmap instead.
    parameters.fullDensity = true;
    if (std::getenv("VULKAN_TREES_PER_FAMILY") == nullptr &&
        std::getenv("VULKAN_NO_TREES") == nullptr) {
        parameters.treesPerFamily =
            sceneforest::memorySafeTreesPerFamily(5000);
    }
    // Progressive publish is the T3 default; the override restores the single
    // post-completion attach for captures that compare partial-frame timing.
    const bool progressive =
        std::getenv("VULKAN_TREE_NO_PROGRESSIVE_PUBLISH") == nullptr;

    startedAt_ = std::chrono::steady_clock::now();
    running_.store(true, std::memory_order_release);
    thread_ = std::thread([this, parameters, progressive]() {
        run(parameters, progressive);
    });
    std::cout << "[GlobalTrees] build started ("
              << parameters.treesPerFamily << " trees/family, near-first, "
              << (progressive ? "progressive publish" : "all-at-once publish")
              << ")" << std::endl;
}

void GlobalTrees::run(sceneforest::BuildSettings settings, bool progressive) {
    try {
        constexpr int kMainTileSize = 16;
        constexpr int kMainTerrainHeight = 2048;
        constexpr float kMainMapRadius = 4096.0f;

        // The global trees line up with HeightmapIslandTerrain's terrain. Both use
        // the same GradientPerlinSurface parameters and map sphere (the Main
        // terrain stamps 16 m heightmap leaves).
        GradientPerlinSurface heightFunction(
            kMainTerrainHeight, 1.0f / (256.0f * kMainTileSize), -64);
        const BoundingSphere mapVolume(glm::vec3(0.0f), kMainMapRadius);

        std::array<Octree *, kLayerCount> targets{};
        for (size_t i = 0; i < layers_.size(); ++i)
            targets[i] = layers_[i]->octree();

        const sceneforest::Assets assets = sceneforest::build(
            heightFunction, BoundingBox(mapVolume),
            static_cast<float>(kMainTileSize), mapVolume, targets, treeCache_,
            settings, &cancel_, "GlobalTrees", "global trees", glm::vec3(0.0f),
            0.0f,
            progressive
                ? sceneforest::UnitCompleteCallback(
                      [this](size_t index,
                             std::shared_ptr<LayerImpostor> impostor,
                             std::shared_ptr<LayerFoliage> foliage) {
                          publishUnit(index, std::move(impostor),
                                      std::move(foliage));
                      })
                : sceneforest::UnitCompleteCallback{});
        {
            std::lock_guard<std::mutex> lock(publishMutex_);
            // Same final snapshot as the all-at-once path. A unit cancelled
            // before its callback ran is still attached here.
            impostors_ = assets.impostors;
            foliage_ = assets.foliage;
        }
    } catch (const std::exception &e) {
        std::cerr << "[GlobalTrees] build failed: " << e.what() << std::endl;
    } catch (...) {
        std::cerr << "[GlobalTrees] build failed (unknown error)" << std::endl;
    }

    running_.store(false, std::memory_order_release);
    complete_.store(true, std::memory_order_release);
}

void GlobalTrees::publishUnit(size_t index,
                              std::shared_ptr<LayerImpostor> impostor,
                              std::shared_ptr<LayerFoliage> foliage) {
    if (index >= layers_.size() || !layers_[index]) return;
    {
        std::lock_guard<std::mutex> lock(publishMutex_);
        impostors_[index] = impostor;
        foliage_[index] = foliage;
        layers_[index]->setFoliage(foliage);
        if (impostor) {
            layers_[index]->setImpostor(impostor);
            // Same gate state publish() sets: the impostor carries the far
            // view, the real root keeps rendering near the camera.
            layers_[index]->setEnabled(true);
        }
    }
    if (!impostor) return;
    const double publishMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - startedAt_).count();
    std::cout << "[GlobalTrees] "
              << treebiome::layerName(
                     static_cast<treebiome::Family>(index /
                                                    treebiome::kGenerations),
                     index % treebiome::kGenerations)
              << " published at " << publishMs << " ms after build start"
              << std::endl;
}

bool GlobalTrees::publish() {
    if (!complete_.load(std::memory_order_acquire) ||
        published_.exchange(true, std::memory_order_acq_rel)) {
        return false;
    }
    {
        // Idempotent re-attach: units already published by the build callback
        // keep the same assets, so the per-frame asset sync sees no new
        // revision. A unit without an asset keeps its layer hidden.
        std::lock_guard<std::mutex> lock(publishMutex_);
        for (size_t i = 0; i < layers_.size(); ++i) {
            layers_[i]->setImpostor(impostors_[i]);
            layers_[i]->setFoliage(foliage_[i]);
            // Render + Impostor both on: the default near/far hand-off.
            if (impostors_[i]) layers_[i]->setEnabled(true);
        }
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
