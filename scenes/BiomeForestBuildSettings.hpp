#pragma once

#include <cstddef>

#include "../models/tree/foliage/FoliageSettings.hpp"

namespace sceneforest {

// CPU-side inputs for one biome-forest build. The settings are explicit (no
// Settings pointer) so a scene loader can snapshot the live foliage controls
// on the main thread and hand the copy to the content build thread.
struct BuildSettings {
    foliage::FoliageSettings foliage;
    size_t treesPerFamily = 36;
    float treeLeafSize = 0.0f;
    int treeNodeCap = 0;
    int treeClusterCap = 0;
    float treeFoliageSize = 0.0f;
};

} // namespace sceneforest
