#pragma once

#include <functional>
#include <string>

#include "src/core/types/MaterialProperties.hpp"

#include "src/world/scenes/export/SdfPrimitiveInfo.hpp"
#include "src/world/scenes/export/SdfMaterialInfo.hpp"
#include "src/world/scenes/export/SdfInstanceInfo.hpp"
#include "src/world/scenes/export/Extras.hpp"
#include "src/world/scenes/export/Options.hpp"
#include "src/world/scenes/export/Stats.hpp"

class Scene;

// Offline Blender export of the tessellated octree.
//
// This is the only host-side consumer allowed to solve SDF cells into
// Cartesian surface points/normals (SDF::getPosition / getNormalFromPosition):
// the offline exporter has no GPU. The engine runtime stores SDF samples only;
// its Cartesian chunk vertices are written by the GPU topology pass and are
// never read back.
//
// The Blender script builds the real materials (triplanar blending, per-vertex
// material indices, normal/roughness/AO maps, grass blades, SDF proxies). The
// glb keeps a plain PBR fallback so generic viewers can open it.

namespace blender_export {

using ProgressFn = std::function<void(float fraction, const std::string& phase)>;

Stats exportSceneToBlender(Scene& scene, const Options& options, const Extras& extras,
                           const ProgressFn& progress = {});

} // namespace blender_export
