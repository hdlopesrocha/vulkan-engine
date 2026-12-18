#pragma once

#include <cstddef>
#include <vector>

#include "src/core/types/MaterialProperties.hpp"

class VulkanApp;
class MaterialManager;

namespace scene { class SceneMaterialController; }

namespace app {

// Applies the VULKAN_PATTERN_* / VULKAN_BLEND_TEST* A/B overrides to the
// authored material table. Extracted from MyApp so the material setup stays
// declarative and the render host only forwards the four call sites.
class SceneMaterialOverrides {
public:
    SceneMaterialOverrides(std::vector<MaterialProperties>& materials,
                           MaterialManager& manager, VulkanApp* app,
                           std::size_t patternBase,
                           scene::SceneMaterialController* sceneMaterials)
        : materials_(materials), manager_(manager), app_(app),
          patternBase_(patternBase), sceneMaterials_(sceneMaterials) {}

    void configurePatterns(bool musicScene);
    void applyPatternTest();
    void applyBlendTest();

private:
    std::vector<MaterialProperties>& materials_;
    MaterialManager& manager_;
    VulkanApp* app_ = nullptr;
    std::size_t patternBase_ = 0;
    scene::SceneMaterialController* sceneMaterials_ = nullptr;
};

} // namespace app
