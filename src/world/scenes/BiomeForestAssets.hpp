#pragma once

#include <array>
#include <cstddef>
#include <memory>

#include "src/world/trees/LayerFoliage.hpp"
#include "src/world/layers/LayerImpostor.hpp"
#include "src/world/trees/TreeBiomeFamily.hpp"

namespace sceneforest {

// One (family, generation) tree layer per entry, in treeLayerId order.
inline constexpr size_t kLayerCount =
    treebiome::kFamilyCount * treebiome::kGenerations;

// CPU assets produced by one biome-forest build. The caller attaches the
// impostors and leaf-card assets to its own Layer objects (GlobalTrees) or
// returns them as SceneContentBuilder bindings (scene builders).
struct Assets {
    std::array<std::shared_ptr<LayerImpostor>, kLayerCount> impostors{};
    std::array<std::shared_ptr<LayerFoliage>, kLayerCount> foliage{};
    size_t instances = 0;
};

} // namespace sceneforest
