#include "src/world/scenes/SceneLoaderFactory.hpp"

#include <memory>
#include <utility>

#include "src/world/scenes/BlendTestLoader.hpp"
#include "src/world/scenes/BrickTextCinematicLoader.hpp"
#include "src/world/scenes/DesertLoader.hpp"
#include "src/world/scenes/DisplacementTestLoader.hpp"
#include "src/world/scenes/DynamicMaterialsLoader.hpp"
#include "src/world/scenes/LightingTestLoader.hpp"
#include "src/world/scenes/LisbonLoader.hpp"
#include "src/world/scenes/MadeiraLoader.hpp"
#include "src/world/scenes/MainSceneLoader.hpp"
#include "src/world/scenes/MusicSceneLoader.hpp"
#include "src/world/scenes/OpenWorldLoader.hpp"
#include "src/world/scenes/PatternTestLoader.hpp"
#include "src/world/scenes/ProceduralBiomeTextLoader.hpp"
#include "src/world/scenes/ProceduralTextureLabLoader.hpp"
#include "src/world/scenes/RealismTestLoader.hpp"
#include "src/world/scenes/SdfMaterialTestLoader.hpp"
#include "src/world/scenes/SurfaceEffectsLabLoader.hpp"
#include "src/world/scenes/SurfaceMappingTestLoader.hpp"
#include "src/world/scenes/TestSceneLoader.hpp"
#include "src/world/scenes/VisibilityTestLoader.hpp"
#include "src/world/scenes/WallDestructionLoader.hpp"
#include "src/world/scenes/SceneType.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"
#include "src/world/scenes/program/SceneProgramScene.hpp"
#include "src/world/scenes/document/SceneJson.hpp"
#include "src/core/types/BrushIndex.hpp"
#include "src/core/types/BrushMode.hpp"

namespace {

std::unique_ptr<SceneLoaderCallback> attachDocument(
    std::unique_ptr<SceneLoaderCallback> loader, const scene::LoadOptions& options) {
    if (loader && options.document) loader->setSceneDocument(options.document);
    return loader;
}

int terrainBrushFromDocument(const SceneDocument& document, int fallback) {
    const geojson::Value* brush = document.configMember("terrainBrush");
    if (!brush || !brush->isObject()) return fallback;
    std::string kind;
    sceneJsonReadString(*brush, "kind", kind);
    double number = 0.0;
    if (kind == "land" || kind == "land-brush" || kind == "landbrush") {
        return -1;
    }
    if (sceneJsonReadNumber(*brush, "index", number)) {
        return static_cast<int>(std::llround(number));
    }
    if (sceneJsonReadNumber(*brush, "base", number)) {
        const int base = static_cast<int>(std::llround(number));
        if (kind == "procedural" || kind == "procedural-brush" ||
            kind == "proceduralbrush") {
            return makeProceduralBrush(base);
        }
        return base;
    }
    return fallback;
}

} // namespace

bool SceneLoaderFactory::isKnownType(const std::string& sceneType) {
    return sceneType == scene::kEmptyType || sceneType == scene::kMainType ||
           sceneType == scene::kOpenWorldType ||
           sceneType == scene::kDynamicMaterialsType ||
           sceneType == scene::kLisbonType ||
           sceneType == scene::kMadeiraType ||
           sceneType == scene::kTestType ||
           sceneType == scene::kMusicType ||
           sceneType == scene::kPatternTestType ||
           sceneType == scene::kBlendTestType ||
           sceneType == scene::kDisplacementTestType ||
           sceneType == scene::kVisibilityTestType ||
           sceneType == scene::kLightingTestType ||
           sceneType == scene::kDesertType ||
           sceneType == scene::kSurfaceMappingTestType ||
           sceneType == scene::kSdfMaterialTestType ||
           sceneType == scene::kRealismTestType ||
           sceneType == scene::kProceduralTextureLabType ||
           sceneType == scene::kWallDestructionType ||
           sceneType == scene::kSurfaceEffectsLabType ||
           sceneType == scene::kBrickTextCinematicType ||
           sceneType == scene::kProceduralBiomeTextType ||
           sceneType == scene::kFootballStadiumType;
}

bool SceneLoaderFactory::hasDynamicCamera(const std::string& sceneType) {
    return sceneType == scene::kTestType ||
           sceneType == scene::kVisibilityTestType ||
           sceneType == scene::kSdfMaterialTestType ||
           sceneType == scene::kRealismTestType ||
           sceneType == scene::kProceduralTextureLabType;
}

std::unique_ptr<SceneLoaderCallback> SceneLoaderFactory::create(
    const std::string& sceneType, const scene::LoadOptions& options) {
    if (sceneType == scene::kEmptyType) return nullptr;

    // Data-driven scene programs live entirely in the `.vkscene` document;
    // they do not need a scene-type-specific C++ loader.
    if (options.document && options.document->configObject("program")) {
        auto loader = std::make_unique<SceneProgramScene>();
        loader->setSceneDocument(options.document);
        return loader;
    }

    if (sceneType == scene::kMainType) {
        auto loader = std::make_unique<MainSceneLoader>(options.settings);
        loader->setVideoBrushIndex(options.videoBrushIndex);
        loader->setSdfGivenBrushIndex(options.sdfGivenBrushIndex);
        return attachDocument(std::move(loader), options);
    }
    if (sceneType == scene::kOpenWorldType) {
        auto loader =
            std::make_unique<OpenWorldLoader>(options.foliage, options.treeCache);
        loader->setTerrainSettings(options.openWorldTerrain);
        if (options.document) {
            loader->setTerrainBrushIndex(
                terrainBrushFromDocument(*options.document, -1));
        }
        return attachDocument(std::move(loader), options);
    }
    if (sceneType == scene::kDynamicMaterialsType) {
        auto loader = std::make_unique<DynamicMaterialsLoader>(
            options.foliage, options.treeCache);
        if (options.document) {
            OpenWorldTerrainSettings terrain;
            terrain.readConfiguration(options.document->terrainConfiguration);
            loader->setTerrainSettings(terrain);
            loader->setTerrainBrushIndex(terrainBrushFromDocument(
                *options.document, makeProceduralBrush(LAND_BRUSH_INDEX)));
        }
        return attachDocument(std::move(loader), options);
    }
    if (sceneType == scene::kLisbonType) {
        auto loader =
            std::make_unique<LisbonLoader>(options.foliage, options.treeCache);
        return attachDocument(std::move(loader), options);
    }
    if (sceneType == scene::kMadeiraType) {
        auto loader =
            std::make_unique<MadeiraLoader>(options.foliage, options.treeCache);
        return attachDocument(std::move(loader), options);
    }
    if (sceneType == scene::kTestType) {
        auto loader = std::make_unique<TestSceneLoader>();
        loader->setVideoBrushIndex(options.videoBrushIndex);
        loader->setSdfGivenBrushIndex(options.sdfGivenBrushIndex);
        loader->setTextureMixerBrushIndex(options.textureMixerBrushIndex);
        loader->setSelectedShape(options.testShape);
        loader->setTreeParams(options.treeParams);
        loader->setTextConfig(options.testText);
        loader->setMaterialBrushes(options.testMaterialBrushes);
        return attachDocument(std::move(loader), options);
    }
    if (sceneType == scene::kMusicType) {
        auto loader = std::make_unique<MusicSceneLoader>();
        loader->setPatternMaterialBase(options.patternMaterialBase);
        return attachDocument(std::move(loader), options);
    }
    if (sceneType == scene::kPatternTestType) {
        auto loader = std::make_unique<PatternTestLoader>();
        loader->setPatternMaterialBase(options.patternMaterialBase);
        return attachDocument(std::move(loader), options);
    }
    if (sceneType == scene::kBlendTestType) {
        auto loader = std::make_unique<BlendTestLoader>();
        loader->setPatternMaterialBase(options.patternMaterialBase);
        return attachDocument(std::move(loader), options);
    }
    if (sceneType == scene::kDisplacementTestType) {
        return attachDocument(std::make_unique<DisplacementTestLoader>(),
                              options);
    }
    if (sceneType == scene::kVisibilityTestType) {
        return attachDocument(std::make_unique<VisibilityTestLoader>(),
                              options);
    }
    if (sceneType == scene::kLightingTestType) {
        return attachDocument(std::make_unique<LightingTestLoader>(), options);
    }
    if (sceneType == scene::kDesertType) {
        auto loader = std::make_unique<DesertLoader>(options.foliage,
                                                     options.plantCache);
        return attachDocument(std::move(loader), options);
    }
    if (sceneType == scene::kSurfaceMappingTestType) {
        auto loader = std::make_unique<SurfaceMappingTestLoader>();
        loader->setMaterialBrushes(options.testMaterialBrushes);
        return attachDocument(std::move(loader), options);
    }
    if (sceneType == scene::kSdfMaterialTestType) {
        return attachDocument(std::make_unique<SdfMaterialTestLoader>(),
                              options);
    }
    if (sceneType == scene::kRealismTestType) {
        return attachDocument(std::make_unique<RealismTestLoader>(), options);
    }
    if (sceneType == scene::kProceduralTextureLabType) {
        return attachDocument(
            std::make_unique<ProceduralTextureLabLoader>(options.labViewer),
            options);
    }
    if (sceneType == scene::kWallDestructionType) {
        return attachDocument(std::make_unique<WallDestructionLoader>(),
                              options);
    }
    if (sceneType == scene::kSurfaceEffectsLabType) {
        return attachDocument(std::make_unique<SurfaceEffectsLabLoader>(),
                              options);
    }
    if (sceneType == scene::kBrickTextCinematicType) {
        return attachDocument(std::make_unique<BrickTextCinematicLoader>(),
                              options);
    }
    if (sceneType == scene::kProceduralBiomeTextType) {
        return attachDocument(std::make_unique<ProceduralBiomeTextLoader>(),
                              options);
    }
    return nullptr;
}
