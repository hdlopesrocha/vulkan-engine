#include "src/app/scenes/SceneTypeRegistry.hpp"

#include <stdexcept>

#include "src/world/scenes/BlendTestLoader.hpp"
#include "src/world/scenes/DesertLoader.hpp"
#include "src/world/scenes/DisplacementTestLoader.hpp"
#include "src/world/scenes/DynamicMaterialsLoader.hpp"
#include "src/world/scenes/LisbonLoader.hpp"
#include "src/world/scenes/LightingTestLoader.hpp"
#include "src/world/scenes/MadeiraLoader.hpp"
#include "src/world/scenes/LoadOptions.hpp"
#include "src/world/scenes/MainSceneLoader.hpp"
#include "src/world/scenes/MusicSceneLoader.hpp"
#include "src/world/scenes/OpenWorldLoader.hpp"
#include "src/world/scenes/PatternTestLoader.hpp"
#include "src/world/scenes/SceneType.hpp"
#include "src/world/scenes/TestSceneLoader.hpp"
#include "src/world/scenes/VisibilityTestLoader.hpp"
#include "src/world/scenes/SurfaceMappingTestLoader.hpp"
#include "src/world/scenes/SdfMaterialTestLoader.hpp"
#include "src/world/scenes/RealismTestLoader.hpp"
#include "src/world/scenes/ProceduralTextureLabLoader.hpp"
#include "src/world/scenes/WallDestructionLoader.hpp"

namespace scene {

void SceneTypeRegistry::add(SceneType type) {
    if (type.id.empty()) {
        throw std::invalid_argument("SceneType::id must not be empty");
    }
    for (const SceneType& existing : types_) {
        if (existing.id == type.id) {
            throw std::invalid_argument("duplicate scene type id: " + type.id);
        }
    }
    types_.push_back(std::move(type));
}

const SceneType* SceneTypeRegistry::find(const std::string& id) const {
    for (const SceneType& type : types_) {
        if (type.id == id) return &type;
    }
    return nullptr;
}

SceneTypeRegistry SceneTypeRegistry::builtins() {
    SceneTypeRegistry registry;

    registry.add(SceneType{
        kEmptyType,
        "Empty",
        nullptr,
        nullptr,
        false,
        false,
        true,
        false,
    });

    registry.add(SceneType{
        kMainType,
        "Main",
        [](const LoadOptions& options) -> std::unique_ptr<SceneLoaderCallback> {
            auto loader = std::make_unique<MainSceneLoader>(options.settings);
            loader->setVideoBrushIndex(options.videoBrushIndex);
            loader->setSdfGivenBrushIndex(options.sdfGivenBrushIndex);
            return loader;
        },
        [](const LoadOptions&) {
            MainSceneLoader loader;
            return loader.cameraPose();
        },
        false,
        false,
        true,
    });

    registry.add(SceneType{
        kOpenWorldType,
        "Open World",
        [](const LoadOptions& options) -> std::unique_ptr<SceneLoaderCallback> {
            auto loader = std::make_unique<OpenWorldLoader>(
                options.foliage, options.treeCache);
            loader->setTerrainSettings(options.openWorldTerrain);
            return loader;
        },
        [](const LoadOptions&) {
            OpenWorldLoader loader;
            return loader.cameraPose();
        },
        false,
        false,
        true,
        false,
        true,
    });

    registry.add(SceneType{
        kDynamicMaterialsType,
        "Dynamic Materials",
        [](const LoadOptions& options) -> std::unique_ptr<SceneLoaderCallback> {
            return std::make_unique<DynamicMaterialsLoader>(options.foliage,
                                                            options.treeCache);
        },
        [](const LoadOptions&) {
            OpenWorldLoader loader;
            return loader.cameraPose();
        },
        false,
        false,
        true,
        false,
        true,
    });

    registry.add(SceneType{
        kLisbonType,
        "Lisbon",
        [](const LoadOptions& options) -> std::unique_ptr<SceneLoaderCallback> {
            return std::make_unique<LisbonLoader>(options.foliage,
                                                  options.treeCache);
        },
        [](const LoadOptions&) {
            LisbonLoader loader;
            return loader.cameraPose();
        },
        false,
        false,
        true,
        false,
        true,
    });

    registry.add(SceneType{
        kMadeiraType,
        "Madeira",
        [](const LoadOptions& options) -> std::unique_ptr<SceneLoaderCallback> {
            return std::make_unique<MadeiraLoader>(options.foliage,
                                                   options.treeCache);
        },
        [](const LoadOptions&) {
            MadeiraLoader loader;
            return loader.cameraPose();
        },
        false,
        false,
        true,
        false,
        true,
    });

    registry.add(SceneType{
        kTestType,
        "Test",
        [](const LoadOptions& options) -> std::unique_ptr<SceneLoaderCallback> {
            auto loader = std::make_unique<TestSceneLoader>();
            loader->setVideoBrushIndex(options.videoBrushIndex);
            loader->setSdfGivenBrushIndex(options.sdfGivenBrushIndex);
            loader->setTextureMixerBrushIndex(options.textureMixerBrushIndex);
            loader->setSelectedShape(options.testShape);
            loader->setTreeParams(options.treeParams);
            loader->setTextConfig(options.testText);
            loader->setMaterialBrushes(options.testMaterialBrushes);
            return loader;
        },
        [](const LoadOptions& options) {
            TestSceneLoader loader;
            loader.setSelectedShape(options.testShape);
            loader.setTextConfig(options.testText);
            return loader.cameraPose();
        },
        true,
        false,
        true,
        false,
    });

    registry.add(SceneType{
        kMusicType,
        "Music",
        [](const LoadOptions& options) -> std::unique_ptr<SceneLoaderCallback> {
            auto loader = std::make_unique<MusicSceneLoader>();
            loader->setPatternMaterialBase(options.patternMaterialBase);
            return loader;
        },
        [](const LoadOptions&) {
            MusicSceneLoader loader;
            return loader.cameraPose();
        },
        false,
        true,
        true,
        false,
    });

    registry.add(SceneType{
        kPatternTestType,
        "Pattern Test",
        [](const LoadOptions& options) -> std::unique_ptr<SceneLoaderCallback> {
            auto loader = std::make_unique<PatternTestLoader>();
            loader->setPatternMaterialBase(options.patternMaterialBase);
            return loader;
        },
        [](const LoadOptions&) {
            PatternTestLoader loader;
            return loader.cameraPose();
        },
        false,
        false,
        true,
        false,
    });

    registry.add(SceneType{
        kBlendTestType,
        "Blend Test",
        [](const LoadOptions& options) -> std::unique_ptr<SceneLoaderCallback> {
            auto loader = std::make_unique<BlendTestLoader>();
            loader->setPatternMaterialBase(options.patternMaterialBase);
            return loader;
        },
        [](const LoadOptions&) {
            BlendTestLoader loader;
            return loader.cameraPose();
        },
        false,
        false,
        true,
        false,
    });

    registry.add(SceneType{
        kDisplacementTestType,
        "Displacement Test",
        [](const LoadOptions&) -> std::unique_ptr<SceneLoaderCallback> {
            return std::make_unique<DisplacementTestLoader>();
        },
        [](const LoadOptions&) {
            DisplacementTestLoader loader;
            return loader.cameraPose();
        },
        false,
        false,
        true,
        false,
    });

    registry.add(SceneType{
        kVisibilityTestType,
        "Visibility Test",
        [](const LoadOptions&) -> std::unique_ptr<SceneLoaderCallback> {
            return std::make_unique<VisibilityTestLoader>();
        },
        [](const LoadOptions&) {
            VisibilityTestLoader loader;
            return loader.cameraPose();
        },
        false,
        false,
        true,
        false,
        false,
    });

    registry.add(SceneType{
        kDesertType,
        "Desert",
        [](const LoadOptions& options) -> std::unique_ptr<SceneLoaderCallback> {
            return std::make_unique<DesertLoader>(options.foliage,
                                                  options.plantCache);
        },
        [](const LoadOptions&) {
            DesertLoader loader;
            return loader.cameraPose();
        },
        false,
        false,
        true,
        false,
        false,
    });

    registry.add(SceneType{
        kSurfaceMappingTestType,
        "Surface Mapping",
        [](const LoadOptions& options) -> std::unique_ptr<SceneLoaderCallback> {
            auto loader = std::make_unique<SurfaceMappingTestLoader>();
            loader->setMaterialBrushes(options.testMaterialBrushes);
            return loader;
        },
        [](const LoadOptions&) {
            SurfaceMappingTestLoader loader;
            return loader.cameraPose();
        },
        false,
        false,
        true,
        false,
    });

    registry.add(SceneType{
        kLightingTestType,
        "Lighting Test",
        [](const LoadOptions&) -> std::unique_ptr<SceneLoaderCallback> {
            return std::make_unique<LightingTestLoader>();
        },
        [](const LoadOptions&) {
            LightingTestLoader loader;
            return loader.cameraPose();
        },
        false,
        false,
        true,
        false,
    });

    registry.add(SceneType{
        kSdfMaterialTestType,
        "SDF Materials",
        [](const LoadOptions&) -> std::unique_ptr<SceneLoaderCallback> {
            return std::make_unique<SdfMaterialTestLoader>();
        },
        [](const LoadOptions&) {
            SdfMaterialTestLoader loader;
            return loader.cameraPose();
        },
        false,
        false,
        true,
        false,
        false,
    });

    registry.add(SceneType{
        kRealismTestType,
        "Realism Test",
        [](const LoadOptions&) -> std::unique_ptr<SceneLoaderCallback> {
            return std::make_unique<RealismTestLoader>();
        },
        [](const LoadOptions&) {
            RealismTestLoader loader;
            return loader.cameraPose();
        },
        false,
        false,
        true,
        false,
        false,
    });

    registry.add(SceneType{
        kWallDestructionType,
        "Wall Destruction",
        [](const LoadOptions&) -> std::unique_ptr<SceneLoaderCallback> {
            return std::make_unique<WallDestructionLoader>();
        },
        [](const LoadOptions&) {
            WallDestructionLoader loader;
            return loader.cameraPose();
        },
        false,
        false,
        true,
        false,
        false,
    });

    registry.add(SceneType{
        kProceduralTextureLabType,
        "Procedural Texture Lab",
        [](const LoadOptions& options) -> std::unique_ptr<SceneLoaderCallback> {
            return std::make_unique<ProceduralTextureLabLoader>(
                options.labViewer);
        },
        [](const LoadOptions& options) {
            ProceduralTextureLabLoader loader(options.labViewer);
            return loader.cameraPose();
        },
        false,
        false,
        false,
        false,
        false,
    });

    return registry;
}

} // namespace scene
