#pragma once

#include <array>
#include <cstddef>
#include <memory>

#include <glm/glm.hpp>

#include "src/core/settings/FoliageSettings.hpp"
#include "src/world/trees/species/TreeAgeStage.hpp"
#include "src/world/trees/species/TreeSpeciesId.hpp"

class ForestMask;
class MaterialVegetationContext;
class VegetationDensityField;
class LinearFeatureNetwork;
class EcosystemField;
class EcologicalRenderSnapshot;

namespace sceneforest {

// CPU-side inputs for one biome-forest build. The settings are explicit (no
// Settings pointer) so a scene loader can snapshot the live foliage controls
// on the main thread and hand the copy to the content build thread.
struct BuildSettings {
    foliage::FoliageSettings foliage;
    size_t treesPerFamily = 36;
    // Use the uniform 32 m candidate lattice even without an OSM mask. The
    // Main global forest and the Open World scene-local forest set this so
    // their density is one candidate per eligible 32 m cell rather than a few
    // procedurally selected groves; masked scene forests already use the
    // lattice.
    bool fullDensity = false;
    float treeLeafSize = 0.0f;
    int treeNodeCap = 0;
    int treeClusterCap = 0;
    float treeFoliageSize = 0.0f;
    // Per-vertex triplanar UV scale stamped onto tree SDF nodes. Default 1.0
    // follows the real-world convention of one texture cycle per metre
    // (OpenWorldTerrainConfig::kTextureUvScale); Main's app-global forest
    // explicitly overrides it to 0.01 to keep its historical 100 m cycle.
    glm::vec2 treeUvScale{1.0f, 1.0f};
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
    // Optional Phase 3 environmental vegetation density field. Shared by value
    // so background scene-forest workers keep it alive independently of the
    // loader. Null preserves the original material/heightmap placement.
    std::shared_ptr<const VegetationDensityField> vegetationDensity;
    // Optional Phase 4 road/path clearance modifier. Shared by value for
    // background workers.
    std::shared_ptr<const LinearFeatureNetwork> linearFeatures;
    // Optional Phase 10 ecosystem modifier and structural guidance. Shared by
    // value for background workers; null preserves exact legacy placement.
    std::shared_ptr<const EcosystemField> ecosystem;
    // Optional Phase 14 persistent ecological renderer snapshot. When valid,
    // tree placement consumes stable organism/cohort render instances without
    // owning the simulation; null preserves prior Phase 1--10 behavior.
    std::shared_ptr<const EcologicalRenderSnapshot> ecologicalSnapshot;

    // Optional species-profile selection for the three biome family layers.
    // Disabled by default so the existing hand-tuned nine-layer forest stays
    // bit-for-bit compatible. When enabled, the three generational models of
    // each family are generated from these species profiles at the listed
    // age stages (instead of treebiome::parameters' legacy switch).
    bool useSpeciesProfiles = false;
    std::array<tree::TreeSpeciesId, 3> familySpecies{
        tree::TreeSpeciesId::CorkOak,
        tree::TreeSpeciesId::GenericBroadleaf,
        tree::TreeSpeciesId::MaritimePine};
    std::array<std::array<tree::TreeAgeStage, 3>, 3> familyAges{{
        {tree::TreeAgeStage::Young, tree::TreeAgeStage::Mature,
         tree::TreeAgeStage::Old},
        {tree::TreeAgeStage::Young, tree::TreeAgeStage::Mature,
         tree::TreeAgeStage::Old},
        {tree::TreeAgeStage::Young, tree::TreeAgeStage::Mature,
         tree::TreeAgeStage::Old},
    }};
};

// Applies the shared VULKAN_NO_TREES / VULKAN_TREES_PER_FAMILY / VULKAN_TREE_*
// overrides. All forest callers use this so the cached tree models and the
// per-scene placements see the same canonical settings. The view-ordering
// fields are left at their defaults; a loader opts in after this call.
BuildSettings makeBuildSettings(const foliage::FoliageSettings& foliage);

// Host-memory guard for an authored default tree budget. A 39,300-tree forest
// needs roughly 20 GiB of CPU RSS (docs/handbook/chapters/world/21-vegetation-trees-foliage.tex), so a fixed
// high default can exhaust a workstation before the scene appears. This caps
// `requested` to a conservative fraction of the host's total/available RAM and
// to the largest fully rendered density measured by the forest scaling run
// (15,000 instances). The caller must invoke it only for authored defaults;
// an explicit VULKAN_TREES_PER_FAMILY override bypasses the guard so the
// density benchmark and diagnostics can still request a documented level.
//
// The budget can be tuned or disabled for memory measurements:
//   VULKAN_TREE_MEMORY_BUDGET_MB=<MiB>
//   VULKAN_TREE_MEMORY_GUARD=0
size_t memorySafeTreesPerFamily(size_t requested);

} // namespace sceneforest
