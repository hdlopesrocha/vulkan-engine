#pragma once

#include <vector>

#include "src/world/scenes/export/SdfPrimitiveInfo.hpp"
#include "src/world/scenes/export/SdfMaterialInfo.hpp"
#include "src/world/scenes/export/SdfInstanceInfo.hpp"

namespace blender_export {

struct Extras {
    // sdf_gpu effect instances (flames, smoke); filled by the app from
    // the renderer's CPU-side SdfScene. Empty in headless exports.
    std::vector<SdfPrimitiveInfo> sdfDefinitions;
    std::vector<SdfMaterialInfo> sdfMaterials;
    std::vector<SdfInstanceInfo> sdfInstances;
};

} // namespace blender_export
