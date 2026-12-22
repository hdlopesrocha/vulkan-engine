#pragma once

#include <vector>

#include "src/core/settings/SdfVegetationSettings.hpp"
#include "src/geometry/sdf/types/SdfScene.hpp"
#include "src/app/controllers/VegetationSampler.hpp"

class Scene;
class SceneDocument;

namespace app {

// CPU builder for the SDF-repetition vegetation scene uploaded through
// SdfRenderer::setVegetationScene():
//   * grass patches grouped from the biome vegetation samples (one patch per
//     occupied patch grid cell, palette from the source material);
//   * leaf clusters from every LayerFoliage tree transform in the active
//     scene plus optional scene-authored `sceneConfiguration.leafCanopies`
//     entries (used by the brick-text diorama).
// Vulkan-free: only SdfScene, scene/world data and plain math.
class SdfVegetationSceneBuilder {
public:
    static sdf_gpu::SdfScene buildGrassScene(
        const std::vector<VegetationBucket>& buckets,
        const SdfVegetationSettings& settings);

    static sdf_gpu::SdfScene buildLeafScene(
        const Scene* scene,
        const SceneDocument* document,
        const SdfVegetationSettings& settings);

    // Merges the grass and leaf scenes into one upload-ready scene.
    static sdf_gpu::SdfScene buildScene(
        const std::vector<VegetationBucket>* buckets,
        const Scene* scene,
        const SceneDocument* document,
        const SdfVegetationSettings& settings);
};

} // namespace app
