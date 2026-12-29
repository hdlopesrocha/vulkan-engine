#pragma once

#include <cstdint>

// Generation quality tier. Quality scales field grid resolutions relative to
// each stage's configured resolution while the final terrain SDF lattice stays
// on the existing octree contract. Draft = coarser, High = finer.
enum class WorldGenerationQuality : std::uint8_t {
    Draft = 0,
    Standard,
    High,
    Count
};

const char* worldGenerationQualityName(WorldGenerationQuality quality);
WorldGenerationQuality worldGenerationQualityFromName(const char* name);
float worldGenerationQualityResolutionScale(WorldGenerationQuality quality);
