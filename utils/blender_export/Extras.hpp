#pragma once

#include <vector>

#include "SdfPrimitiveInfo.hpp"
#include "SdfMaterialInfo.hpp"
#include "SdfInstanceInfo.hpp"

namespace blender_export {

struct Extras {
    // sdf_gpu effect instances (flames, smoke); filled by the app from
    // the renderer's CPU-side SdfScene. Empty in headless exports.
    std::vector<SdfPrimitiveInfo> sdfDefinitions;
    std::vector<SdfMaterialInfo> sdfMaterials;
    std::vector<SdfInstanceInfo> sdfInstances;
};

} // namespace blender_export
