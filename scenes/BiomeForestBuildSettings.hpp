#pragma once

#include <cstddef>

#include <glm/glm.hpp>

#include "../models/tree/foliage/FoliageSettings.hpp"

class ForestMask;
class MaterialVegetationContext;

namespace sceneforest {

// CPU-side inputs for one biome-forest build. The settings are explicit (no
// Settings pointer) so a scene loader can snapshot the live foliage controls
// on the main thread and hand the copy to the content build thread.
struct BuildSettings {
    foliage::FoliageSettings foliage;
    size_t treesPerFamily = 36;
    // Use the uniform 32 m candidate lattice even without an OSM mask. The
    // app-global Main/Open World forest sets this so its density is one
    // candidate per eligible 32 m cell rather than a few procedurally
    // selected groves; masked scene forests already use the lattice.
    bool fullDensity = false;
    float treeLeafSize = 0.0f;
    int treeNodeCap = 0;
    int treeClusterCap = 0;
    float treeFoliageSize = 0.0f;
    // Near-first unit ordering. When `prioritizeView` is set, the build starts
    // the family/generation unit whose nearest placement is closest to
    // `preferredCenter` first, so the layers a loader camera actually keeps
    // finish (and can be published) before the families it culls. The default
    // is off and `preferredCenter` stays at the origin; the ordering never
    // changes placements, per-layer instance order or stamp work.
    glm::vec3 preferredCenter{0.0f};
    bool prioritizeView = false;
    // Optional OpenStreetMap woodland mask. When set, groves are placed inside
    // the mapped areas instead of on the procedural biome bands (see
    // findBiomeForests). The pointer must outlive the build() call.
    const ForestMask* forestMask = nullptr;
    // Optional material-driven vegetation context. When set, tree density,
    // spacing, clustering, clearings, species mix and scale come from the
    // strongest tree-bearing Material Group's rules/configuration instead of
    // the legacy material table.
    const MaterialVegetationContext* vegetation = nullptr;
};

// Applies the shared VULKAN_NO_TREES / VULKAN_TREES_PER_FAMILY / VULKAN_TREE_*
// overrides. All forest callers use this so the cached tree models and the
// per-scene placements see the same canonical settings. The view-ordering
// fields are left at their defaults; a loader opts in after this call.
BuildSettings makeBuildSettings(const foliage::FoliageSettings& foliage);

} // namespace sceneforest
