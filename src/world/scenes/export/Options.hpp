#pragma once

#include <atomic>
#include <cstddef>
#include <string>

#include <glm/glm.hpp>

namespace blender_export {

struct Options {
    // Output path. `.glb` writes the interchange file + sidecar + setup script;
    // `.blend` additionally runs Blender headlessly to build the scene and
    // save a ready-to-render .blend (the glb stays as the intermediate).
    std::string outputPath;
    // Optional cooperative cancellation (checked between chunks/layers).
    std::atomic<bool>* cancel = nullptr;
    bool includeWater = true;
    bool includeGrass = true;

    // Vegetation runtime settings that shape the deterministic placement.
    uint32_t billboardCount = 3;
    float billboardScale = 10.0f;
    size_t maxGrassInstances = 120000;

    // Optional explicit path of scripts/blender/octree_import.py. When empty
    // the exporter probes the usual locations relative to the working dir and
    // the executable.
    std::string blenderScriptSource;

    glm::vec3 lightDirection{-0.35f, -0.86f, -0.37f};
    glm::vec3 lightColor{1.0f, 1.0f, 0.9f};

    // `.blend` step: Blender executable (PATH lookup; BLENDER_EXECUTABLE
    // overrides) and whether the intermediate .glb is deleted once the .blend
    // exists (the .blend packs its textures, so nothing references it).
    std::string blenderExecutable = "blender";
    bool pruneIntermediateGlb = true;

    // Optional engine camera carried into the Blender scene: the script places
    // the camera at `cameraPosition` looking at `cameraTarget` with the
    // engine's vertical FOV. Without it the script auto-frames the terrain.
    bool haveCamera = false;
    glm::vec3 cameraPosition{0.0f};
    glm::vec3 cameraTarget{0.0f};
    float cameraFovYDegrees = 60.0f;
    float triplanarThreshold = 0.12f;
    float triplanarExponent = 1.0f;
};

} // namespace blender_export
