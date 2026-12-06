#include "GlobalTrees.hpp"

#include <chrono>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <thread>
#include <utility>

#include "../math/GradientPerlinSurface.hpp"
#include "../math/geometry/BoundingBox.hpp"
#include "../math/geometry/BoundingSphere.hpp"
#include "../space/Octree.hpp"
#include "../types/Settings.hpp"
#include "../utils/TreeBiomeCatalog.hpp"
#include "../utils/TreeBiomeFamily.hpp"
#include "BiomeForestBuilder.hpp"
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

    sceneforest::BuildSettings parameters;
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

void GlobalTrees::run(sceneforest::BuildSettings settings) {
    try {
        constexpr int kMainTileSize = 32;
        constexpr int kMainTerrainHeight = 2048;
        constexpr float kMainMapRadius = 4096.0f;

        // The global trees line up with MainSceneLoader's terrain. Both use
        // the same GradientPerlinSurface parameters and map sphere.
        GradientPerlinSurface heightFunction(
            kMainTerrainHeight, 1.0f / (256.0f * kMainTileSize), -64);
        const BoundingSphere mapVolume(glm::vec3(0.0f), kMainMapRadius);

        std::array<Octree *, kLayerCount> targets{};
        for (size_t i = 0; i < layers_.size(); ++i)
            targets[i] = layers_[i]->octree();

        const sceneforest::Assets assets = sceneforest::build(
            heightFunction, BoundingBox(mapVolume),
            static_cast<float>(kMainTileSize), mapVolume, targets, settings,
            &cancel_, "GlobalTrees", "global trees");
        impostors_ = assets.impostors;
        foliage_ = assets.foliage;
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
