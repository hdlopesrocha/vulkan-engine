#pragma once

#include <algorithm>
#include <cstddef>

#include <glm/glm.hpp>

#include "src/world/trees/CrownShape.hpp"
#include "src/world/trees/FoliageBump.hpp"
#include "src/world/trees/FoliageShape.hpp"
#include "src/world/trees/TaperFunction.hpp"
#include "src/world/trees/TreeParameters.hpp"
#include "src/world/trees/TreePresets.hpp"
#include "src/world/trees/species/TreeSpeciesPresets.hpp"
#include "src/geometry/materials/SceneMaterialTable.hpp"
#include "src/world/trees/TreeBiomeFamily.hpp"
#include "src/world/trees/TreeBiomePlacementProfile.hpp"

// Scene-level tree biome catalogue: three families (cork oak, eucalyptus,
// pine), each with three generations. Every (family, generation) pair owns one
// hidden scene layer and one baked impostor atlas, so all nine tree assets can
// be toggled and baked independently while sharing the same placement code.
//
// The catalogue is deliberately Vulkan-free: HeightmapIslandTerrain uses it to stamp
// geometry, LocalScene uses the layer names, and the headless tree tests use
// the placement profiles and world heights. The family type and its names live
// in TreeBiomeFamily.hpp; the profile type lives in
// TreeBiomePlacementProfile.hpp.
namespace treebiome {

inline PlacementProfile placementProfile(Family family) {
    PlacementProfile profile;
    switch (family) {
        case Family::Cork:
            profile.materials = {{3, 22, -1}}; // Grass_001, Ground_Grass_001
            profile.noiseOffset = glm::vec2(3.1f, -8.7f);
            profile.materialBias[0] = 0.10f;
            profile.materialBias[1] = 0.08f;
            break;
        case Family::Eucalyptus:
            profile.materials = {{2, 1, -1}}; // Dead_leaves_001, Ground_Dirt_007
            profile.noiseOffset = glm::vec2(-17.4f, 21.3f);
            profile.materialBias[0] = 0.06f;
            profile.materialBias[1] = 0.04f;
            break;
        case Family::Pine:
            profile.materials = {{21, 2, -1}}; // Ground_Dirt_008, Dead_leaves_001
            profile.noiseOffset = glm::vec2(29.7f, -14.2f);
            profile.materialBias[0] = 0.05f;
            profile.materialBias[1] = 0.03f;
            break;
        default:
            break;
    }
    return profile;
}

// Trunk bark layer painted on every branch capsule of a family. The imported
// bark packs are appended after the original source table, so the indices come
// from SceneMaterialTable.hpp rather than literals: cork oak gets the grey
// fissured cork bark, eucalyptus the red peeling bark and pine the dedicated
// pine bark.
inline int trunkMaterial(Family family) {
    switch (family) {
        case Family::Cork: return kSceneLayerBark006Grey;
        case Family::Eucalyptus: return kSceneLayerBark005;
        case Family::Pine: return kSceneLayerBarkPine003;
        default: return kSceneLayerBark006;
    }
}

// Average albedo of each family's assigned bark color map, used when baking
// the billboard atlas so distant trees keep the same trunk tone as the textured
// SDF trunks. Keep in sync with trunkMaterial().
inline glm::vec3 trunkBarkColor(Family family) {
    switch (family) {
        case Family::Cork: return glm::vec3(0.376f, 0.345f, 0.310f);
        case Family::Eucalyptus: return glm::vec3(0.578f, 0.306f, 0.301f);
        case Family::Pine: return glm::vec3(0.409f, 0.358f, 0.310f);
        default: return glm::vec3(0.284f, 0.215f, 0.133f);
    }
}

inline float materialBias(const PlacementProfile& profile, int material) {
    for (size_t i = 0; i < profile.materials.size(); ++i) {
        if (profile.materials[i] < 0) break;
        if (profile.materials[i] == material) return profile.materialBias[i];
    }
    return 0.0f;
}

// Young/mature/old world heights in metres, matching real-world tree sizes for
// the three families: cork oak (6-18 m), eucalyptus (9-34 m) and pine
// (5-16 m). Eucalyptus is the tallest and pine the shortest at every age.
inline float worldHeight(Family family, size_t generation) {
    generation = std::min(generation, kGenerations - 1);
    constexpr float kCorkHeights[3] = {6.0f, 12.0f, 18.0f};
    constexpr float kEucalyptusHeights[3] = {9.0f, 20.0f, 34.0f};
    constexpr float kPineHeights[3] = {5.0f, 10.0f, 16.0f};
    switch (family) {
        case Family::Cork: return kCorkHeights[generation];
        case Family::Eucalyptus: return kEucalyptusHeights[generation];
        case Family::Pine: return kPineHeights[generation];
        default: return 18.0f;
    }
}

// Forest-LOD octree leaf size for a tree of the given world height. Keeping
// the leaf at ~5% of tree height preserves the historical octree detail ratio
// after the realistic metre heights (about 0.35-1.7 m instead of 6 m on a
// 120 m tree); clamped so very young trees stay bounded and old trees keep a
// manageable leaf size.
inline float forestMeshMinSize(Family family, size_t generation) {
    return std::clamp(worldHeight(family, generation) * 0.05f, 0.35f, 1.70f);
}

// Forest LOD shared by the nine layers. The raymarch table is shared with the
// terrain, so the trees use a coarser leaf, fewer branch nodes and larger,
// fewer foliage volumes than the editor preview.
inline tree::TreeParameters parameters(Family family, size_t generation) {
    generation = std::min(generation, kGenerations - 1);
    tree::TreeParameters p;

    // The nine canonical forest units use the botanical species profiles at
    // young/mature/old stages while keeping their stable family identities and
    // forest-LOD budgets. Editor/Tree Lab species use the full profiles.
    switch (family) {
        case Family::Cork: {
            static constexpr tree::TreeAgeStage kAges[3] = {
                tree::TreeAgeStage::Young,
                tree::TreeAgeStage::Mature,
                tree::TreeAgeStage::Old,
            };
            p = tree::treeSpeciesParameters(tree::TreeSpeciesId::CorkOak,
                                            kAges[generation],
                                            7100 + static_cast<int>(generation) * 37);
            p.maxNodes = 180;
            p.attractorCount = std::min(p.attractorCount, 1000);
            p.maxIterations = std::min(p.maxIterations, 420);
            p.branching.maxBranchOrder = 0;
            p.foliage.maxClusters = 120;
            p.foliage.size = 0.11f;
            p.foliage.density = 0.95f;
            break;
        }
        case Family::Eucalyptus: {
            static constexpr tree::TreeAgeStage kAges[3] = {
                tree::TreeAgeStage::Young,
                tree::TreeAgeStage::Mature,
                tree::TreeAgeStage::Old,
            };
            p = tree::treeSpeciesParameters(tree::TreeSpeciesId::Eucalyptus,
                                            kAges[generation],
                                            7400 + static_cast<int>(generation) * 41);
            p.maxNodes = 210;
            p.attractorCount = std::min(p.attractorCount, 1000);
            p.maxIterations = std::min(p.maxIterations, 420);
            p.branching.maxBranchOrder = 0;
            p.foliage.maxClusters = 100;
            p.foliage.size = 0.095f;
            p.foliage.density = 0.85f;
            break;
        }
        case Family::Pine: {
            static constexpr tree::TreeAgeStage kAges[3] = {
                tree::TreeAgeStage::Young,
                tree::TreeAgeStage::Mature,
                tree::TreeAgeStage::Old,
            };
            p = tree::treeSpeciesParameters(tree::TreeSpeciesId::MaritimePine,
                                            kAges[generation],
                                            7700 + static_cast<int>(generation) * 43);
            p.maxNodes = 210;
            p.attractorCount = std::min(p.attractorCount, 1000);
            p.maxIterations = std::min(p.maxIterations, 420);
            p.branching.maxBranchOrder = 0;
            p.foliage.maxClusters = 110;
            p.foliage.size = 0.11f;
            p.foliage.density = 0.85f;
            break;
        }
        default:
            p = tree::treePresetParameters(tree::TreePreset::Paper12);
            break;
    }
    // Young forest units keep a readable juvenile crown envelope comparable
    // to the historical biome assets while retaining the species profile age
    // progression (bark/roots/features/trunk/foliage morphology).
    if (generation == 0) {
        if (family == Family::Cork) {
            p.crownRadiusXZ = std::max(p.crownRadiusXZ, 0.52f);
            p.crownRadiusY = std::max(p.crownRadiusY, 0.46f);
        } else if (family == Family::Eucalyptus) {
            p.crownRadiusXZ = std::max(p.crownRadiusXZ, 0.52f);
            p.crownRadiusY = std::max(p.crownRadiusY, 0.82f);
        } else if (family == Family::Pine) {
            p.crownRadiusXZ = std::max(p.crownRadiusXZ, 0.50f);
            p.crownRadiusY = std::max(p.crownRadiusY, 0.78f);
        }
    }
    // Keep the canonical forest assets bounded in size like the historical
    // catalogue while preserving their botanical species/stage/generator data.
    p.generationLod = tree::TreeGenerationLod::Full;
    p.meshMinSize = forestMeshMinSize(family, generation);
    return p;
}

} // namespace treebiome
