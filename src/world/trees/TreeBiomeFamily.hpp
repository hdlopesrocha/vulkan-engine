#pragma once

#include <algorithm>
#include <cstddef>

// One scene-level tree family. Three families (cork oak, eucalyptus, pine) each
// own three generations; every (family, generation) pair is one hidden scene
// layer and one baked impostor atlas (see TreeBiomeCatalog.hpp).
//
// The family is deliberately Vulkan-free: HeightmapIslandTerrain stamps its geometry,
// LocalScene uses its layer names and the headless tree tests use its
// dimensions.
namespace treebiome {

enum class Family {
    Cork = 0,
    Eucalyptus = 1,
    Pine = 2,
    Count = 3,
};

constexpr size_t kFamilyCount = static_cast<size_t>(Family::Count);
constexpr size_t kGenerations = 3;

inline const char* familyName(Family family) {
    switch (family) {
        case Family::Cork: return "Cork Oak";
        case Family::Eucalyptus: return "Eucalyptus";
        case Family::Pine: return "Pine";
        default: return "?";
    }
}

inline const char* generationName(Family family, size_t generation) {
    generation = std::min(generation, kGenerations - 1);
    if (family == Family::Cork) {
        switch (generation) {
            case 0: return "Young";
            case 1: return "Middle-Aged";
            default: return "Old";
        }
    }
    switch (generation) {
        case 0: return "Young";
        case 1: return "Mature";
        default: return "Old";
    }
}

inline const char* layerName(Family family, size_t generation) {
    switch (family) {
        case Family::Cork:
            return generation == 0 ? "Cork Oak - Young"
                 : generation == 1 ? "Cork Oak - Middle-Aged"
                                   : "Cork Oak - Old";
        case Family::Eucalyptus:
            return generation == 0 ? "Eucalyptus - Young"
                 : generation == 1 ? "Eucalyptus - Mature"
                                   : "Eucalyptus - Old";
        case Family::Pine:
            return generation == 0 ? "Pine - Young"
                 : generation == 1 ? "Pine - Mature"
                                   : "Pine - Old";
        default:
            return "Trees";
    }
}

inline const char* familySlug(Family family) {
    switch (family) {
        case Family::Cork: return "cork-oak";
        case Family::Eucalyptus: return "eucalyptus";
        case Family::Pine: return "pine";
        default: return "tree";
    }
}

inline const char* generationSlug(Family family, size_t generation) {
    generation = std::min(generation, kGenerations - 1);
    if (family == Family::Cork) {
        return generation == 0 ? "young"
             : generation == 1 ? "middle-aged" : "old";
    }
    return generation == 0 ? "young"
         : generation == 1 ? "mature" : "old";
}

inline const char* treeTypeName(Family family, size_t generation) {
    switch (family) {
        case Family::Cork:
            return generation == 0 ? "cork-oak-young"
                 : generation == 1 ? "cork-oak-middle-aged"
                                   : "cork-oak-old";
        case Family::Eucalyptus:
            return generation == 0 ? "eucalyptus-young"
                 : generation == 1 ? "eucalyptus-mature"
                                   : "eucalyptus-old";
        case Family::Pine:
            return generation == 0 ? "pine-young"
                 : generation == 1 ? "pine-mature"
                                   : "pine-old";
        default:
            return "tree";
    }
}

} // namespace treebiome
