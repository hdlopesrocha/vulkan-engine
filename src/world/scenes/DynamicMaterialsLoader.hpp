#pragma once

#include "src/world/scenes/OpenWorldLoader.hpp"
#include "src/core/types/BrushIndex.hpp"
#include "src/core/types/BrushMode.hpp"

// Dynamic Materials scene loader. Reuses the complete Open World terrain,
// water, octree and camera configuration, but marks the Land Brush sentinel
// with the procedural brush bit (brushIndex MSB). The GPU classifies every
// terrain vertex into the existing material palette / Material Groups and then
// resolves each contribution to its generated procedural texture; loaded
// textures stay available at MSB-clear indices for comparison.
class DynamicMaterialsLoader : public OpenWorldLoader {
public:
    // Dynamic Materials always keeps the existing Classic fBM Open World
    // terrain configuration; the Fibonacci selector belongs only to Open World.
    static OpenWorldTerrainSettings defaultTerrainSettings() {
        return OpenWorldTerrainSettings();
    }

    explicit DynamicMaterialsLoader(
        foliage::FoliageSettings foliage = {},
        std::shared_ptr<sceneforest::BiomeTreeCache> treeCache = {})
        : OpenWorldLoader(std::move(foliage), std::move(treeCache)) {
        // Dynamic Materials always keeps the existing Classic fBM Open World
        // terrain behavior; the Fibonacci selector belongs only to the Open
        // World scene tab/panel.
        setTerrainSettings(defaultTerrainSettings());
        setTerrainBrushIndex(makeProceduralBrush(LAND_BRUSH_INDEX));
    }
};
