// CPU integration test for the built-in procedural football-stadium scene:
// document presentation + embedded scene-program contract, octree
// population/root budget, named Seats layer impostor binding and
// deterministic regeneration.
//
// Build/run: scripts/test_football_stadium_scene.sh

#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/core/types/SpaceType.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/OctreeAllocator.hpp"
#include "src/geometry/octree/OctreeNode.hpp"
#include "src/world/layers/LayerImpostor.hpp"
#include "src/world/layers/LayerImpostorAtlas.hpp"
#include "src/world/scenes/SceneType.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"
#include "src/world/scenes/document/SceneDocumentLibrary.hpp"
#include "src/core/io/DocumentJson.hpp"
#include "src/world/scenes/program/SceneProgram.hpp"
#include "src/world/scenes/program/SceneProgramScene.hpp"

namespace {

int gChecks = 0;
int gFailures = 0;

void check(bool condition, const std::string& what) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        std::fprintf(stderr, "FAIL: %s\n", what.c_str());
    }
}

bool finiteVec3(const glm::vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

size_t countNodes(OctreeNode* node, OctreeAllocator& allocator) {
    if (!node) return 0;
    size_t count = 1;
    if (!node->isLeaf()) {
        OctreeNode* children[8] = {};
        node->getChildren(allocator, children);
        for (OctreeNode* child : children) count += countNodes(child, allocator);
    }
    return count;
}

struct LoadResult {
    size_t opaqueNodes = 0;
    size_t seatNodes = 0;
    size_t emptyLayerNodes[2] = {0, 0};
    SpaceType opaqueRootType = SpaceType::Empty;
    SpaceType seatRootType = SpaceType::Empty;
    std::vector<LayerImpostorInstance> instances;
    std::shared_ptr<const LayerImpostorAtlas> atlas;
    float impostorDistance = 0.0f;
    size_t bindingCount = 0;
    size_t bindingLayerIndex = static_cast<size_t>(-1);
};

LoadResult runLoad(const SceneDocument& document, bool checkImpostor) {
    auto doc = std::make_shared<SceneDocument>(document);
    SceneProgramScene loader;
    loader.setSceneDocument(doc);
    const std::vector<SceneContentBuilder::SceneLayerInfo> layerInfo = {
        {0, "Opaque"}, {1, "Transparent"}, {2, "Water"}, {25, "Seats"}};
    loader.setSceneLayers(layerInfo);

    std::vector<std::unique_ptr<Octree>> trees;
    trees.reserve(4);
    for (int i = 0; i < 4; ++i)
        trees.push_back(std::make_unique<Octree>(
            BoundingCube(glm::vec3(0.0f), 380.0f), 16.0f));
    std::vector<Octree*> octrees;
    for (auto& tree : trees) octrees.push_back(tree.get());
    std::vector<Octree::OctreeNodeDataHandler> updateHandlers(4);
    std::vector<Octree::OctreeNodeDataHandler> deleteHandlers(4);
    loader.loadScene(octrees, updateHandlers, deleteHandlers);

    LoadResult result;
    result.opaqueRootType = trees[0]->root->getType();
    result.seatRootType = trees[3]->root->getType();
    result.opaqueNodes = countNodes(trees[0]->root, *trees[0]->allocator);
    result.seatNodes = countNodes(trees[3]->root, *trees[3]->allocator);
    result.emptyLayerNodes[0] =
        countNodes(trees[1]->root, *trees[1]->allocator);
    result.emptyLayerNodes[1] =
        countNodes(trees[2]->root, *trees[2]->allocator);

    const auto bindings = loader.layerImpostors();
    result.bindingCount = bindings.size();
    if (!bindings.empty()) {
        result.bindingLayerIndex = bindings[0].layerIndex;
        if (bindings[0].impostor) {
            result.instances = bindings[0].impostor->instances;
            result.atlas = bindings[0].impostor->atlasData;
            result.impostorDistance = bindings[0].impostor->impostorDistance;
        }
    }
    if (checkImpostor) {
        check(loader.succeeded(),
              "scene program loads the football-stadium document: " +
                  loader.error());
        check(document.camera.valid,
              "document supplies the framing camera pose");
        check(finiteVec3(document.camera.position) &&
                  document.camera.farPlane >= 1000.0f,
              "document camera pose is finite with a long far plane");
        const geojson::Value* programNode =
            document.configObject("program");
        check(programNode != nullptr,
              "document contains the full scene program");
        std::vector<int> bases;
        if (programNode) {
            SceneProgram program = SceneProgram::parse(*programNode);
            check(program.valid(), "document scene program parses");
            bases = program.proceduralMaterialBases();
        }
        check(!bases.empty() && bases.size() >= 8u,
              "program declares reusable procedural material bases");
        bool materialBasesValid = true;
        for (int base : bases) {
            if (base < 0 || base >= 113) materialBasesValid = false;
        }
        check(materialBasesValid,
              "procedural material bases stay inside the source table");
    }
    return result;
}

void testDocumentAndRegistrySurface(const SceneDocument* document) {
    check(std::string(scene::kFootballStadiumType) == "football-stadium",
          "built-in football-stadium type id constant");
    check(document != nullptr, "football-stadium built-in document exists");
    if (!document) return;
    check(document->sceneType == "football-stadium",
          "document sceneType is football-stadium");
    check(document->displayName == "Football Stadium",
          "document display name is Football Stadium");
    check(document->category == "Cinematics",
          "document category is Cinematics");
    check(!document->testShapePicker && !document->musicReactive &&
              document->editable,
          "document presentation flags");
    check(!document->globalForest && !document->sceneForest,
          "document disables global and scene biome forests");
    check(document->dynamicLayers.size() == 1 &&
              document->dynamicLayers[0].id == 25 &&
              document->dynamicLayers[0].name == "Seats" &&
              document->dynamicLayers[0].enabled,
          "document declares the named Seats layer at index 25");
    check(document->camera.valid &&
              std::fabs(document->camera.position.x) > 10.0f,
          "document authors a framing camera");
    check(document->configBool("proceduralMaterials", false),
          "document enables procedural materials by default");
    const geojson::Value* layout = document->configObject("seatLayout");
    std::string layerName;
    check(layout && documentJsonReadString(*layout, "layer", layerName) &&
              layerName == "Seats",
          "seatLayout names the Seats layer");
    double spacing = 0.0;
    double impostorDistance = 0.0;
    check(layout && documentJsonReadNumber(*layout, "spacing", spacing) &&
              std::fabs(spacing - 1.25) < 1.0e-4,
          "seatLayout documents 1.25 m spacing");
    check(layout && documentJsonReadNumber(*layout, "impostorDistance",
                                        impostorDistance) &&
              impostorDistance > 0.0,
          "seatLayout documents an impostor hand-off distance");
    const geojson::Value* pitch = document->configObject("pitch");
    double length = 0.0;
    double width = 0.0;
    check(pitch && documentJsonReadNumber(*pitch, "length", length) &&
              documentJsonReadNumber(*pitch, "width", width) &&
              std::fabs(length - 105.0) < 1.0e-4 &&
              std::fabs(width - 68.0) < 1.0e-4,
          "pitch configuration is 105 x 68 m");
    const geojson::Value* brushes =
        document->configMember("compositeBrushes");
    check(brushes && brushes->isArray() && brushes->array.size() == 8u,
          "document references the 8 reusable composite brushes");
    const geojson::Value* weather =
        documentJsonMember(document->initialEnvironment, "weather");
    std::string season;
    check(weather && documentJsonReadString(*weather, "season", season) &&
              season == "Spring",
          "initialEnvironment selects spring daylight");
    const geojson::Value* snow = documentJsonMember(document->initialEnvironment,
                                                 "snow");
    bool snowEnabled = true;
    check(snow && documentJsonReadBool(*snow, "enabled", snowEnabled) &&
              !snowEnabled,
          "initialEnvironment explicitly disables snow");
    const geojson::Value* clouds =
        documentJsonMember(document->initialEnvironment, "clouds");
    bool cloudsEnabled = false;
    check(clouds && documentJsonReadBool(*clouds, "enabled", cloudsEnabled) &&
              cloudsEnabled,
          "initialEnvironment enables soft daylight clouds");
    const geojson::Value* program = document->configObject("program");
    check(program && program->isObject(),
          "document embeds the complete scene program (no C++ loader)");
    if (program) {
        const geojson::Value* functions = documentJsonMember(*program, "functions");
        const geojson::Value* steps = documentJsonMember(*program, "steps");
        const geojson::Value* brushes = documentJsonMember(*program, "brushes");
        const geojson::Value* impostors = documentJsonMember(*program, "impostors");
        const geojson::Value* policy =
            documentJsonMember(*program, "graphicsPolicy");
        check(functions && functions->isObject() &&
                  functions->object.size() >= 8u,
              "program carries reusable math functions");
        check(steps && steps->isArray() && steps->array.size() < 300u,
              "program steps stay compact via functions/loops/repeat");
        check(brushes && brushes->isObject() &&
                  brushes->object.size() == 8u,
              "program embeds the eight composite brush graphs");
        check(impostors && impostors->isObject() &&
                  documentJsonMember(*impostors, "seat") != nullptr,
              "program declares the shared seat impostor definition");
        bool tessellation = true;
        bool displacement = true;
        check(policy && documentJsonReadBool(*policy, "tessellation", tessellation) &&
                  !tessellation && documentJsonReadBool(*policy, "displacement",
                                                     displacement) &&
                  !displacement,
              "program graphicsPolicy disables legacy tessellation and true displacement");
    }
}

}  // namespace

int main() {
    SceneDocumentLibrary library;
    std::string error;
    const bool loaded = library.loadBuiltins(&error);
    check(loaded, "built-in .vkscene library loads: " + error);
    const SceneDocument* document = library.findByType("football-stadium");
    testDocumentAndRegistrySurface(document);
    if (!document) return 1;

    const LoadResult first = runLoad(*document, true);
    check(first.opaqueRootType == SpaceType::Surface &&
              first.opaqueNodes > 100000u,
          "opaque stadium layer is populated (" +
              std::to_string(first.opaqueNodes) + " nodes)");
    check(first.seatRootType == SpaceType::Surface &&
              first.seatNodes > 10000u,
          "Seats layer is populated (" + std::to_string(first.seatNodes) +
              " nodes)");
    check(first.emptyLayerNodes[0] <= 1u && first.emptyLayerNodes[1] <= 1u,
          "unused Transparent/Water layers have no geometry roots");
    const size_t totalNodes = first.opaqueNodes + first.seatNodes;
    check(totalNodes < 7340032u,
          "stadium octree table fits the 7,340,032-node budget (" +
              std::to_string(totalNodes) + ")");
    check(first.bindingCount == 1u && first.bindingLayerIndex == 3u,
          "scene program binds one impostor asset to the Seats layer");
    check(first.instances.size() == 6620u,
          "Seats layer has 6620 individual impostor/real-SDF instances (" +
              std::to_string(first.instances.size()) + ")");
    check(first.impostorDistance > 5.0f && first.impostorDistance <= 150.0f,
          "Seats impostor hand-off uses the authored near/far distance");
    check(first.atlas != nullptr, "Seats layer shares one baked atlas asset");
    if (first.atlas) {
        check(first.atlas->atlas.size() ==
                  static_cast<size_t>(LayerImpostor::kAtlasWidth) *
                      LayerImpostor::kAtlasHeight * 4u,
              "impostor colour atlas has the fixed 3072x1024 base level");
        check(first.atlas->normalAtlas.size() ==
                  static_cast<size_t>(LayerImpostor::kNormalAtlasBytes),
              "impostor shading atlas has the fixed 1536x512 layout");
        check(first.atlas->mips.size() == LayerImpostor::kMipLevels - 1u,
              "impostor atlas contains the complete mip chain");
        check(first.atlas->canonicalHeight > 0.0f &&
                  first.atlas->canonicalWidth > 0.0f &&
                  std::isfinite(first.atlas->canonicalHeight) &&
                  std::isfinite(first.atlas->canonicalWidth),
              "impostor atlas canonical framing is valid");
        bool finiteTint = true;
        bool seatTints = false;
        for (const LayerImpostorInstance& inst : first.instances) {
            if (!finiteVec3(inst.position) || !finiteVec3(inst.tint) ||
                !std::isfinite(inst.yaw) || !std::isfinite(inst.scale))
                finiteTint = false;
            if (inst.tint.r > 0.6f && inst.tint.b < 0.3f) seatTints = true;
        }
        check(finiteTint, "all seat impostor instance transforms are finite");
        check(seatTints, "seat instances carry coloured finish tints");
    }

    // Deterministic regeneration: a fresh loader/tree pair must reproduce the
    // same geometry counts and identical seat placements/atlas framing.
    const LoadResult second = runLoad(*document, false);
    check(second.opaqueNodes == first.opaqueNodes &&
              second.seatNodes == first.seatNodes,
          "second build has identical octree node counts");
    check(second.instances.size() == first.instances.size(),
          "second build has identical seat instance count");
    bool sameInstances = second.instances.size() == first.instances.size();
    if (sameInstances) {
        for (size_t i = 0; i < first.instances.size(); ++i) {
            const LayerImpostorInstance& a = first.instances[i];
            const LayerImpostorInstance& b = second.instances[i];
            if (std::memcmp(&a.position, &b.position, sizeof(a.position)) != 0 ||
                std::memcmp(&a.tint, &b.tint, sizeof(a.tint)) != 0 ||
                a.yaw != b.yaw || a.scale != b.scale) {
                sameInstances = false;
                break;
            }
        }
    }
    check(sameInstances, "second build reproduces deterministic seat instances");
    check(second.atlas && first.atlas &&
              second.atlas->canonicalHeight == first.atlas->canonicalHeight &&
              second.atlas->canonicalWidth == first.atlas->canonicalWidth &&
              second.atlas->normalAtlas == first.atlas->normalAtlas,
          "second build bakes an identical impostor atlas");

    std::printf("%d checks, %d failures\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
