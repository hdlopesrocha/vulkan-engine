#pragma once

#include <array>
#include <cstddef>
#include <memory>

#include "src/world/trees/TreeParameters.hpp"
#include "src/core/settings/FoliageSettings.hpp"
#include "src/core/types/TestTextConfig.hpp"
#include "src/core/types/TestShape.hpp"
#include "src/world/scenes/TestShapeMaterials.hpp"
#include "src/world/scenes/OpenWorldTerrainSettings.hpp"
#include "src/geometry/procedural/lab/LabViewerSettings.hpp"

class Settings;
class SceneDocument;
class MemoryBudgetController;

namespace sceneforest {
class BiomeTreeCache;
}
class PlantCache;
class WorldGenerationCache;

namespace scene {

// Parameters a scene loader may need from the app (material slots resolved on
// the main thread). The manager fills `testShape` from the tab and asks the
// host to fill the material indices before creating the loader.
struct LoadOptions {
    TestShape testShape = TestShape::Cube;
    // First dedicated Normal-blended VideoSphere material (slot 0); sphere N
    // uses videoBrushIndex + N.
    int videoBrushIndex = -1;
    int sdfGivenBrushIndex = -1;
    // Brush index bound to the shared 50/50 Grass/Sand TextureMaterialMixer.
    int textureMixerBrushIndex = -1;
    size_t patternMaterialBase = 0;
    // Live application settings. Loaders that install persistent listeners
    // keep this pointer and read it on the main thread (never from the build
    // thread); the host owns the Settings object for the app lifetime.
    Settings* settings = nullptr;
    // Procedural-tree inputs, copied from the tab/UI before the build thread
    // starts. Ignored unless the Test scene stamps TestShape::GeneratedTree.
    tree::TreeParameters treeParams;
    // Single-glyph inputs for TestShape::Text, copied from the tab/UI before
    // the build thread starts.
    TestTextConfig testText;
    // Optional per-role Test scene texture overrides (loaded or procedural
    // brush indices); kNoTestMaterialOverride keeps the shape default.
    std::array<int, 2> testMaterialBrushes{
        kNoTestMaterialOverride, kNoTestMaterialOverride};
    // Foliage settings snapshot for scene-specific biome forests (Lisbon,
    // Madeira). Copied on the main thread so the content build never reads the
    // live Settings object.
    foliage::FoliageSettings foliage;
    // App-owned cache of the nine baked tree models shared by Main, Lisbon and
    // Madeira. The loader only stamps instances and reuses the atlases.
    std::shared_ptr<sceneforest::BiomeTreeCache> treeCache;
    // App-owned cache of the eight baked desert plant models, shared by every
    // Desert scene load.
    std::shared_ptr<PlantCache> plantCache;
    // App-owned Phase 11 world-generation cache shared across Open World
    // rebuilds so compatible stages can be reused and progress/cancellation
    // observed by the widget.
    std::shared_ptr<WorldGenerationCache> worldGenerationCache;
    // App-owned central memory budget controller (Task 27). Passed to every
    // LocalScene octree and geological timeline so CPU/GPU accounting and
    // admission share one bounded controller; null keeps per-octree private
    // controllers for standalone/legacy callers.
    MemoryBudgetController* memoryBudgetController = nullptr;
    // Procedural Texture Lab viewer state (shape/object transform/mapping).
    // Copied on the main thread; the lab loader stamps the selected shape with
    // the reserved lab brush and never touches app-global material profiles.
    LabViewerSettings labViewer;
    // Per-tab Open World terrain algorithm and parameter snapshot. Copied on
    // the main thread; only the Open World loader consumes it.
    OpenWorldTerrainSettings openWorldTerrain;
    // Keep the live camera instead of applying the loader's framing pose.
    // Used by live TestShape edits (the user may already have orbited).
    bool keepCamera = false;
    // `.vkscene` document that defines this build (built-in type document or a
    // loaded scene file). Loaders read builder configuration from it; null
    // for legacy binary `.scene` loads and synthetic test options.
    std::shared_ptr<const SceneDocument> document;
};

} // namespace scene
