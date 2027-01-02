#include "src/world/scenes/document/SceneDocumentScene.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/core/math/geometry/BoundingSphere.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/core/types/BrushIndex.hpp"
#include "src/core/types/SecondarySdfPattern.hpp"
#include "src/core/types/TestShape.hpp"
#include "src/geometry/brushes/brush/NormalBrush.hpp"
#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/geometry/materials/SceneMaterialTable.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/Simplifier.hpp"
#include "src/geometry/procedural/lab/LabViewerSettings.hpp"
#include "src/geometry/sdf/composition/CompositeBrush.hpp"
#include "src/geometry/sdf/composition/CompositeBrushCompiler.hpp"
#include "src/geometry/sdf/composition/CompositeBrushSdf.hpp"
#include "src/geometry/sdf/composition/CompositeOperationType.hpp"
#include "src/geometry/sdf/composition/CompositePrimitive.hpp"
#include "src/geometry/sdf/composition/IntersectionParameters.hpp"
#include "src/geometry/sdf/composition/SmoothOperationParameters.hpp"
#include "src/geometry/sdf/composition/UnionParameters.hpp"
#include "src/geometry/sdf/effects/PerlinDistortDistanceEffect.hpp"
#include "src/geometry/sdf/effects/RockChopDistanceEffect.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/sdf/operations/DeleteSignedDistanceOperation.hpp"
#include "src/geometry/sdf/operations/IntersectedDistanceFunction.hpp"
#include "src/geometry/sdf/operations/PaintSignedDistanceOperation.hpp"
#include "src/geometry/sdf/operations/SubtractedDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/HeightMapDistanceFunction.hpp"
#include "src/core/math/HeightMap.hpp"
#include "src/world/wildlife/ground/WildlifeAnalyticTerrain.hpp"
#include "src/world/wildlife/ground/WildlifeTerrainShape.hpp"
#include "src/world/wildlife/ground/WildlifeTerrainPatchProvider.hpp"
#include "src/geometry/sdf/primitives/CapsuleDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/CylinderDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/PyramidDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/RoundedBoxDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/SphereDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/TaperedCapsuleDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/TorusDistanceFunction.hpp"
#include "src/geometry/text/TextObject.hpp"
#include "src/world/scenes/LoadOptions.hpp"
#include "src/world/scenes/MusicScene.hpp"
#include "src/world/scenes/SceneCameraPose.hpp"
#include "src/world/scenes/SceneType.hpp"
#include "src/world/scenes/TestObjectCatalog.hpp"
#include "src/world/scenes/TestScene.hpp"
#include "src/world/scenes/components/DesertBiome.hpp"
#include "src/world/civilizations/ArchitectureLabRecipe.hpp"
#include "src/world/civilizations/ArchitectureLabScene.hpp"
#include "src/world/civilizations/ReligiousLabRecipe.hpp"
#include "src/world/civilizations/ReligiousLabScene.hpp"
#include "src/world/civilizations/GardenLabRecipe.hpp"
#include "src/world/civilizations/GardenLabScene.hpp"
#include "src/world/civilizations/AgricultureLabRecipe.hpp"
#include "src/world/civilizations/AgricultureLabScene.hpp"
#include "src/world/civilizations/BuildingPlacementScene.hpp"
#include "src/world/civilizations/BuildingMultiRootStamper.hpp"
#include "src/world/civilizations/BuildingRootTarget.hpp"
#include "src/world/civilizations/BuildingTypologyRegistry.hpp"
#include "src/world/civilizations/BuildingTypologyResolver.hpp"
#include "src/world/civilizations/SettlementArea.hpp"
#include "src/world/civilizations/SettlementBlock.hpp"
#include "src/world/civilizations/SettlementLayoutConfig.hpp"
#include "src/world/civilizations/SettlementLayoutPlanner.hpp"
#include "src/world/civilizations/SettlementLayoutRequest.hpp"
#include "src/world/civilizations/SettlementLayoutResult.hpp"
#include "src/world/history/HistoricalDatabase.hpp"
#include "src/world/scenes/components/HeightmapIslandTerrain.hpp"
#include "src/world/scenes/components/WaterEnvironmentsScene.hpp"
#include "src/world/scenes/components/LisbonTerrain.hpp"
#include "src/world/scenes/components/MadeiraCinematicScene.hpp"
#include "src/world/scenes/components/MadeiraTerrain.hpp"
#include "src/world/scenes/components/TreeLabValidationScene.hpp"
#include "src/world/scenes/components/MoonTerrainScene.hpp"
#include "src/world/scenes/components/EarthGlobalScene.hpp"
#include "src/world/planetary/MoonTerrainSdf.hpp"
#include "src/world/planetary/EarthTerrainSdf.hpp"
#include "src/core/animation/PlanetaryTrajectoryKey.hpp"
#include "src/world/scenes/components/OpenWorldTerrain.hpp"
#include "src/world/scenes/document/SceneDocumentCamera.hpp"
#include "src/core/io/DocumentJson.hpp"
#include "src/world/scenes/program/SceneProgramScene.hpp"
#include "src/world/trees/foliage/FoliageTreeFamily.hpp"
#include "src/world/trees/LayerFoliage.hpp"

namespace {

using Handler = Octree::OctreeNodeDataHandler;

SceneCameraPose poseFromDocument(const SceneDocumentCamera& camera) {
    if (!camera.valid) return {};
    SceneCameraPose pose = makeSceneCameraPose(
        camera.position, camera.yawDeg, camera.pitchDeg, camera.rollDeg);
    pose.farPlane = camera.farPlane;
    return pose;
}

bool readVec3Member(const geojson::Value& obj, const char* key,
                    glm::vec3& out) {
    return documentJsonReadVec3(documentJsonMember(obj, key), out);
}

bool readConfigBool(const SceneDocument* document, const char* key,
                    bool fallback) {
    if (!document) return fallback;
    bool value = fallback;
    if (document->configMember(key) &&
        documentJsonReadBool(document->sceneConfiguration, key, value))
        return value;
    return fallback;
}

double readConfigNumber(const SceneDocument* document, const char* key,
                        double fallback) {
    if (!document) return fallback;
    double value = fallback;
    if (documentJsonReadNumber(document->sceneConfiguration, key, value))
        return value;
    return fallback;
}

int visibilityAlphaMaterialIndex() {
    const std::vector<SceneTextureTriple> triples = sceneTextureTriples();
    if (!triples.empty() &&
        triples.back().albedo.find("VisibilityTest/") != std::string::npos) {
        return static_cast<int>(triples.size()) - 1;
    }
    return -1;
}

int terrainBrushFromDocument(const SceneDocument& document, int fallback) {
    const geojson::Value* brush = document.configMember("terrainBrush");
    if (!brush || !brush->isObject()) return fallback;
    std::string kind;
    documentJsonReadString(*brush, "kind", kind);
    double number = 0.0;
    if (kind == "land" || kind == "land-brush" || kind == "landbrush")
        return -1;
    if (documentJsonReadNumber(*brush, "index", number))
        return static_cast<int>(std::llround(number));
    if (documentJsonReadNumber(*brush, "base", number)) {
        const int base = static_cast<int>(std::llround(number));
        if (kind == "procedural" || kind == "procedural-brush" ||
            kind == "proceduralbrush")
            return makeProceduralBrush(base);
        return base;
    }
    return fallback;
}

int layerIndexFromObject(const geojson::Value& object,
                         const std::vector<SceneContentBuilder::SceneLayerInfo>& layers,
                         int fallback = 0) {
    if (const geojson::Value* layer = documentJsonMember(object, "layer")) {
        if (documentJsonIsFiniteNumber(*layer))
            return static_cast<int>(std::llround(layer->number));
        if (layer->type == geojson::Value::Type::String) {
            for (size_t i = 0; i < layers.size(); ++i)
                if (layers[i].name == layer->string)
                    return static_cast<int>(i);
        }
    }
    if (const geojson::Value* layer = documentJsonMember(object, "layerIndex")) {
        if (documentJsonIsFiniteNumber(*layer))
            return static_cast<int>(std::llround(layer->number));
    }
    return fallback;
}


geojson::Value hookNum(double value) {
    geojson::Value v;
    v.type = geojson::Value::Type::Number;
    v.number = value;
    return v;
}

geojson::Value hookStr(const std::string& value) {
    geojson::Value v;
    v.type = geojson::Value::Type::String;
    v.string = value;
    return v;
}

geojson::Value hookBool(bool value) {
    geojson::Value v;
    v.type = geojson::Value::Type::Bool;
    v.boolean = value;
    return v;
}

geojson::Value hookVec3(const glm::vec3& v) {
    geojson::Value out;
    out.type = geojson::Value::Type::Array;
    out.array.push_back(hookNum(v.x));
    out.array.push_back(hookNum(v.y));
    out.array.push_back(hookNum(v.z));
    return out;
}

bool readBoundary(const geojson::Value* node,
                  std::vector<glm::dvec2>& out) {
    out.clear();
    if (!node || !node->isArray()) return false;
    for (const geojson::Value& p : node->array) {
        if (!p.isArray() || p.array.size() < 2 ||
            p.array[0].type != geojson::Value::Type::Number ||
            p.array[1].type != geojson::Value::Type::Number)
            return false;
        out.emplace_back(p.array[0].number, p.array[1].number);
    }
    return !out.empty();
}

bool runSettlementLayoutHook(
    const SceneDocument& doc, SceneContentBuilder& component,
    const std::vector<SceneContentBuilder::SceneLayerInfo>& layers,
    std::vector<Octree*>& octrees,
    std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
    std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers,
    std::string& error) {
    const geojson::Value* cfg = doc.configObject("settlementLayout");
    if (!cfg || !cfg->isObject()) return true;
    bool enabled = true;
    if (documentJsonReadBool(*cfg, "enabled", enabled) && !enabled)
        return true;
    auto fail = [&](const std::string& message) {
        error = "settlementLayout: " + message;
        std::cerr << "[SettlementLayout] FAIL: " << error << std::endl;
        return false;
    };
    const geojson::Value* areaNode = documentJsonMember(*cfg, "area");
    const geojson::Value* configNode = documentJsonMember(*cfg, "config");
    if (!areaNode || !areaNode->isObject() || !configNode ||
        !configNode->isObject())
        return fail("sceneConfiguration.settlementLayout requires area and "
                    "config objects");
    SettlementLayoutRequest request;
    if (!request.area.fromJson(*areaNode))
        return fail("invalid settlement area JSON");
    if (!request.config.fromJson(*configNode))
        return fail("invalid settlement config JSON");
    if (const geojson::Value* blocksNode =
            documentJsonMember(*cfg, "suppliedBlocks");
        blocksNode && blocksNode->isArray()) {
        for (const geojson::Value& entry : blocksNode->array) {
            if (!entry.isObject()) return fail("suppliedBlocks entry invalid");
            SettlementBlock block;
            documentJsonReadString(entry, "id", block.id);
            documentJsonReadBool(entry, "openEnded", block.openEnded);
            const geojson::Value* boundary =
                documentJsonMember(entry, "boundary");
            if (!readBoundary(boundary, block.boundary))
                return fail("supplied block boundary missing/invalid");
            request.suppliedBlocks.push_back(std::move(block));
        }
    }
    if (const geojson::Value* budgetNode =
            documentJsonMember(*cfg, "rootBudget");
        budgetNode && budgetNode->isObject()) {
        double value = 0.0;
        if (documentJsonReadNumber(*budgetNode, "maxRootLengthMeters", value) &&
            value >= 0.0)
            request.rootBudget.maxRootLengthMeters =
                static_cast<float>(value);
        if (documentJsonReadNumber(*budgetNode, "maxEstimatedNodes", value) &&
            value >= 0.0)
            request.rootBudget.maxEstimatedNodes =
                static_cast<std::uint64_t>(value);
        if (documentJsonReadNumber(*budgetNode, "maxEstimatedBytes", value) &&
            value >= 0.0)
            request.rootBudget.maxEstimatedBytes =
                static_cast<std::uint64_t>(value);
    }
    const auto environmentField = component.environmentField();
    const auto roadNetwork = component.linearFeatureNetwork();
    request.environmentField = environmentField.get();
    request.roadNetwork = roadNetwork.get();

    HistoricalDatabase db;
    std::string dbError;
    if (!HistoricalDatabase::loadBuiltin(db, &dbError))
        return fail("failed to load historical database: " + dbError);
    BuildingTypologyRegistry registry =
        BuildingTypologyRegistry::fromDatabase(db);
    std::string registryError;
    if (!registry.validate(db, &registryError))
        return fail("building typology registry invalid: " + registryError);
    BuildingTypologyResolver resolver(db, registry);

    const auto planStart = std::chrono::steady_clock::now();
    SettlementLayoutResult layout =
        SettlementLayoutPlanner::plan(request, db, registry, resolver);
    const double planMs =
        std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - planStart)
            .count();
    std::cout << "[SettlementLayout] plan success="
              << (layout.success ? "true" : "false")
              << " fronts=" << layout.streetFronts.size()
              << " blocks=" << layout.blocks.size()
              << " plots=" << layout.plots.size()
              << " sites=" << layout.sites.size()
              << " accepted=" << layout.acceptedSiteCount
              << " rejected=" << layout.rejectedSiteCount
              << " buildings=" << layout.buildingCount
              << " roots=" << layout.rootGroups.size()
              << " rootPreflight="
              << (layout.rootPreflightSucceeded ? "true" : "false")
              << " planMs=" << planMs
              << " streetFrontCount=" << layout.streetFronts.size()
              << " roadFeatureCount="
              << (roadNetwork ? roadNetwork->featureCount() : 0)
              << " terrainField="
              << (environmentField && environmentField->valid() ? "valid"
                                                                 : "missing")
              << std::endl;
    for (const SettlementLayoutDiagnostic& diagnostic : layout.diagnostics) {
        std::cout << "[SettlementLayout] diagnostic "
                  << (diagnostic.isError()
                          ? "error"
                          : (diagnostic.isWarning() ? "warning" : "info"))
                  << " " << diagnostic.code << " [" << diagnostic.subject
                  << "] " << diagnostic.message << std::endl;
    }
    std::cout << "[SettlementLayout] manifest="
              << documentJsonString(layout.toJson()) << std::endl;
    if (!layout.success)
        return fail("planner rejected input (see diagnostics)");
    if (!layout.rootPreflightSucceeded)
        return fail("root preflight failed (see diagnostics)");
    if (layout.rootGroups.empty()) {
        std::cout << "[SettlementLayout] stamp skipped: no root groups"
                  << std::endl;
        return true;
    }
    std::map<std::string, std::size_t> layerIndices;
    for (std::size_t i = 0; i < layers.size(); ++i)
        layerIndices[layers[i].name] = i;
    std::vector<BuildingRootTarget> targets;
    std::set<const Octree*> usedTrees;
    for (const BuildingRootGroup& group : layout.rootGroups) {
        auto found = layerIndices.find(group.layerId);
        if (found == layerIndices.end())
            return fail("root group '" + group.rootId +
                        "' references unknown scene layer '" + group.layerId +
                        "'");
        const std::size_t index = found->second;
        if (index >= octrees.size() || !octrees[index])
            return fail("layer '" + group.layerId + "' has no octree");
        if (!usedTrees.insert(octrees[index]).second)
            return fail("root groups share octree '" + group.layerId + "'");
        BuildingRootTarget target;
        target.rootId = group.rootId;
        target.layerId = group.layerId;
        target.octree = octrees[index];
        if (index < updateHandlers.size())
            target.updateHandler = updateHandlers[index];
        if (index < deleteHandlers.size())
            target.deleteHandler = deleteHandlers[index];
        targets.push_back(std::move(target));
    }
    const auto stampStart = std::chrono::steady_clock::now();
    BuildingMultiRootStampResult stamp =
        BuildingMultiRootStamper::stamp(layout.rootGroups, targets);
    const double stampMs =
        std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - stampStart)
            .count();
    geojson::Value stampJson;
    stampJson.type = geojson::Value::Type::Object;
    documentJsonSetMember(stampJson, "success", hookBool(stamp.success));
    documentJsonSetMember(stampJson, "preflightSucceeded",
                          hookBool(stamp.preflightSucceeded));
    documentJsonSetMember(stampJson, "anyTargetMutated",
                          hookBool(stamp.anyTargetMutated));
    documentJsonSetMember(stampJson, "stampMs", hookNum(stampMs));
    geojson::Value rootsJson;
    rootsJson.type = geojson::Value::Type::Array;
    for (std::size_t ri = 0; ri < stamp.roots.size(); ++ri) {
        const BuildingRootStampResult& root = stamp.roots[ri];
        geojson::Value r;
        r.type = geojson::Value::Type::Object;
        documentJsonSetMember(r, "rootId", hookStr(root.rootId));
        documentJsonSetMember(r, "layerId", hookStr(root.layerId));
        documentJsonSetMember(r, "success", hookBool(root.success));
        documentJsonSetMember(r, "preflightSucceeded",
                              hookBool(root.preflightSucceeded));
        documentJsonSetMember(r, "targetMutated",
                              hookBool(root.targetMutated));
        documentJsonSetMember(r, "stampedItemCount",
                              hookNum(static_cast<double>(
                                  root.stampedItemCount)));
        documentJsonSetMember(r, "rootMin", hookVec3(root.rootMin));
        documentJsonSetMember(r, "rootLength", hookNum(root.rootLength));
        documentJsonSetMember(r, "boundsMin",
                              hookVec3(glm::vec3(root.aggregateBounds.min)));
        documentJsonSetMember(r, "boundsMax",
                              hookVec3(glm::vec3(root.aggregateBounds.max)));
        geojson::Value estimate;
        estimate.type = geojson::Value::Type::Object;
        documentJsonSetMember(estimate, "minTile",
                              hookNum(root.costEstimate.minTile));
        documentJsonSetMember(estimate, "maxDepth",
                              hookNum(root.costEstimate.maxDepth));
        documentJsonSetMember(estimate, "modelCount",
                              hookNum(root.costEstimate.modelCount));
        documentJsonSetMember(estimate, "totalOperations",
                              hookNum(root.costEstimate.totalOperations));
        documentJsonSetMember(
            estimate, "worstCaseNodesUpperBound",
            hookNum(static_cast<double>(
                root.costEstimate.worstCaseNodesUpperBound)));
        documentJsonSetMember(
            estimate, "estimatedBytesUpperBound",
            hookNum(static_cast<double>(
                root.costEstimate.estimatedBytesUpperBound)));
        documentJsonSetMember(r, "costEstimate", std::move(estimate));
        if (ri < targets.size() && targets[ri].octree) {
            const Octree& tree = *targets[ri].octree;
            const OctreeMemoryStats stats = tree.memoryStats();
            documentJsonSetMember(r, "octreeMin", hookVec3(tree.getMin()));
            documentJsonSetMember(r, "octreeLength",
                                  hookNum(tree.getLengthX()));
            documentJsonSetMember(r, "nodeLive",
                                  hookNum(static_cast<double>(stats.nodeLive)));
            documentJsonSetMember(
                r, "reservedBytes",
                hookNum(static_cast<double>(stats.reservedBytes)));
            documentJsonSetMember(
                r, "usedBytes",
                hookNum(static_cast<double>(stats.usedBytes)));
        }
        geojson::Value items;
        items.type = geojson::Value::Type::Array;
        for (const BuildingStampItemResult& item : root.items) {
            geojson::Value it;
            it.type = geojson::Value::Type::Object;
            documentJsonSetMember(it, "siteId", hookStr(item.siteId));
            documentJsonSetMember(it, "preflightOk",
                                  hookBool(item.preflightOk));
            documentJsonSetMember(it, "stamped",
                                  hookBool(item.stamped));
            items.array.push_back(std::move(it));
        }
        documentJsonSetMember(r, "items", std::move(items));
        rootsJson.array.push_back(std::move(r));
    }
    documentJsonSetMember(stampJson, "roots", std::move(rootsJson));
    std::cout << "[SettlementLayout] stamp="
              << documentJsonString(stampJson) << std::endl;
    std::cout << "[SettlementLayout] stamped roots=" << stamp.roots.size()
              << " success=" << (stamp.success ? "true" : "false")
              << " stampMs=" << stampMs << std::endl;
    if (!stamp.success)
        return fail("multi-root stamping failed (see stamp diagnostics)");
    return true;
}

} // namespace

struct SceneDocumentScene::Impl {
    scene::LoadOptions options;
    const SceneDocument* document = nullptr;
    std::vector<SceneContentBuilder::SceneLayerInfo> layers;
    std::vector<Octree*> octrees;
    std::vector<Handler> updateHandlers;
    std::vector<Handler> deleteHandlers;
    std::string error;

    std::unique_ptr<SceneProgramScene> program;
    std::unique_ptr<HeightmapIslandTerrain> heightmap;
    std::unique_ptr<OpenWorldTerrain> openWorld;
    std::unique_ptr<LisbonTerrain> lisbon;
    std::unique_ptr<MadeiraTerrain> madeira;
    std::unique_ptr<MadeiraCinematicScene> madeiraCinematic;
    std::unique_ptr<TreeLabValidationScene> treeLabValidation;
    std::unique_ptr<DesertBiome> desert;
    std::unique_ptr<ArchitectureLabScene> architectureLab;
    std::unique_ptr<ReligiousLabScene> religiousLab;
    std::unique_ptr<GardenLabScene> gardenLab;
    std::unique_ptr<AgricultureLabScene> agricultureLab;
    std::unique_ptr<BuildingPlacementScene> buildingPlacement;
    std::unique_ptr<MoonTerrainScene> moonTerrain;
    std::unique_ptr<EarthGlobalScene> earthGlobalScene;
    SceneContentBuilder* activeComponent = nullptr;

    // Test scene foliage binding.
    std::shared_ptr<LayerFoliage> testTreeFoliage;
    bool testTreeShape = false;

    void ensureComponent(const SceneDocument* doc,
                         const std::string& kind,
                         std::shared_ptr<const SceneDocument> sharedDoc) {
        if (document == doc && (program || heightmap || openWorld || lisbon ||
                                madeira || madeiraCinematic ||
                                treeLabValidation || desert || architectureLab ||
                                religiousLab || gardenLab || agricultureLab ||
                                buildingPlacement || moonTerrain || earthGlobalScene))
            return;
        document = doc;
        program.reset();
        heightmap.reset();
        openWorld.reset();
        lisbon.reset();
        madeira.reset();
        madeiraCinematic.reset();
        treeLabValidation.reset();
        desert.reset();
        architectureLab.reset();
        religiousLab.reset();
        gardenLab.reset();
        agricultureLab.reset();
        buildingPlacement.reset();
        moonTerrain.reset();
        earthGlobalScene.reset();
        activeComponent = nullptr;
        if (!doc) return;
        if (doc->configObject("program") ||
            (doc->configBool("modelPrograms", false) &&
             doc->configMember("models") != nullptr)) {
            program = std::make_unique<SceneProgramScene>();
            if (sharedDoc) program->setSceneDocument(sharedDoc);
            activeComponent = program.get();
            return;
        }
        if (kind == "heightmap-island") {
            heightmap = std::make_unique<HeightmapIslandTerrain>(options.settings);
            if (sharedDoc) heightmap->setSceneDocument(sharedDoc);
            activeComponent = heightmap.get();
        } else if (kind == "open-world" || kind == "dynamic-materials") {
            openWorld = std::make_unique<OpenWorldTerrain>(
                options.foliage, options.treeCache,
                options.worldGenerationCache);
            if (sharedDoc) openWorld->setSceneDocument(sharedDoc);
            if (kind == "dynamic-materials") {
                OpenWorldTerrainSettings terrain =
                    OpenWorldTerrain::defaultTerrainSettings();
                terrain.readConfiguration(doc->terrainConfiguration);
                openWorld->setTerrainSettings(terrain);
                openWorld->setTerrainBrushIndex(terrainBrushFromDocument(
                    *doc, makeProceduralBrush(LAND_BRUSH_INDEX)));
            } else {
                OpenWorldTerrainSettings terrain = options.openWorldTerrain;
                if (const geojson::Value* cfg = documentJsonMember(
                        doc->terrainConfiguration, "algorithm");
                    !cfg) {
                    // Document terrainConfiguration may override the tab
                    // snapshot when present.
                    OpenWorldTerrainSettings docTerrain;
                    docTerrain.readConfiguration(doc->terrainConfiguration);
                    if (doc->terrainConfiguration.isObject() &&
                        !doc->terrainConfiguration.object.empty())
                        terrain = docTerrain;
                }
                openWorld->setTerrainSettings(terrain);
                openWorld->setTerrainBrushIndex(
                    terrainBrushFromDocument(*doc, -1));
            }
            activeComponent = openWorld.get();
        } else if (kind == "satellite-dem") {
            std::string site;
            documentJsonReadString(doc->sceneConfiguration, "site", site);
            const bool madeiraScene =
                doc->sceneType == "madeira" ||
                doc->sceneType == scene::kMadeiraRiverCinematicType ||
                site == "Madeira";
            if (madeiraScene &&
                doc->sceneType == scene::kMadeiraRiverCinematicType) {
                madeiraCinematic = std::make_unique<MadeiraCinematicScene>(
                    options.foliage, options.treeCache);
                if (sharedDoc) madeiraCinematic->setSceneDocument(sharedDoc);
                activeComponent = madeiraCinematic.get();
            } else if (madeiraScene) {
                madeira = std::make_unique<MadeiraTerrain>(
                    options.foliage, options.treeCache);
                if (sharedDoc) madeira->setSceneDocument(sharedDoc);
                activeComponent = madeira.get();
            } else {
                lisbon = std::make_unique<LisbonTerrain>(
                    options.foliage, options.treeCache);
                if (sharedDoc) lisbon->setSceneDocument(sharedDoc);
                activeComponent = lisbon.get();
            }
        } else if (kind == TreeLabValidationScene::kSceneKind) {
            treeLabValidation = std::make_unique<TreeLabValidationScene>(
                options.foliage, options.treeCache);
            if (sharedDoc) treeLabValidation->setSceneDocument(sharedDoc);
            activeComponent = treeLabValidation.get();
        } else if (kind == "desert") {
            desert = std::make_unique<DesertBiome>(
                options.foliage, options.plantCache);
            if (sharedDoc) desert->setSceneDocument(sharedDoc);
            activeComponent = desert.get();
        } else if (kind == ArchitectureLabRecipe::kSceneKind) {
            architectureLab = std::make_unique<ArchitectureLabScene>();
            if (sharedDoc) architectureLab->setSceneDocument(sharedDoc);
            activeComponent = architectureLab.get();
        } else if (kind == ReligiousLabRecipe::kSceneKind) {
            religiousLab = std::make_unique<ReligiousLabScene>();
            if (sharedDoc) religiousLab->setSceneDocument(sharedDoc);
            activeComponent = religiousLab.get();
        } else if (kind == GardenLabRecipe::kSceneKind) {
            gardenLab = std::make_unique<GardenLabScene>();
            if (sharedDoc) gardenLab->setSceneDocument(sharedDoc);
            activeComponent = gardenLab.get();
        } else if (kind == AgricultureLabRecipe::kSceneKind) {
            agricultureLab = std::make_unique<AgricultureLabScene>();
            if (sharedDoc) agricultureLab->setSceneDocument(sharedDoc);
            activeComponent = agricultureLab.get();
        } else if (kind == "building-placement") {
            buildingPlacement = std::make_unique<BuildingPlacementScene>();
            if (sharedDoc) buildingPlacement->setSceneDocument(sharedDoc);
            activeComponent = buildingPlacement.get();
        } else if (kind == "moon-terrain") {
            moonTerrain = std::make_unique<MoonTerrainScene>(options);
            if (sharedDoc) moonTerrain->setSceneDocument(sharedDoc);
            activeComponent = moonTerrain.get();
        } else if (kind == "earth-global") {
            earthGlobalScene = std::make_unique<EarthGlobalScene>(options);
            if (sharedDoc) earthGlobalScene->setSceneDocument(sharedDoc);
            activeComponent = earthGlobalScene.get();
        }
    }

    bool applyBrush(const geojson::Value& object, const SceneDocument* doc,
                    const std::string& sceneKind,
                    std::unique_ptr<BrushPainter>& brushOut) {
        auto makeSimple = [&](int index) {
            if (index < 0) index = 7;
            brushOut = std::make_unique<SimpleBrush>(index);
        };
        if (const geojson::Value* brushNode = documentJsonMember(object, "brush")) {
            if (brushNode->isObject()) {
                std::string kind;
                documentJsonReadString(*brushNode, "kind", kind);
                double number = 0.0;
                if (kind == "testDefault") {
                    int index = 7;
                    if (options.testMaterialBrushes[0] != kNoTestMaterialOverride)
                        index = options.testMaterialBrushes[0];
                    else if (doc) {
                        double configured = 7.0;
                        if (documentJsonReadNumber(doc->sceneConfiguration,
                                                "defaultMaterialBrush",
                                                configured))
                            index = static_cast<int>(std::llround(configured));
                    }
                    makeSimple(index);
                    return true;
                }
                if (kind == "alpha") {
                    const int alpha = visibilityAlphaMaterialIndex();
                    makeSimple(alpha >= 0 ? alpha : 7);
                    return true;
                }
                if (kind == "normal") {
                    brushOut = std::make_unique<NormalBrush>(
                        0, glm::vec3(0.5f, 0.5f, 0.5f));
                    return true;
                }
                if (kind == "procedural") {
                    if (documentJsonReadNumber(*brushNode, "base", number)) {
                        glm::vec3 hsv(0.0f, 0.5f, 0.5f);
                        if (const geojson::Value* hsvNode =
                                documentJsonMember(*brushNode, "hsv"))
                            (void)documentJsonReadVec3(hsvNode, hsv);
                        brushOut = std::make_unique<SimpleBrush>(
                            makeProceduralBrush(static_cast<int>(std::llround(number))),
                            hsv);
                    } else {
                        makeSimple(7);
                    }
                    return true;
                }
                if (kind == "lab") {
                    brushOut = std::make_unique<SimpleBrush>(makeLabBrush());
                    return true;
                }
                if (kind == "pattern") {
                    const int slot = documentJsonReadNumber(*brushNode, "slot", number)
                        ? static_cast<int>(std::llround(number)) : 0;
                    makeSimple(static_cast<int>(options.patternMaterialBase) + slot);
                    return true;
                }
                if (kind == "slot") {
                    double base = 0.0;
                    documentJsonReadNumber(*brushNode, "materialBase", base);
                    if (number == 0.0)
                        documentJsonReadNumber(*brushNode, "slot", number);
                    makeSimple(static_cast<int>(std::llround(base + number)));
                    return true;
                }
                if (documentJsonReadNumber(*brushNode, "index", number)) {
                    makeSimple(static_cast<int>(std::llround(number)));
                    return true;
                }
            } else if (documentJsonIsFiniteNumber(*brushNode)) {
                makeSimple(static_cast<int>(std::llround(brushNode->number)));
                return true;
            }
        }
        double number = 0.0;
        if (documentJsonReadNumber(object, "materialSlot", number)) {
            double base = 0.0;
            if (doc &&
                documentJsonReadNumber(doc->sceneConfiguration, "materialBase",
                                    base)) {
                makeSimple(static_cast<int>(std::llround(base + number)));
                return true;
            }
            if (sceneKind == "music-capsules" || sceneKind == "blend-test" ||
                sceneKind == "pattern-test") {
                if (documentJsonReadNumber(object, "pattern", number)) {
                    const int count = std::max(1, static_cast<int>(
                        std::llround(readConfigNumber(doc, "patternSlotCount", 9.0))));
                    const int slot = (static_cast<int>(std::llround(number)) - 1) %
                                     count;
                    if (slot < 0) {}
                    makeSimple(static_cast<int>(options.patternMaterialBase) +
                               (slot < 0 ? slot + count : slot));
                    return true;
                }
                makeSimple(static_cast<int>(options.patternMaterialBase) +
                           static_cast<int>(std::llround(number)));
                return true;
            }
            makeSimple(static_cast<int>(std::llround(base + number)));
            return true;
        }
        if (documentJsonReadNumber(object, "pattern", number)) {
            const int count = std::max(1, static_cast<int>(
                std::llround(readConfigNumber(doc, "patternSlotCount", 9.0))));
            int slot = (static_cast<int>(std::llround(number)) - 1) % count;
            if (slot < 0) slot += count;
            makeSimple(static_cast<int>(options.patternMaterialBase) + slot);
            return true;
        }
        if (documentJsonReadNumber(object, "materialBase", number)) {
            const bool procedural =
                readConfigBool(doc, "proceduralMaterials", false) ||
                std::getenv("VULKAN_REALISM_PROCEDURAL") != nullptr;
            const int base = static_cast<int>(std::llround(number));
            if (procedural)
                brushOut = std::make_unique<SimpleBrush>(makeProceduralBrush(base));
            else
                brushOut = std::make_unique<SimpleBrush>(base);
            return true;
        }
        makeSimple(7);
        return true;
    }

    bool stampObject(const geojson::Value& object, Octree* defaultTree,
                     Octree* waterTree);

    bool stampObjects(const std::vector<geojson::Value>& objects,
                      const SceneDocument* doc, const std::string& sceneKind) {
        if (octrees.empty() || !octrees[0]) {
            error = "no octree layers provided";
            return false;
        }
        const float rootHalf = static_cast<float>(
            readConfigNumber(doc, "rootHalfExtent", 512.0));
        if (rootHalf <= 0.0f) {
            error = "rootHalfExtent must be positive";
            return false;
        }
        // Determine the layers targeted by the objects so unused base layers
        // can be cleared rather than published as all-INFINITY roots.
        std::vector<bool> used(octrees.size(), false);
        auto targetLayer = [&](const geojson::Value& obj) {
            const int index = layerIndexFromObject(obj, layers, 0);
            return index >= 0 && static_cast<size_t>(index) < octrees.size()
                ? index : 0;
        };
        for (const geojson::Value& obj : objects)
            if (obj.isObject()) used[static_cast<size_t>(targetLayer(obj))] = true;
        for (size_t i = 0; i < octrees.size(); ++i) {
            Octree* tree = octrees[i];
            if (!tree) continue;
            tree->setMin(glm::vec3(-rootHalf));
            tree->setLength(2.0f * rootHalf);
            tree->reset();
            if (!used[i] && tree->root) {
                tree->root->setType(SpaceType::Empty);
                tree->root->setBrush(DISCARD_BRUSH_INDEX);
            }
        }
        for (const geojson::Value& obj : objects) {
            if (!obj.isObject()) continue;
            const int index = targetLayer(obj);
            if (index < 0 || static_cast<size_t>(index) >= octrees.size() ||
                !octrees[index]) {
                error = "object targets missing layer " + std::to_string(index);
                return false;
            }
            if (!stampObject(obj, octrees[index],
                             octrees.size() > 1 ? octrees[1] : nullptr)) {
                if (error.empty()) error = "object stamp failed";
                return false;
            }
        }
        return true;
    }

    bool loadTestScene(Octree* opaque, Handler& update, Handler& remove);
    bool loadLabScene(Octree* opaque, Handler& update, Handler& remove);
};

// Generic document object stamping. Shape records are data authored in the
// `.vkscene`; this interpreter only maps them to the engine SDF primitives.
bool SceneDocumentScene::Impl::stampObject(const geojson::Value& object,
                                           Octree* defaultTree,
                                           Octree* waterTree) {
    (void)waterTree;
    if (!defaultTree) return false;
    std::string shapeName;
    if (!documentJsonReadString(object, "shape", shapeName) ||
        shapeName.empty()) {
        documentJsonReadString(object, "type", shapeName);
    }
    if (shapeName.empty()) {
        error = "object is missing shape";
        return false;
    }
    const bool optionalWater = documentJsonMember(object, "optionalWater") != nullptr &&
        documentJsonMember(object, "optionalWater")->boolean;
    if (optionalWater && std::getenv("VULKAN_VISIBILITY_TEST_WATER") == nullptr &&
        !readConfigBool(document, "optionalWater", false))
        return true;
    const int layerIndex = layerIndexFromObject(object, layers, 0);
    Octree* target = defaultTree;
    if (layerIndex >= 0 && static_cast<size_t>(layerIndex) < octrees.size() &&
        octrees[layerIndex])
        target = octrees[layerIndex];
    Handler update;
    Handler remove;
    if (layerIndex >= 0 && static_cast<size_t>(layerIndex) < updateHandlers.size())
        update = updateHandlers[layerIndex];
    if (layerIndex >= 0 && static_cast<size_t>(layerIndex) < deleteHandlers.size())
        remove = deleteHandlers[layerIndex];

    float tileSize = 8.0f;
    if (const geojson::Value* tile = documentJsonMember(object, "tileSize"))
        if (documentJsonIsFiniteNumber(*tile))
            tileSize = static_cast<float>(tile->number);
    double tileNumber = 0.0;
    if (documentJsonReadNumber(object, "tile", tileNumber))
        tileSize = static_cast<float>(tileNumber);
    double simplifierValue = 0.05;
    documentJsonReadNumber(object, "simplifier", simplifierValue);
    const Simplifier simplifier(static_cast<float>(simplifierValue));
    std::unique_ptr<BrushPainter> brush;
    std::string sceneKind;
    if (document) documentJsonReadString(document->sceneConfiguration, "sceneKind", sceneKind);
    applyBrush(object, document, sceneKind, brush);
    // Real-world texture scale: 1.0 means one triplanar texture cycle per
    // metre. Built-in scenes author painterScale 1.0; Main keeps its
    // historical 0.01 (100 m cycle) inside HeightmapIslandTerrain instead.
    const TriplanarMappingPainter painter(
        glm::vec2(static_cast<float>(readConfigNumber(document, "painterScale", 1.0))));

    glm::vec3 center(0.0f), rotation(0.0f);
    readVec3Member(object, "center", center);
    readVec3Member(object, "rotationDeg", rotation);

    std::vector<std::unique_ptr<SignedDistanceFunction>> owned;
    std::vector<std::unique_ptr<SignedDistanceEffect>> effects;
    std::vector<std::unique_ptr<HeightFunction>> ownedHeightFunctions;
    std::vector<std::unique_ptr<HeightMap>> ownedHeightMaps;
    const SignedDistanceFunction* shapePtr = nullptr;

    if (shapeName == "heightmap") {
        // Diagnostic analytic heightfield rendered through the existing
        // HeightMapDistanceFunction SDF + finite box clip. Used only by the
        // Task 05 terrain validation scene (not a production terrain path).
        glm::vec3 half(1.0f);
        readVec3Member(object, "halfExtents", half);
        std::string terrainShapeName;
        documentJsonReadString(object, "terrainShape", terrainShapeName);
        auto terrain = std::make_unique<WildlifeAnalyticTerrain>();
        if (terrainShapeName == "uphill") terrain->shape = WildlifeTerrainShape::Uphill;
        else if (terrainShapeName == "downhill") terrain->shape = WildlifeTerrainShape::Downhill;
        else if (terrainShapeName == "cross_slope" || terrainShapeName == "cross-slope") terrain->shape = WildlifeTerrainShape::CrossSlope;
        else if (terrainShapeName == "uneven") terrain->shape = WildlifeTerrainShape::Uneven;
        else if (terrainShapeName == "step") terrain->shape = WildlifeTerrainShape::Step;
        else terrain->shape = WildlifeTerrainShape::Flat;
        terrain->originX = center.x;
        terrain->originZ = center.z;
        double number = 0.0;
        if (documentJsonReadNumber(object, "slope", number))
            terrain->slope = static_cast<float>(number);
        else
            terrain->slope = WildlifeTerrainPatchProvider::kSlope;
        if (documentJsonReadNumber(object, "unevenAmplitude", number))
            terrain->unevenAmplitude = static_cast<float>(number);
        else
            terrain->unevenAmplitude = WildlifeTerrainPatchProvider::kUnevenAmplitude;
        if (documentJsonReadNumber(object, "stepHeight", number))
            terrain->stepHeight = static_cast<float>(number);
        else
            terrain->stepHeight = WildlifeTerrainPatchProvider::kStepHeight;
        double heightStep = 0.03;
        documentJsonReadNumber(object, "heightStep", heightStep);
        const float clampHalfX = std::max(0.05f, std::fabs(half.x));
        const float clampHalfY = std::max(0.05f, std::fabs(half.y));
        const float clampHalfZ = std::max(0.05f, std::fabs(half.z));
        const glm::vec3 halfExt(clampHalfX, clampHalfY, clampHalfZ);
        const BoundingBox mapBox(center - halfExt, center + halfExt);
        auto heightFunction = std::move(terrain);
        HeightFunction* heightPtr = heightFunction.get();
        ownedHeightFunctions.push_back(std::move(heightFunction));
        auto heightMap = std::make_unique<HeightMap>(
            *heightPtr, mapBox, static_cast<float>(heightStep));
        HeightMap* heightMapPtr = heightMap.get();
        ownedHeightMaps.push_back(std::move(heightMap));
        auto heightSdf = std::make_unique<HeightMapDistanceFunction>(heightMapPtr);
        const SignedDistanceFunction* heightSdfPtr = heightSdf.get();
        owned.push_back(std::move(heightSdf));
        const Transformation clipModel(halfExt, center, rotation.x, rotation.y,
                                       rotation.z);
        auto clip = std::make_unique<BoxDistanceFunction>(clipModel, tileSize);
        const SignedDistanceFunction* clipPtr = clip.get();
        owned.push_back(std::move(clip));
        auto intersected = std::make_unique<IntersectedDistanceFunction>(
            *heightSdfPtr, *clipPtr);
        shapePtr = intersected.get();
        owned.push_back(std::move(intersected));
    } else if (shapeName == "box") {
        glm::vec3 half(1.0f), mn(0.0f), mx(0.0f);
        if (readVec3Member(object, "min", mn) &&
            readVec3Member(object, "max", mx)) {
            center = 0.5f * (mn + mx);
            half = 0.5f * (mx - mn);
        } else if (!readVec3Member(object, "halfExtents", half)) {
            error = "box object missing halfExtents or min/max";
            return false;
        }
        const Transformation model(glm::max(glm::abs(half), glm::vec3(0.002f)),
                                   center, rotation.x, rotation.y, rotation.z);
        owned.push_back(std::make_unique<BoxDistanceFunction>(model, tileSize));
        shapePtr = owned.back().get();
        double perlinAmplitude = 0.0, perlinFrequency = 0.0;
        double perlinBrightness = 0.0, perlinContrast = 1.0;
        bool hasPerlin = false;
        if (documentJsonReadNumber(object, "perlinAmplitude", perlinAmplitude) &&
            documentJsonReadNumber(object, "perlinFrequency", perlinFrequency)) {
            hasPerlin = true;
            documentJsonReadNumber(object, "perlinBrightness", perlinBrightness);
            documentJsonReadNumber(object, "perlinContrast", perlinContrast);
        }
        glm::vec3 perlinOffset(0.0f);
        readVec3Member(object, "perlinOffset", perlinOffset);
        if (hasPerlin) {
            effects.push_back(std::make_unique<PerlinDistortDistanceEffect>(
                *owned.back(), static_cast<float>(perlinAmplitude),
                static_cast<float>(perlinFrequency), perlinOffset,
                static_cast<float>(perlinBrightness),
                static_cast<float>(perlinContrast), model, tileSize));
            shapePtr = effects.back().get();
        }
    } else if (shapeName == "sphere" || shapeName == "ellipsoid") {
        glm::vec3 radii(1.0f);
        double radius = 0.0;
        if (readVec3Member(object, "radii", radii)) {
        } else if (documentJsonReadNumber(object, "radius", radius) && radius > 0.0) {
            radii = glm::vec3(static_cast<float>(radius));
        } else {
            error = "sphere object missing radius/radii";
            return false;
        }
        const Transformation model(glm::max(glm::abs(radii), glm::vec3(0.01f)),
                                   center, rotation.x, rotation.y, rotation.z);
        owned.push_back(std::make_unique<SphereDistanceFunction>(model, tileSize));
        shapePtr = owned.back().get();
    } else if (shapeName == "capsule") {
        glm::vec3 a, b;
        double radius = 0.0;
        if (!readVec3Member(object, "a", a) || !readVec3Member(object, "b", b) ||
            !documentJsonReadNumber(object, "radius", radius) || radius <= 0.0) {
            error = "capsule object requires a/b/radius";
            return false;
        }
        const Transformation model;
        owned.push_back(std::make_unique<CapsuleDistanceFunction>(
            a, b, static_cast<float>(radius), model, tileSize));
        shapePtr = owned.back().get();
    } else if (shapeName == "taperedCapsule") {
        glm::vec3 a, b;
        double radiusA = 0.0, radiusB = 0.0;
        if (!readVec3Member(object, "a", a) || !readVec3Member(object, "b", b) ||
            !documentJsonReadNumber(object, "radiusA", radiusA) || radiusA < 0.0) {
            error = "taperedCapsule object requires a/b/radiusA";
            return false;
        }
        if (!documentJsonReadNumber(object, "radiusB", radiusB) || radiusB <= 0.0)
            radiusB = radiusA;
        const Transformation model;
        owned.push_back(std::make_unique<TaperedCapsuleDistanceFunction>(
            a, b, static_cast<float>(radiusA), static_cast<float>(radiusB),
            model, tileSize));
        shapePtr = owned.back().get();
    } else if (shapeName == "cylinder") {
        glm::vec3 scale(1.0f);
        if (readVec3Member(object, "halfExtents", scale)) {
            // Lighting-test legacy halfExtents are the raw model scale.
        } else if (readVec3Member(object, "scale", scale)) {
        } else {
            double radius = 0.5, height = 1.0;
            if (documentJsonReadNumber(object, "radius", radius) &&
                documentJsonReadNumber(object, "height", height)) {
                scale = glm::vec3(static_cast<float>(2.0 * radius),
                                  static_cast<float>(0.5 * height),
                                  static_cast<float>(2.0 * radius));
            }
        }
        const Transformation model(scale, center, rotation.x, rotation.y,
                                   rotation.z);
        owned.push_back(std::make_unique<CylinderDistanceFunction>(model, tileSize));
        shapePtr = owned.back().get();
    } else if (shapeName == "torus") {
        glm::vec2 radii(0.60f, 0.18f);
        const geojson::Value* radiiNode = documentJsonMember(object, "normalizedRadii");
        if (!radiiNode) radiiNode = documentJsonMember(object, "radii");
        if (radiiNode && radiiNode->isArray() && radiiNode->array.size() >= 2) {
            radii = glm::vec2(
                static_cast<float>(radiiNode->array[0].number),
                static_cast<float>(radiiNode->array[1].number));
        }
        double radius = 1.0;
        documentJsonReadNumber(object, "radius", radius);
        if (radius <= 0.0) radius = 1.0;
        const Transformation model(glm::vec3(static_cast<float>(radius)),
                                   center, rotation.x, rotation.y, rotation.z);
        owned.push_back(std::make_unique<TorusDistanceFunction>(radii, model,
                                                                tileSize));
        shapePtr = owned.back().get();
    } else if (shapeName == "roundedBox") {
        glm::vec3 half(1.0f);
        readVec3Member(object, "halfExtents", half);
        double corner = 0.0;
        documentJsonReadNumber(object, "cornerRadius", corner);
        const Transformation model(half, center, rotation.x, rotation.y,
                                   rotation.z);
        owned.push_back(std::make_unique<RoundedBoxDistanceFunction>(
            model, static_cast<float>(corner), tileSize));
        shapePtr = owned.back().get();
    } else if (shapeName == "rock") {
        glm::vec3 half(1.0f);
        if (!readVec3Member(object, "halfExtents", half))
            readVec3Member(object, "radii", half);
        const Transformation model(half, center, rotation.x, rotation.y,
                                   rotation.z);
        owned.push_back(std::make_unique<BoxDistanceFunction>(model, tileSize));
        double noiseAmplitude = 12.0, noiseFrequency = 0.018;
        double rockAmplitude = 26.0, rockFrequency = 0.045;
        double rockSmooth = 2.4, rockInset = 0.2;
        int rockCuts = 14;
        documentJsonReadNumber(object, "noiseAmplitude", noiseAmplitude);
        documentJsonReadNumber(object, "noiseFrequency", noiseFrequency);
        documentJsonReadNumber(object, "rockAmplitude", rockAmplitude);
        documentJsonReadNumber(object, "rockFrequency", rockFrequency);
        documentJsonReadNumber(object, "rockSmoothRadius", rockSmooth);
        documentJsonReadNumber(object, "rockInset", rockInset);
        double cuts = rockCuts;
        if (documentJsonReadNumber(object, "rockCuts", cuts))
            rockCuts = static_cast<int>(std::llround(cuts));
        effects.push_back(std::make_unique<PerlinDistortDistanceEffect>(
            *owned.back(), static_cast<float>(noiseAmplitude),
            static_cast<float>(noiseFrequency), glm::vec3(0.0f), 0.0f, 1.0f,
            model, tileSize));
        effects.push_back(std::make_unique<RockChopDistanceEffect>(
            *effects.back(), static_cast<float>(rockAmplitude),
            static_cast<float>(rockFrequency), static_cast<float>(rockSmooth),
            rockCuts, static_cast<float>(rockInset), model, tileSize));
        shapePtr = effects.back().get();
    } else if (shapeName == "csg") {
        CompositeBrush composite;
        const geojson::Value* prims = documentJsonMember(object, "primitives");
        const geojson::Value* ops = documentJsonMember(object, "operations");
        if (!prims || !prims->isArray() || !ops || !ops->isArray()) {
            error = "csg object requires primitives/operations";
            return false;
        }
        for (const geojson::Value& p : prims->array) {
            CompositePrimitive primitive;
            double number = 0.0;
            if (documentJsonReadNumber(p, "sdfType", number))
                primitive.sdfType = static_cast<int>(std::llround(number));
            readVec3Member(p, "translate", primitive.translate);
            readVec3Member(p, "scale", primitive.scale);
            if (readVec3Member(p, "capsuleA", primitive.capsuleA) &&
                readVec3Member(p, "capsuleB", primitive.capsuleB) &&
                documentJsonReadNumber(p, "capsuleRadius", number))
                primitive.capsuleRadius = static_cast<float>(number);
            if (const geojson::Value* tr =
                    documentJsonMember(p, "torusRadii");
                tr && tr->isArray() && tr->array.size() >= 2) {
                primitive.torusRadii = glm::vec2(
                    static_cast<float>(tr->array[0].number),
                    static_cast<float>(tr->array[1].number));
            }
            if (documentJsonReadNumber(p, "materialIndex", number))
                primitive.materialIndex = static_cast<int>(std::llround(number));
            composite.addPrimitive(primitive);
        }
        uint32_t rootOperation = 0;
        bool haveRoot = false;
        for (const geojson::Value& o : ops->array) {
            std::string opName;
            documentJsonReadString(o, "type", opName);
            std::vector<BrushOperand> operands;
            if (const geojson::Value* opsNode = documentJsonMember(o, "operands");
                opsNode && opsNode->isArray()) {
                for (const geojson::Value& operand : opsNode->array) {
                    std::string kind;
                    documentJsonReadString(operand, "kind", kind);
                    double index = 0.0;
                    documentJsonReadNumber(operand, "index", index);
                    if (kind == "primitive")
                        operands.push_back(BrushOperand::primitive(
                            static_cast<uint32_t>(std::llround(index))));
                    else
                        operands.push_back(BrushOperand::operation(
                            static_cast<uint32_t>(std::llround(index))));
                }
            }
            if (operands.size() != 2) continue;
            const std::span<const BrushOperand> operandSpan(operands);
            double smooth = 0.0;
            documentJsonReadNumber(o, "smoothness", smooth);
            if (opName == "smoothUnion") {
                rootOperation = composite.addOperation(
                    CompositeOperationType::SmoothUnion, operandSpan,
                    SmoothOperationParameters{static_cast<float>(smooth)});
                haveRoot = true;
            } else if (opName == "smoothSubtraction") {
                rootOperation = composite.addOperation(
                    CompositeOperationType::SmoothSubtraction, operandSpan,
                    SmoothOperationParameters{static_cast<float>(smooth)});
                haveRoot = true;
            } else if (opName == "intersection") {
                rootOperation = composite.addOperation(
                    CompositeOperationType::Intersection, operandSpan,
                    IntersectionParameters{});
                haveRoot = true;
            } else {
                rootOperation = composite.addOperation(
                    CompositeOperationType::Union, operandSpan,
                    UnionParameters{});
                haveRoot = true;
            }
        }
        if (haveRoot) composite.setRoot(BrushOperand::operation(rootOperation));
        if (!validateCompositeBrush(composite)) {
            error = "invalid csg composite";
            return false;
        }
        owned.push_back(std::make_unique<CompositeBrushSdf>(composite));
        shapePtr = owned.back().get();
    } else if (shapeName == "text") {
        text::TextObject textObject;
        auto& cfg = textObject.config();
        cfg.enabled = true;
        std::string textValue;
        documentJsonReadString(object, "text", textValue);
        std::string fontPath;
        documentJsonReadString(object, "fontPath", fontPath);
        if (fontPath.empty()) fontPath = "assets/fonts/Rajdhani-SemiBold.ttf";
        cfg.fontPath = fontPath;
        cfg.text = textValue;
        double number = 0.0;
        if (documentJsonReadNumber(object, "heightMeters", number))
            cfg.heightMeters = static_cast<float>(number);
        else if (documentJsonReadNumber(object, "fitHeightMeters", number)) {
            cfg.heightMeters = 10.0f;
            if (textObject.rebuild()) {
                const text::TextStats probe = textObject.stats();
                cfg.heightMeters = static_cast<float>(number) /
                    std::max(probe.naturalHeightEm, 1.0e-4f);
            }
        }
        if (documentJsonReadNumber(object, "widthMeters", number))
            cfg.widthMeters = static_cast<float>(number);
        if (documentJsonReadNumber(object, "depthMeters", number))
            cfg.depthMeters = static_cast<float>(number);
        cfg.position = center;
        if (const geojson::Value* pos = documentJsonMember(object, "position"))
            documentJsonReadVec3(pos, cfg.position);
        if (!textObject.rebuild()) {
            error = "text object build failed: " + textObject.error();
            return false;
        }
        const text::TextDistanceFunction* field = textObject.cpuSdf();
        if (!field) {
            error = "text object produced no SDF";
            return false;
        }
        // Apply while `textObject` (which owns the SDF) is still alive.
        shapePtr = field;
        std::string opName = "add";
        documentJsonReadString(object, "operation", opName);
        Octree::OctreeNodeDataHandler u = update ? update : Handler([](const OctreeNodeData&) {});
        Octree::OctreeNodeDataHandler r = remove ? remove : Handler([](const OctreeNodeData&) {});
        // Apply immediately while textObject is still alive.
        if (opName == "cut") {
            target->apply(DeleteSignedDistanceOperation(), *field, *brush,
                          painter, tileSize, simplifier, u, r);
        } else if (opName == "paint") {
            target->apply(PaintSignedDistanceOperation(), *field, *brush,
                          painter, tileSize, simplifier, u, r);
        } else {
            target->apply(AddSignedDistanceOperation(), *field, *brush,
                          painter, tileSize, simplifier, u, r);
        }
        std::cout << "\tscene object: text '" << textValue << "'" << std::endl;
        return true;
    } else {
        error = "unsupported object shape '" + shapeName + "'";
        return false;
    }

    std::string opName = "add";
    documentJsonReadString(object, "operation", opName);
    std::string label;
    if (!documentJsonReadString(object, "label", label))
        documentJsonReadString(object, "id", label);
    Octree::OctreeNodeDataHandler u =
        update ? update : Handler([](const OctreeNodeData&) {});
    Octree::OctreeNodeDataHandler r =
        remove ? remove : Handler([](const OctreeNodeData&) {});
    if (!shapePtr) {
        error = "object produced no SDF";
        return false;
    }
    if (opName == "cut" || opName == "delete" || opName == "subtract") {
        target->apply(DeleteSignedDistanceOperation(), *shapePtr, *brush,
                      painter, tileSize, simplifier, u, r);
    } else if (opName == "paint") {
        target->apply(PaintSignedDistanceOperation(), *shapePtr, *brush,
                      painter, tileSize, simplifier, u, r);
    } else {
        target->apply(AddSignedDistanceOperation(), *shapePtr, *brush,
                      painter, tileSize, simplifier, u, r);
    }
    if (!label.empty())
        std::cout << "\tscene object: " << label << std::endl;
    return true;
}

bool SceneDocumentScene::Impl::loadTestScene(Octree* opaque, Handler& update,
                                             Handler& remove) {
    if (!opaque || !document) return false;
    constexpr float kRootHalfExtent = 512.0f;
    auto rebase = [](Octree& tree) {
        tree.setMin(glm::vec3(-kRootHalfExtent));
        tree.setLength(2.0f * kRootHalfExtent);
        tree.reset();
    };
    Octree& video = octrees.size() > 2 && octrees[2] ? *octrees[2] : *opaque;
    Handler videoUpdate = octrees.size() > 2 && updateHandlers.size() > 2
        ? updateHandlers[2] : update;
    Handler videoRemove = octrees.size() > 2 && deleteHandlers.size() > 2
        ? deleteHandlers[2] : remove;
    rebase(*opaque);
    if (&video != opaque) rebase(video);
    TestObjectCatalog catalog;
    catalog.setMaterialBrushes(options.testMaterialBrushes);
    catalog.setTextConfig(options.testText);
    catalog.setPainterScale(static_cast<float>(
        readConfigNumber(document, "painterScale", 1.0)));
    TestScene scene(options.testShape);
    testTreeFoliage.reset();
    catalog.applySelectedShape(scene.shape(), *opaque, update, remove, video,
                               videoUpdate, videoRemove);
    testTreeShape = isTreeShape(options.testShape);
    if (testTreeShape) {
        const tree::TreePreset preset = treePresetForShape(options.testShape);
        tree::TreeParameters params = options.treeParams;
        if (preset != tree::TreePreset::Count &&
            params == tree::TreeParameters{}) {
            params = tree::treePresetParameters(preset);
        }
        auto handler = std::make_shared<tree::TreeHandler>();
        handler->params = params;
        handler->generate();
        const glm::vec3 treeRoot(-0.0f, -TestObjectCatalog::kObjectSize.y * 0.5f,
                                 0.0f);
        const Transformation treeModel(TestObjectCatalog::kObjectSize * 0.5f,
                                       treeRoot, 0.0f, 0.0f, 0.0f);
        auto asset = std::make_shared<LayerFoliage>();
        asset->tree = std::move(handler);
        switch (preset) {
            case tree::TreePreset::Paper8:
                asset->family = foliage::TreeFamily::Eucalyptus;
                break;
            case tree::TreePreset::Paper6a:
            case tree::TreePreset::Paper6b:
                asset->family = foliage::TreeFamily::Pine;
                break;
            default:
                asset->family = foliage::TreeFamily::CorkOak;
                break;
        }
        asset->seedBase = static_cast<uint32_t>(params.seed) * 2654435761u;
        asset->revision = static_cast<uint64_t>(params.seed) << 32;
        asset->transforms.push_back(treeModel);
        testTreeFoliage = std::move(asset);
    }
    return true;
}

bool SceneDocumentScene::Impl::loadLabScene(Octree* opaque, Handler& update,
                                            Handler& remove) {
    if (!opaque || !document) return false;
    const float rootHalf = static_cast<float>(
        readConfigNumber(document, "rootHalfExtent", 512.0));
    const glm::vec3 rootMin(-rootHalf);
    opaque->setMin(rootMin);
    opaque->setLength(2.0f * rootHalf);
    opaque->reset();
    for (size_t i = 1; i < octrees.size(); ++i) {
        Octree* extra = octrees[i];
        if (!extra) continue;
        extra->setMin(rootMin);
        extra->setLength(2.0f * rootHalf);
        extra->reset();
        if (extra->root) {
            extra->root->setType(SpaceType::Empty);
            extra->root->setBrush(DISCARD_BRUSH_INDEX);
        }
    }
    const glm::vec3 scale(std::clamp(options.labViewer.objectScale, 0.1f, 4.0f));
    const glm::vec3 rot = options.labViewer.objectRotationDeg;
    const int tileSize = TestObjectCatalog::kTileSize;
    const Simplifier simplifier(0.05f);
    const int brush = makeLabBrush();
    const float painterScale = static_cast<float>(
        readConfigNumber(document, "painterScale", 1.0));
    bool custom = false;
    switch (options.labViewer.shape) {
        case LabShape::RoundedCube: {
            const Transformation model(glm::vec3(64.0f) * scale,
                                       glm::vec3(0.0f), rot.x, rot.y, rot.z);
            RoundedBoxDistanceFunction shape(model, 9.0f * scale.x, tileSize);
            opaque->apply(AddSignedDistanceOperation(), shape, SimpleBrush(brush),
                          TriplanarMappingPainter(glm::vec2(painterScale)), tileSize, simplifier, update,
                          remove);
            custom = true;
            break;
        }
        case LabShape::Plane: {
            double halfXZ = 128.0;
            double halfThickness = 4.0;
            double corner = 2.0;
            if (const geojson::Value* plane = document->configMember("plane");
                plane && plane->isObject()) {
                double number = 0.0;
                documentJsonReadNumber(*plane, "halfExtentXZ", number);
                if (number > 0.0) halfXZ = number;
                documentJsonReadNumber(*plane, "halfThickness", number);
                if (number > 0.0) halfThickness = number;
                documentJsonReadNumber(*plane, "cornerRadius", number);
                if (number >= 0.0) corner = number;
            }
            const Transformation model(
                glm::vec3(static_cast<float>(halfXZ),
                          static_cast<float>(halfThickness),
                          static_cast<float>(halfXZ)) * scale,
                glm::vec3(0.0f), rot.x, rot.y, rot.z);
            RoundedBoxDistanceFunction shape(
                model, static_cast<float>(corner) * scale.x, tileSize);
            opaque->apply(AddSignedDistanceOperation(), shape, SimpleBrush(brush),
                          TriplanarMappingPainter(glm::vec2(painterScale)), tileSize, simplifier, update,
                          remove);
            custom = true;
            break;
        }
        case LabShape::Extend: {
            const Transformation model(glm::vec3(92.0f, 26.0f, 40.0f) * scale,
                                       glm::vec3(0.0f), rot.x, rot.y, rot.z);
            RoundedBoxDistanceFunction shape(model, 11.0f * scale.x, tileSize);
            opaque->apply(AddSignedDistanceOperation(), shape, SimpleBrush(brush),
                          TriplanarMappingPainter(glm::vec2(painterScale)), tileSize, simplifier, update,
                          remove);
            custom = true;
            break;
        }
        case LabShape::Sphere: {
            const Transformation model(glm::vec3(64.0f) * scale,
                                       glm::vec3(0.0f), rot.x, rot.y, rot.z);
            SphereDistanceFunction shape(model, tileSize);
            opaque->apply(AddSignedDistanceOperation(), shape, SimpleBrush(brush),
                          TriplanarMappingPainter(glm::vec2(painterScale)), tileSize, simplifier, update,
                          remove);
            custom = true;
            break;
        }
        default:
            break;
    }
    if (!custom) {
        TestObjectCatalog catalog;
        catalog.setCatalogObjectTransform(scale, rot);
        catalog.setMaterialBrushes({brush, kNoTestMaterialOverride});
        catalog.setPainterScale(painterScale);
        TestShape shape = TestShape::Cube;
        switch (options.labViewer.shape) {
            case LabShape::Torus: shape = TestShape::Torus; break;
            case LabShape::Cone: shape = TestShape::Cone; break;
            case LabShape::Cylinder: shape = TestShape::Cylinder; break;
            case LabShape::Pyramid: shape = TestShape::Pyramid; break;
            case LabShape::Rock: shape = TestShape::Rock; break;
            case LabShape::Tetrahedron: shape = TestShape::Tetrahedron; break;
            case LabShape::Octahedron: shape = TestShape::Octrahedron; break;
            case LabShape::Dodecahedron: shape = TestShape::Dodecahedron; break;
            case LabShape::Icosahedron: shape = TestShape::Icosahedron; break;
            case LabShape::StarIcosahedron: shape = TestShape::StarIcosahedron; break;
            default: shape = TestShape::Cube; break;
        }
        catalog.applySelectedShape(shape, *opaque, update, remove, *opaque,
                                   update, remove);
    }
    return true;
}

SceneDocumentScene::SceneDocumentScene() : impl_(std::make_unique<Impl>()) {}
SceneDocumentScene::SceneDocumentScene(scene::LoadOptions options)
    : impl_(std::make_unique<Impl>()) {
    impl_->options = std::move(options);
}
SceneDocumentScene::~SceneDocumentScene() = default;

void SceneDocumentScene::setSceneLayers(
    const std::vector<SceneContentBuilder::SceneLayerInfo>& layers) {
    impl_->layers = layers;
    std::string sceneKind;
    if (const SceneDocument* doc = sceneDocument()) {
        documentJsonReadString(doc->sceneConfiguration, "sceneKind", sceneKind);
        impl_->ensureComponent(doc, sceneKind, sceneDocumentRef());
    }
    if (impl_->activeComponent &&
        impl_->activeComponent != impl_->program.get())
        impl_->activeComponent->setSceneLayers(layers);
    else if (impl_->program)
        impl_->program->setSceneLayers(layers);
}

void SceneDocumentScene::loadScene(
    std::vector<Octree*>& octrees,
    std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
    std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) {
    impl_->error.clear();
    impl_->octrees = octrees;
    impl_->updateHandlers = updateHandlers;
    impl_->deleteHandlers = deleteHandlers;
    impl_->testTreeFoliage.reset();
    const SceneDocument* doc = sceneDocument();
    if (!doc) {
        impl_->error = "SceneDocumentScene has no SceneDocument";
        std::cerr << "[SceneDocument] " << impl_->error << "\n";
        return;
    }
    std::string sceneKind;
    documentJsonReadString(doc->sceneConfiguration, "sceneKind", sceneKind);
    impl_->ensureComponent(doc, sceneKind, sceneDocumentRef());
    if (impl_->program) {
        impl_->program->loadScene(octrees, updateHandlers, deleteHandlers);
        impl_->error = impl_->program->error();
        return;
    }
    if (impl_->activeComponent) {
        impl_->activeComponent->loadScene(octrees, updateHandlers,
                                          deleteHandlers);
        if (doc->configObject("settlementLayout")) {
            if (!runSettlementLayoutHook(
                    *doc, *impl_->activeComponent, impl_->layers, octrees,
                    updateHandlers, deleteHandlers, impl_->error)) {
                std::cerr << "[SceneDocument] " << impl_->error << "\n";
            }
        }
        return;
    }
    if (sceneKind == "test-shape") {
        Handler update = updateHandlers.empty() ? Handler([](const OctreeNodeData&){}) : updateHandlers[0];
        Handler remove = deleteHandlers.empty() ? Handler([](const OctreeNodeData&){}) : deleteHandlers[0];
        if (!octrees.empty() && octrees[0])
            impl_->loadTestScene(octrees[0], update, remove);
        return;
    }
    if (sceneKind == "procedural-texture-lab") {
        Handler update = updateHandlers.empty() ? Handler([](const OctreeNodeData&){}) : updateHandlers[0];
        Handler remove = deleteHandlers.empty() ? Handler([](const OctreeNodeData&){}) : deleteHandlers[0];
        if (!octrees.empty() && octrees[0])
            impl_->loadLabScene(octrees[0], update, remove);
        return;
    }
    if (sceneKind == "empty") return;
    // Generic authored object list: config objects override top-level objects.
    std::vector<geojson::Value> objects;
    if (const geojson::Value* configObjects = doc->configMember("objects");
        configObjects && configObjects->isArray() && !configObjects->array.empty())
        objects = configObjects->array;
    else
        objects = doc->objects;
    if (objects.empty()) {
        impl_->error = "scene '" + doc->sceneType +
                       "' has no authored objects for kind '" + sceneKind + "'";
        std::cerr << "[SceneDocument] " << impl_->error << "\n";
        return;
    }
    if (!impl_->stampObjects(objects, doc, sceneKind)) {
        std::cerr << "[SceneDocument] scene '" << doc->sceneType << "' failed: "
                  << impl_->error << "\n";
    }
}

std::vector<SceneContentBuilder::LayerImpostorBinding>
SceneDocumentScene::layerImpostors() const {
    if (impl_->program) return impl_->program->layerImpostors();
    if (impl_->activeComponent) return impl_->activeComponent->layerImpostors();
    return {};
}

std::vector<SceneContentBuilder::LayerFoliageBinding>
SceneDocumentScene::layerFoliage() const {
    if (impl_->program) return impl_->program->layerFoliage();
    if (impl_->activeComponent) return impl_->activeComponent->layerFoliage();
    std::vector<LayerFoliageBinding> bindings;
    if (impl_->testTreeFoliage)
        bindings.push_back({0, impl_->testTreeFoliage});
    return bindings;
}

SceneCameraPose SceneDocumentScene::cameraPose() const {
    const SceneDocument* doc = sceneDocument();
    if (!doc) return {};
    std::string sceneKind;
    documentJsonReadString(doc->sceneConfiguration, "sceneKind", sceneKind);
    const auto& opt = impl_->options;
    if (sceneKind == "earth-global") {
        const char* viewEnv = std::getenv("VULKAN_EARTH_VIEW");
        const std::string view = viewEnv != nullptr ? viewEnv : "space";
        EarthTerrainParameters params;
        if (const auto* seedNode = doc->configMember("terrainSeed")) {
            if (seedNode->type == geojson::Value::Type::Number &&
                std::isfinite(seedNode->number) && seedNode->number >= 0.0)
                params.seed = static_cast<std::uint64_t>(
                    std::llround(seedNode->number));
        }
        EarthTerrainSdf terrain(params);
        auto latLonDirection = [](float latitudeDeg, float longitudeDeg) {
            const float lat = glm::radians(latitudeDeg);
            const float lon = glm::radians(longitudeDeg);
            const float cosLat = std::cos(lat);
            return glm::normalize(glm::vec3(cosLat * std::cos(lon),
                                            std::sin(lat),
                                            cosLat * std::sin(lon)));
        };
        auto lookPose = [&](const glm::vec3& position, const glm::vec3& target,
                            const glm::vec3& up, float farPlane) {
            PlanetaryTrajectoryKey key = PlanetaryTrajectoryKey::fromLookAt(
                0.0, PlanetaryReferenceFrame::AstronomicalInertial,
                glm::dvec3(position), glm::dvec3(target), glm::dvec3(up),
                55.0, 0.0);
            SceneCameraPose pose;
            pose.valid = true;
            pose.position = position;
            pose.orientation = glm::normalize(glm::quat(
                static_cast<float>(key.orientation.w),
                static_cast<float>(key.orientation.x),
                static_cast<float>(key.orientation.y),
                static_cast<float>(key.orientation.z)));
            pose.farPlane = farPlane;
            return pose;
        };
        if (view == "space" || view == "globe") {
            const glm::vec3 dir = latLonDirection(20.0f, 5.0f);
            const float surfaceRadius = terrain.surfaceRadiusAtDirection(dir);
            const float altitude = 9000000.0f;
            return lookPose(dir * (surfaceRadius + altitude), glm::vec3(0.0f),
                            glm::vec3(0.0f, 1.0f, 0.0f), 32000000.0f);
        }
        if (view == "orbit") {
            const glm::vec3 dir = latLonDirection(18.0f, 8.0f);
            const float surfaceRadius = terrain.surfaceRadiusAtDirection(dir);
            return lookPose(dir * (surfaceRadius + 22000000.0f),
                            glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f),
                            40000000.0f);
        }
        float latitude = 48.0f;
        float longitude = -100.0f;
        float altitude = 300000.0f;
        float farPlane = 6000000.0f;
        bool oblique = false;
        float targetOffsetScale = 2.5f;
        float targetOffsetMin = 300.0f;
        if (view == "regional") {
            latitude = 10.0f; longitude = 20.0f; altitude = 300000.0f;
            farPlane = 6000000.0f;
        } else if (view == "local") {
            latitude = 48.0f; longitude = -100.0f; altitude = 20000.0f;
            farPlane = 500000.0f; oblique = true;
        } else if (view == "surface" || view == "maximum") {
            latitude = 48.0f; longitude = -100.0f; altitude = 420.0f;
            farPlane = 90000.0f; oblique = true;
        } else if (view == "ocean") {
            latitude = 0.0f; longitude = -30.0f; altitude = 25000.0f;
            farPlane = 500000.0f; oblique = true;
        } else if (view == "coast") {
            latitude = 40.0f; longitude = -78.0f; altitude = 6000.0f;
            farPlane = 200000.0f; oblique = true;
        } else if (view == "limb") {
            latitude = 12.0f; longitude = 20.0f; altitude = 650000.0f;
            farPlane = 16000000.0f; oblique = true;
            targetOffsetScale = 4.2f; targetOffsetMin = 1200000.0f;
        } else if (view == "upper") {
            latitude = 18.0f; longitude = 5.0f; altitude = 180000.0f;
            farPlane = 4000000.0f; oblique = true;
            targetOffsetScale = 4.0f; targetOffsetMin = 300000.0f;
        } else if (view == "entry") {
            latitude = 48.0f; longitude = -100.0f; altitude = 82000.0f;
            farPlane = 2500000.0f; oblique = true;
            targetOffsetScale = 2.6f; targetOffsetMin = 150000.0f;
        } else if (view == "clouds" || view == "cloud-layer") {
            latitude = 48.0f; longitude = -100.0f; altitude = 16000.0f;
            farPlane = 800000.0f; oblique = true;
            targetOffsetScale = 3.2f; targetOffsetMin = 24000.0f;
        } else if (view == "descent") {
            latitude = 48.0f; longitude = -100.0f; altitude = 3400.0f;
            farPlane = 260000.0f; oblique = true;
            targetOffsetScale = 4.5f; targetOffsetMin = 9000.0f;
        }
        if (const char* altEnv = std::getenv("VULKAN_EARTH_ALTITUDE_M")) {
            const double alt = std::atof(altEnv);
            if (std::isfinite(alt)) altitude = static_cast<float>(alt);
        }
        const glm::vec3 dir = latLonDirection(latitude, longitude);
        const glm::vec3 surfacePoint = terrain.surfacePointAtDirection(dir);
        const float surfaceRadius = terrain.surfaceRadiusAtDirection(dir);
        const glm::vec3 up = dir;
        const glm::vec3 position = dir * (surfaceRadius + altitude);
        glm::vec3 target = surfacePoint;
        if (oblique || altitude > 100000.0f) {
            const glm::vec3 reference =
                std::fabs(dir.y) < 0.9f ? glm::vec3(0.0f, 1.0f, 0.0f)
                                        : glm::vec3(1.0f, 0.0f, 0.0f);
            const glm::vec3 east = glm::normalize(glm::cross(dir, reference));
            target = surfacePoint + east *
                std::max(altitude * targetOffsetScale, targetOffsetMin);
        }
        return lookPose(position, target, up, farPlane);
    }
    if (sceneKind == "moon-terrain") {
        const char* viewEnv = std::getenv("VULKAN_MOON_VIEW");
        const std::string view = viewEnv != nullptr ? viewEnv : "far";
        MoonTerrainSdf terrain;
        const bool surfaceLike = (view == "surface" || view == "maximum" ||
                                  view == "local");
        const glm::vec3 dir = surfaceLike ? glm::vec3(0.0f, 1.0f, 0.0f)
                                          : glm::vec3(0.0f, 0.0f, 1.0f);
        const float surfaceRadius = terrain.surfaceRadiusAtDirection(dir);
        float altitude = 2400000.0f;
        float pitchDeg = 0.0f;
        float farPlane = 12000000.0f;
        if (view == "regional") {
            altitude = 850000.0f;
            farPlane = 9000000.0f;
        } else if (view == "local") {
            altitude = 20000.0f;
            pitchDeg = -10.0f;
            farPlane = 1500000.0f;
        } else if (view == "surface" || view == "maximum") {
            altitude = 400.0f;
            pitchDeg = -4.0f;
            farPlane = 400000.0f;
        }
        SceneCameraPose pose = makeSceneCameraPose(
            dir * (surfaceRadius + altitude), 0.0f, pitchDeg, 0.0f);
        pose.farPlane = farPlane;
        return pose;
    }
    if (sceneKind == "test-shape") {
        return TestScene::cameraPose(opt.testShape, opt.testText);
    }
    if (sceneKind == "procedural-texture-lab") {
        const float s = std::clamp(opt.labViewer.objectScale, 0.1f, 4.0f);
        SceneCameraPose pose;
        if (opt.labViewer.shape == LabShape::Plane) {
            constexpr float kPitchDownDeg = 32.5f;
            constexpr float kVerticalFovDeg = 60.0f;
            constexpr float kAspect = 16.0f / 9.0f;
            constexpr float kFitMargin = 0.82f;
            double halfXZ = 128.0, halfThickness = 4.0;
            if (const geojson::Value* plane = doc->configMember("plane");
                plane && plane->isObject()) {
                double number = 0.0;
                documentJsonReadNumber(*plane, "halfExtentXZ", number);
                if (number > 0.0) halfXZ = number;
                documentJsonReadNumber(*plane, "halfThickness", number);
                if (number > 0.0) halfThickness = number;
            }
            const float pitch = glm::radians(kPitchDownDeg);
            const float sinPitch = std::sin(pitch);
            const float cosPitch = std::cos(pitch);
            const float tanY = std::tan(glm::radians(kVerticalFovDeg * 0.5f));
            const float tanX = tanY * kAspect;
            const glm::quat rotation = Transformation::getRotation(
                opt.labViewer.objectRotationDeg.x,
                opt.labViewer.objectRotationDeg.y,
                opt.labViewer.objectRotationDeg.z);
            const glm::mat3 rotationMatrix = glm::mat3_cast(rotation);
            const glm::vec3 halfExtents(static_cast<float>(halfXZ) * s,
                                        static_cast<float>(halfThickness) * s,
                                        static_cast<float>(halfXZ) * s);
            float distance = 0.0f;
            for (int sx = -1; sx <= 1; sx += 2)
                for (int sy = -1; sy <= 1; sy += 2)
                    for (int sz = -1; sz <= 1; sz += 2) {
                        const glm::vec3 p = rotationMatrix *
                            glm::vec3(sx * halfExtents.x, sy * halfExtents.y,
                                      sz * halfExtents.z);
                        const float depthOffset = p.y * sinPitch + p.z * cosPitch;
                        const float viewY = p.y * cosPitch - p.z * sinPitch;
                        const float needX = std::abs(p.x) / (kFitMargin * tanX);
                        const float needY = std::abs(viewY) / (kFitMargin * tanY);
                        distance = std::max(distance,
                            std::max(needX, needY) + depthOffset);
                    }
            distance = std::max(distance, 1.0f);
            pose = makeSceneCameraPose(
                glm::vec3(0.0f, distance * sinPitch, distance * cosPitch),
                0.0f, -kPitchDownDeg, 0.0f);
        } else {
            pose = makeSceneCameraPose(
                glm::vec3(120.0f, 100.0f, 150.0f) * s, 38.7f, -30.7f, 0.0f);
        }
        pose.farPlane = 8000.0f;
        return pose;
    }
    if (sceneKind == "visibility-test") {
        bool water = std::getenv("VULKAN_VISIBILITY_TEST_WATER") != nullptr ||
                     readConfigBool(doc, "optionalWater", false);
        glm::vec3 position(0.0f, 300.0f, 520.0f);
        float yawDeg = 0.0f, pitchDeg = -25.0f, rollDeg = 0.0f;
        if (const geojson::Value* cam = doc->configMember("waterCamera");
            cam && cam->isObject()) {
            documentJsonReadVec3(documentJsonMember(*cam, "position"), position);
            double number = 0.0;
            if (documentJsonReadNumber(*cam, "yawDeg", number)) yawDeg = static_cast<float>(number);
            if (documentJsonReadNumber(*cam, "pitchDeg", number)) pitchDeg = static_cast<float>(number);
            if (documentJsonReadNumber(*cam, "rollDeg", number)) rollDeg = static_cast<float>(number);
        }
        if (water)
            return makeSceneCameraPose(position, yawDeg, pitchDeg, rollDeg);
        return makeSceneCameraPose(glm::vec3(0.0f), 0.0f, 0.0f, 0.0f);
    }
    if (sceneKind == "sdf-materials") {
        int selected = -1;
        if (const char* env = std::getenv("VULKAN_SDF_MATERIALS_TEST"))
            selected = std::atoi(env);
        else if (const char* envAlt = std::getenv("VULKAN_SDF_MATERIAL_TEST"))
            selected = std::atoi(envAlt);
        const float gridSpacing = static_cast<float>(
            readConfigNumber(doc, "gridSpacing", 215.0));
        const int padCount = static_cast<int>(
            std::llround(readConfigNumber(doc, "padCount", 9.0)));
        glm::vec3 padOffset(240.0f, 185.0f, 240.0f);
        float padYaw = 45.0f, padPitch = -32.0f;
        if (const geojson::Value* padCamera = doc->configMember("padCamera");
            padCamera && padCamera->isObject()) {
            documentJsonReadVec3(documentJsonMember(*padCamera, "offset"), padOffset);
            double number = 0.0;
            if (documentJsonReadNumber(*padCamera, "yawDeg", number))
                padYaw = static_cast<float>(number);
            if (documentJsonReadNumber(*padCamera, "pitchDeg", number))
                padPitch = static_cast<float>(number);
        }
        SceneCameraPose pose = poseFromDocument(doc->camera);
        if (!pose.valid)
            pose = makeSceneCameraPose(glm::vec3(860.0f, 700.0f, 860.0f),
                                       45.0f, -36.0f, 0.0f);
        pose.farPlane = 8000.0f;
        if (selected >= 0 && selected < padCount) {
            const float gx = static_cast<float>(selected % 3 - 1) * gridSpacing;
            const float gz = static_cast<float>(selected / 3 - 1) * gridSpacing;
            SceneCameraPose pad = makeSceneCameraPose(
                glm::vec3(gx + padOffset.x, padOffset.y, gz + padOffset.z),
                padYaw, padPitch, 0.0f);
            pad.farPlane = 8000.0f;
            return pad;
        }
        return pose;
    }
    if (sceneKind == "realism") {
        int view = 0;
        if (const char* env = std::getenv("VULKAN_REALISM_VIEW"))
            view = std::atoi(env);
        if (const geojson::Value* views = doc->configMember("views");
            views && views->isArray() && !views->array.empty()) {
            if (view < 0 || static_cast<size_t>(view) >= views->array.size())
                view = 0;
            const geojson::Value& entry = views->array[static_cast<size_t>(view)];
            if (entry.isObject()) {
                glm::vec3 position(0.0f);
                documentJsonReadVec3(documentJsonMember(entry, "position"), position);
                double yaw = 0.0, pitch = 0.0, roll = 0.0;
                documentJsonReadNumber(entry, "yawDeg", yaw);
                documentJsonReadNumber(entry, "pitchDeg", pitch);
                documentJsonReadNumber(entry, "rollDeg", roll);
                SceneCameraPose pose = makeSceneCameraPose(
                    position, static_cast<float>(yaw), static_cast<float>(pitch),
                    static_cast<float>(roll));
                pose.farPlane = 8000.0f;
                return pose;
            }
        }
    }
    if (sceneKind == WaterEnvironmentsScene::kSceneKind) {
        SceneCameraPose pose = WaterEnvironmentsScene::cameraPose(*doc);
        if (pose.valid) return pose;
    }
    if (sceneKind == TreeLabValidationScene::kSceneKind) {
        SceneCameraPose pose = TreeLabValidationScene::cameraPose(*doc);
        if (pose.valid) return pose;
    }
    if (sceneKind == "music-capsules") {
        SceneCameraPose pose = poseFromDocument(doc->camera);
        return pose.valid ? pose : MusicScene::cameraPose();
    }
    if (sceneKind == "blend-test" || sceneKind == "pattern-test" ||
        sceneKind == "displacement-test" || sceneKind == "surface-mapping") {
        // Legacy dynamic camera poses are preserved in the document camera;
        // fall back to the historical framing when absent.
        SceneCameraPose pose = poseFromDocument(doc->camera);
        if (pose.valid) return pose;
    }
    if (impl_->activeComponent &&
        impl_->activeComponent != impl_->program.get()) {
        SceneCameraPose pose = poseFromDocument(doc->camera);
        if (pose.valid) return pose;
        return impl_->activeComponent->cameraPose();
    }
    SceneCameraPose pose = poseFromDocument(doc->camera);
    if (pose.valid) return pose;
    return impl_->program ? impl_->program->cameraPose() : SceneCameraPose{};
}

std::shared_ptr<const EnvironmentalField>
SceneDocumentScene::environmentField() const {
    return impl_ && impl_->activeComponent
        ? impl_->activeComponent->environmentField() : nullptr;
}

std::shared_ptr<const HeightFunction>
SceneDocumentScene::terrainHeightSurface() const {
    return impl_ && impl_->activeComponent
        ? impl_->activeComponent->terrainHeightSurface() : nullptr;
}

std::shared_ptr<const VegetationDensityField>
SceneDocumentScene::vegetationDensityField() const {
    return impl_ && impl_->activeComponent
        ? impl_->activeComponent->vegetationDensityField() : nullptr;
}

std::shared_ptr<const LinearFeatureNetwork>
SceneDocumentScene::linearFeatureNetwork() const {
    return impl_ && impl_->activeComponent
        ? impl_->activeComponent->linearFeatureNetwork() : nullptr;
}

std::shared_ptr<const HydrologyField>
SceneDocumentScene::hydrologyField() const {
    return impl_ && impl_->activeComponent
        ? impl_->activeComponent->hydrologyField() : nullptr;
}

std::shared_ptr<const ClimateField>
SceneDocumentScene::climateField() const {
    return impl_ && impl_->activeComponent
        ? impl_->activeComponent->climateField() : nullptr;
}

std::shared_ptr<const ErosionField>
SceneDocumentScene::erosionField() const {
    return impl_ && impl_->activeComponent
        ? impl_->activeComponent->erosionField() : nullptr;
}

std::shared_ptr<const EcosystemField>
SceneDocumentScene::ecosystemField() const {
    return impl_ && impl_->activeComponent
        ? impl_->activeComponent->ecosystemField() : nullptr;
}

std::shared_ptr<EcologicalWorld> SceneDocumentScene::ecologicalWorld() const {
    return impl_ && impl_->activeComponent
        ? impl_->activeComponent->ecologicalWorld() : nullptr;
}

std::shared_ptr<const EcologicalRenderSnapshot>
SceneDocumentScene::ecologicalRenderSnapshot() const {
    return impl_ && impl_->activeComponent
        ? impl_->activeComponent->ecologicalRenderSnapshot() : nullptr;
}

std::shared_ptr<WildlifeWorld> SceneDocumentScene::wildlifeWorld() const {
    return impl_ && impl_->activeComponent
        ? impl_->activeComponent->wildlifeWorld() : nullptr;
}

std::shared_ptr<const WildlifeRenderSnapshot>
SceneDocumentScene::wildlifeRenderSnapshot() const {
    return impl_ && impl_->activeComponent
        ? impl_->activeComponent->wildlifeRenderSnapshot() : nullptr;
}

std::shared_ptr<InsectEcologyWorld>
SceneDocumentScene::insectEcologyWorld() const {
    return impl_ && impl_->activeComponent
        ? impl_->activeComponent->insectEcologyWorld() : nullptr;
}

std::shared_ptr<const InsectRenderSnapshot>
SceneDocumentScene::insectRenderSnapshot() const {
    return impl_ && impl_->activeComponent
        ? impl_->activeComponent->insectRenderSnapshot() : nullptr;
}

std::shared_ptr<const SurfaceFormationField>
SceneDocumentScene::surfaceFormationField() const {
    return impl_ && impl_->activeComponent
        ? impl_->activeComponent->surfaceFormationField() : nullptr;
}

std::shared_ptr<const WorldGenerationManifest>
SceneDocumentScene::worldGenerationManifest() const {
    return impl_ && impl_->activeComponent
        ? impl_->activeComponent->worldGenerationManifest() : nullptr;
}

std::shared_ptr<const WorldGenerationProgress>
SceneDocumentScene::worldGenerationProgress() const {
    return impl_ && impl_->activeComponent
        ? impl_->activeComponent->worldGenerationProgress() : nullptr;
}

std::shared_ptr<const GeologicalEvolutionResult>
SceneDocumentScene::geologicalEvolution() const {
    return impl_ && impl_->activeComponent
        ? impl_->activeComponent->geologicalEvolution() : nullptr;
}

std::shared_ptr<const GeologicalState> SceneDocumentScene::geologicalState()
    const {
    return impl_ && impl_->activeComponent
        ? impl_->activeComponent->geologicalState() : nullptr;
}

std::shared_ptr<const GeologicalHistoryDiagnostics>
SceneDocumentScene::geologicalHistoryDiagnostics() const {
    return impl_ && impl_->activeComponent
        ? impl_->activeComponent->geologicalHistoryDiagnostics() : nullptr;
}

std::shared_ptr<const HydrologyEvolutionResult>
SceneDocumentScene::hydrologicalEvolution() const {
    return impl_ && impl_->activeComponent
        ? impl_->activeComponent->hydrologicalEvolution() : nullptr;
}

std::shared_ptr<const HydrologyEvolutionField>
SceneDocumentScene::hydrologyEvolutionField() const {
    return impl_ && impl_->activeComponent
        ? impl_->activeComponent->hydrologyEvolutionField() : nullptr;
}

std::shared_ptr<const HydrologyEvolvedTerrainSurface>
SceneDocumentScene::hydrologicalEvolvedSurface() const {
    return impl_ && impl_->activeComponent
        ? impl_->activeComponent->hydrologicalEvolvedSurface() : nullptr;
}

IEventHandler* SceneDocumentScene::eventHandler() {
    return impl_->activeComponent
        ? impl_->activeComponent->eventHandler() : nullptr;
}
void SceneDocumentScene::rebindEventHandlers(
    const std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
    const std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) {
    if (impl_->activeComponent)
        impl_->activeComponent->rebindEventHandlers(updateHandlers,
                                                    deleteHandlers);
}
Octree* SceneDocumentScene::eventLayerOctree() const {
    return impl_->activeComponent
        ? impl_->activeComponent->eventLayerOctree() : nullptr;
}
bool SceneDocumentScene::hasPendingEvents() const {
    return impl_->activeComponent &&
           impl_->activeComponent->hasPendingEvents();
}
std::vector<size_t> SceneDocumentScene::processPendingEvents() {
    return impl_->activeComponent
        ? impl_->activeComponent->processPendingEvents()
        : std::vector<size_t>{};
}
std::shared_ptr<sceneforest::SceneForestBuild>
SceneDocumentScene::takePendingSceneForest() {
    if (auto* late = dynamic_cast<sceneforest::SceneForestLateBinding*>(
            impl_->activeComponent))
        return late->takePendingSceneForest();
    return nullptr;
}
const EarthGlobalScene* SceneDocumentScene::earthGlobalScene() const {
    return impl_->earthGlobalScene.get();
}
const std::string& SceneDocumentScene::error() const { return impl_->error; }
