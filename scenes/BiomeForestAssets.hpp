#pragma once

#include <array>
#include <cstddef>
#include <memory>

#include "../utils/LayerFoliage.hpp"
#include "../utils/LayerImpostor.hpp"
#include "../utils/TreeBiomeFamily.hpp"

namespace sceneforest {

// One (family, generation) tree layer per entry, in treeLayerId order.
inline constexpr size_t kLayerCount =
    treebiome::kFamilyCount * treebiome::kGenerations;

// CPU assets produced by one biome-forest build. The caller attaches the
// impostors and leaf-card assets to its own Layer objects (GlobalTrees) or
// returns them as SceneLoaderCallback bindings (scene loaders).
struct Assets {
    std::array<std::shared_ptr<LayerImpostor>, kLayerCount> impostors{};
    std::array<std::shared_ptr<LayerFoliage>, kLayerCount> foliage{};
    size_t instances = 0;
};

} // namespace sceneforest
