#include "BiomeForestBuildSettings.hpp"

#include <cstdlib>

namespace sceneforest {

BuildSettings makeBuildSettings(const foliage::FoliageSettings& foliage) {
    BuildSettings settings;
    settings.foliage = foliage;
    settings.treesPerFamily = 36;

    if (std::getenv("VULKAN_NO_TREES") != nullptr) {
        settings.treesPerFamily = 0;
    } else if (const char* env = std::getenv("VULKAN_TREES_PER_FAMILY")) {
        const long value = std::atol(env);
        if (value >= 0)
            settings.treesPerFamily = static_cast<size_t>(value);
    }
    if (const char* env = std::getenv("VULKAN_TREE_MIN_SIZE")) {
        const float value = static_cast<float>(std::atof(env));
        if (value > 0.0f) settings.treeLeafSize = value;
    }
    if (const char* env = std::getenv("VULKAN_TREE_NODES")) {
        const long value = std::atol(env);
        if (value > 0) settings.treeNodeCap = static_cast<int>(value);
    }
    if (const char* env = std::getenv("VULKAN_TREE_CLUSTERS")) {
        const long value = std::atol(env);
        if (value > 0) settings.treeClusterCap = static_cast<int>(value);
    }
    if (const char* env = std::getenv("VULKAN_TREE_FOLIAGE_SIZE")) {
        const float value = static_cast<float>(std::atof(env));
        if (value > 0.0f) settings.treeFoliageSize = value;
    }
    return settings;
}

} // namespace sceneforest
