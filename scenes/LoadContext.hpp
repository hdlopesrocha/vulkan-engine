#pragma once

#include <cstddef>
#include <vector>

#include "../space/Octree.hpp"

class Settings;

namespace scene {

// Everything the manager needs from the application for one content build.
// The host snapshots the current layer handlers and material slots on the main
// thread; the build thread must not read live app state.
struct LoadContext {
    std::vector<Octree::OctreeNodeDataHandler> updateHandlers;
    std::vector<Octree::OctreeNodeDataHandler> deleteHandlers;
    int videoBrushIndex = -1;
    int videoCubeBrushIndex = -1;
    int sdfGivenBrushIndex = -1;
    size_t patternMaterialBase = 0;
    Settings* settings = nullptr; // current settings (file loads write it back)
};

} // namespace scene
