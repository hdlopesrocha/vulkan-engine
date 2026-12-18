#pragma once

#include <cstdint>
#include <unordered_map>
#include <vector>

// Lazily decoded material height maps for the CPU Bump-mask preview.
class MaskHeightCache {
public:
    float sample(uint32_t material, float u, float v);

private:
    struct HeightImage {
        uint32_t width = 0;
        uint32_t height = 0;
        std::vector<float> pixels;
    };

    const HeightImage* image(uint32_t material);
    std::unordered_map<uint32_t, HeightImage> images_;
};
