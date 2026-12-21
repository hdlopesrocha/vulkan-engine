#pragma once

#include "src/world/scenes/OpenWorldLoader.hpp"
#include "src/core/types/BrushIndex.hpp"
#include "src/core/types/BrushMode.hpp"

// Dynamic Materials scene loader. Reuses the complete Open World terrain,
// water, octree and camera configuration, but marks the Land Brush sentinel
// with the procedural brush bit (brushIndex MSB). The GPU classifies every
// terrain vertex into the existing material palette / Material Groups and then
// resolves each contribution to its generated procedural texture; loaded
// textures stay available at MSB-clear indices for comparison. The constructor
// seeds the historical Classic fBM defaults; a .vkscene document's
// terrainConfiguration and terrainBrush override them through
// SceneLoaderFactory (the UI terrain panel remains Open World-only).
class DynamicMaterialsLoader : public OpenWorldLoader {
public:
    // Historical Classic fBM default used when no .vkscene terrain
    // configuration is attached (the document may override it).
    static OpenWorldTerrainSettings defaultTerrainSettings() {
        return OpenWorldTerrainSettings();
    }

    explicit DynamicMaterialsLoader(
        foliage::FoliageSettings foliage = {},
        std::shared_ptr<sceneforest::BiomeTreeCache> treeCache = {})
        : OpenWorldLoader(std::move(foliage), std::move(treeCache)) {
        // Seed the historical Classic fBM behavior; SceneLoaderFactory applies
        // the active document's terrainConfiguration/terrainBrush afterwards.
        setTerrainSettings(defaultTerrainSettings());
        setTerrainBrushIndex(makeProceduralBrush(LAND_BRUSH_INDEX));
    }
};
