#pragma once

#include <cstddef>
#include <vector>

#include "src/geometry/sdf/composition/BrushEntry.hpp"
#include "src/core/types/MaterialProperties.hpp"

class MaterialManager;
class SceneRenderer;
class VulkanApp;

namespace app {

// Pushes the brush's GPU-only secondary-SDF fields into the authored material
// table. Only the changed material is re-uploaded.
class BrushMaterialSync {
public:
    BrushMaterialSync() = default;
    void configure(SceneRenderer* renderer,
                   std::vector<MaterialProperties>& materials,
                   MaterialManager& manager, VulkanApp* app) {
        renderer_ = renderer;
        materials_ = &materials;
        manager_ = &manager;
        app_ = app;
    }
    void sync(const BrushEntry& entry);

private:
    SceneRenderer* renderer_ = nullptr;
    std::vector<MaterialProperties>* materials_ = nullptr;
    MaterialManager* manager_ = nullptr;
    VulkanApp* app_ = nullptr;
};

} // namespace app
