#pragma once

#include <cstddef>

// Desert plant catalogue identities. Each family owns two generation layers
// (young/mature); every (family, generation) pair is one scene layer, one
// generated plant model and one baked impostor atlas, mirroring the tree
// biome forest technique in treebiome.
namespace plantbiome {

enum class PlantFamily {
    Cactus = 0,
    Agave = 1,
    Yucca = 2,
    Sunflower = 3,
    Count = 4,
};

constexpr size_t kPlantFamilyCount = static_cast<size_t>(PlantFamily::Count);
constexpr size_t kPlantGenerations = 2;

const char* familyName(PlantFamily family);
const char* generationName(PlantFamily family, size_t generation);
const char* layerName(PlantFamily family, size_t generation);

// Resolves a saved plant layer name to its slot index
// (family * kPlantGenerations + generation), or -1 when the name is not a
// desert plant layer. LocalScene::load maps it through plantLayerId() so saved
// plant layers keep the reserved plant range across a reload.
int plantLayerIndexForName(const char* name);

} // namespace plantbiome
