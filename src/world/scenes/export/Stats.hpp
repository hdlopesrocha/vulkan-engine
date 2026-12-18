#pragma once

#include <cstddef>
#include <string>

namespace blender_export {

struct Stats {
    bool ok = false;
    std::string error;

    size_t layers = 0;
    size_t chunks = 0;
    size_t solidTriangles = 0;
    size_t solidVertices = 0;
    size_t waterTriangles = 0;
    size_t grassInstances = 0;
    size_t sdfInstances = 0;
    size_t usedMaterials = 0;
    size_t embeddedImages = 0;

    std::string outputPath;   // the .glb that was written (empty if pruned)
    std::string blendPath;    // the .blend, when one was produced
    std::string scriptPath;
    std::string configPath;
    std::string readmePath;
    std::string blenderLogPath;
    // Non-fatal problem (e.g. Blender missing): the glb + script are still
    // valid, the caller should surface this as a warning.
    std::string warning;
    bool blendWritten = false;
};

} // namespace blender_export
