#pragma once

#include <cstdint>

// Vegetation layer family. Layers share one density-field evaluator and one
// profile model; individual renderers consume the layers they already support
// (tree families and grass/ground-cover sampling).
enum class VegetationLayer : std::uint8_t {
    Tree = 0,
    SmallTree,
    Shrub,
    Grass,
    GroundCover,
    Rock,
    Count
};

const char* vegetationLayerName(VegetationLayer layer);
