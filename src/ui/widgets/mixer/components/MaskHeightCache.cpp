#include "src/ui/widgets/mixer/components/MaskHeightCache.hpp"

#include <algorithm>

#include <stb/stb_image.h>

#include "src/geometry/materials/SceneMaterialTable.hpp"

const MaskHeightCache::HeightImage* MaskHeightCache::image(uint32_t material) {
    auto it = images_.find(material);
    if (it != images_.end()) return &it->second;

    HeightImage loaded;
    const auto triples = sceneTextureTriples();
    if (material < triples.size()) {
        int width = 0, height = 0, channels = 0;
        stbi_uc* data = stbi_load(triples[material].height.c_str(), &width, &height,
                                  &channels, 1);
        if (data) {
            loaded.width = static_cast<uint32_t>(width);
            loaded.height = static_cast<uint32_t>(height);
            loaded.pixels.assign(data, data + static_cast<size_t>(width) * height);
            stbi_image_free(data);
        }
    }
    return &images_.emplace(material, std::move(loaded)).first->second;
}

float MaskHeightCache::sample(uint32_t material, float u, float v) {
    const HeightImage* img = image(material);
    if (!img || img->pixels.empty()) return 0.5f;
    const float x = std::clamp(u, 0.0f, 0.999999f) * img->width;
    const float y = std::clamp(v, 0.0f, 0.999999f) * img->height;
    const size_t ix = static_cast<size_t>(x);
    const size_t iy = static_cast<size_t>(y);
    return img->pixels[iy * img->width + ix] / 255.0f;
}
