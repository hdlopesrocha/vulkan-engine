#pragma once

#include <functional>
#include <memory>
#include <string>

#include "src/world/scenes/LoadOptions.hpp"
#include "src/world/scenes/SceneCameraPose.hpp"

class SceneContentBuilder;
class SceneDocument;

namespace scene {

// Stable built-in type ids. The UI and tests use these keys; new scene types
// can be added to SceneTypeRegistry without touching SceneManager.
inline constexpr const char* kEmptyType = "empty";
inline constexpr const char* kMainType = "main";
inline constexpr const char* kOpenWorldType = "open-world";
inline constexpr const char* kDynamicMaterialsType = "dynamic-materials";
inline constexpr const char* kLisbonType = "lisbon";
inline constexpr const char* kMadeiraType = "madeira";
inline constexpr const char* kMadeiraRiverCinematicType =
    "madeira-river-cinematic";
inline constexpr const char* kBrushShowcaseType = "brush-showcase";
inline constexpr const char* kTestType = "test";
inline constexpr const char* kMusicType = "music";
inline constexpr const char* kPatternTestType = "pattern-test";
inline constexpr const char* kBlendTestType = "blend-test";
inline constexpr const char* kDisplacementTestType = "displacement-test";
inline constexpr const char* kVisibilityTestType = "visibility-test";
inline constexpr const char* kLightingTestType = "lighting-test";
inline constexpr const char* kDesertType = "desert";
inline constexpr const char* kSurfaceMappingTestType = "surface-mapping";
inline constexpr const char* kSdfMaterialTestType = "sdf-materials";
inline constexpr const char* kRealismTestType = "realism";
inline constexpr const char* kProceduralTextureLabType = "procedural-texture-lab";
inline constexpr const char* kWallDestructionType = "wall-destruction";
inline constexpr const char* kRealBrickWallDestructionType = "real-brick-wall-destruction";
inline constexpr const char* kSurfaceEffectsLabType = "surface-effects-lab";
inline constexpr const char* kBrickTextCinematicType = "brick-text-cinematic";
inline constexpr const char* kProceduralBiomeTextType = "procedural-biome-text";
inline constexpr const char* kFootballStadiumType = "football-stadium";
inline constexpr const char* kFootballStadiumHumanWalkType =
    "football-stadium-human-walk";
inline constexpr const char* kHumanCharacterType = "human-character";
inline constexpr const char* kVehicleLabType = "vehicle-lab";
inline constexpr const char* kArchitectureLabType = "architecture-lab";
inline constexpr const char* kReligiousArchitectureLabType =
    "religious-architecture-lab";
inline constexpr const char* kGardenLabType = "garden-lab";
inline constexpr const char* kAgricultureLabType = "agriculture-lab";
inline constexpr const char* kVolumetricSunlightType = "volumetric-sunlight";
inline constexpr const char* kMatrixSphereType = "matrix-sphere";
inline constexpr const char* kWaterEnvironmentsType = "water-environments";
inline constexpr const char* kTreeLabValidationType = "tree-lab-validation";
inline constexpr const char* kMoonTerrainType = "moon-terrain";
inline constexpr const char* kEarthGlobalType = "earth-global";

// One registered procedural scene type. A type is a factory + presentation
// metadata, not a class hierarchy: new scenes are added by registering a
// SceneType (see SceneTypeRegistry::builtins).
struct SceneType {
    std::string id;
    std::string displayName;
    std::function<std::unique_ptr<SceneContentBuilder>(const LoadOptions&)> makeBuilder;
    std::function<SceneCameraPose(const LoadOptions&)> cameraPose;
    bool testShapePicker = false; // exposes the TestShape dropdown
    bool musicReactive = false;   // secondary-SDF materials follow music
    bool editable = true;         // brushes/save are allowed
    // Adopt the app-global biome forest. Terrain scenes opt in; isolated test,
    // music and pattern scenes keep their small raymarch tables (the nine tree
    // roots otherwise multiply every primary/secondary ray budget and can push
    // a test capture past the GPU watchdog).
    bool globalForest = true;
    // Build a scene-local biome forest on this scene's own terrain (Lisbon,
    // Madeira, Open World and Dynamic Materials). The layers are created
    // before the content build and stamped by the loader with its own height
    // function (DEM/OSM mask or the real-world OpenWorld surface), so trees
    // follow the rendered terrain instead of the shared Main placement.
    bool sceneForest = false;
    // Category used by `.vkscene` presentation metadata (for example
    // "Procedural Worlds" or "Test & Tools").
    std::string category = "Scenes";
    // Authoritative `.vkscene` document that defines this scene type. Built-in
    // registries load these from assets/scenes; a tab may override it with a
    // loaded `.vkscene` file of the same scene type.
    std::shared_ptr<const SceneDocument> document;
};

} // namespace scene
