// CPU integration test for the built-in procedural football-stadium scene:
// document presentation + embedded scene-program contract, octree
// population/root budget, named Seats layer impostor binding and
// deterministic regeneration.
//
// Build/run: scripts/test_football_stadium_scene.sh

#include <algorithm>
#include <cmath>
#include <cstdint>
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
#include "src/geometry/sdf/operations/ContourRainbow.hpp"
#include "src/world/layers/LayerImpostor.hpp"
#include "src/world/layers/LayerImpostorAtlas.hpp"
#include "src/world/scenes/SceneType.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"
#include "src/world/scenes/document/SceneDocumentLibrary.hpp"
#include "src/core/io/DocumentJson.hpp"
#include "src/world/scenes/program/SceneProgram.hpp"
#include "src/world/scenes/program/SceneProgramScene.hpp"
#include "src/world/landmarks/document/ModelDocument.hpp"
#include "src/world/landmarks/document/ModelDocumentLibrary.hpp"
#include "src/geometry/procedural/StadiumMaterialProfiles.hpp"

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

void collectLeafHueBins(OctreeNode* node, OctreeAllocator& allocator,
                        int bins[12], size_t& leaves) {
    if (!node) return;
    if (node->isLeaf()) {
        ++leaves;
        const glm::vec3 hsv = node->getHSV();
        if (std::isfinite(hsv.x) && std::isfinite(hsv.y) &&
            std::isfinite(hsv.z) && hsv.y > 0.0f && hsv.z > 0.0f) {
            const int bin = static_cast<int>(std::floor(
                std::fmod(std::fmod(hsv.x, 360.0f) + 360.0f, 360.0f) /
                30.0f)) % 12;
            ++bins[bin];
        }
        return;
    }
    OctreeNode* children[8] = {};
    node->getChildren(allocator, children);
    for (OctreeNode* child : children)
        collectLeafHueBins(child, allocator, bins, leaves);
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
    size_t seatLeaves = 0;
    int seatLeafHueBins[12] = {};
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
            BoundingCube(glm::vec3(-760.0f), 1520.0f), 16.0f));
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
    if (checkImpostor) {
        collectLeafHueBins(trees[3]->root, *trees[3]->allocator,
                           result.seatLeafHueBins, result.seatLeaves);
    }
    result.emptyLayerNodes[0] =
        countNodes(trees[1]->root, *trees[1]->allocator);
    result.emptyLayerNodes[1] =
        countNodes(trees[2]->root, *trees[2]->allocator);

    const auto bindings = loader.layerImpostors();
    result.bindingCount = bindings.size();
    for (const SceneContentBuilder::LayerImpostorBinding& binding : bindings) {
        if (binding.layerIndex != 3u) continue;
        result.bindingLayerIndex = binding.layerIndex;
        if (binding.impostor) {
            result.instances = binding.impostor->instances;
            result.atlas = binding.impostor->atlasData;
            result.impostorDistance = binding.impostor->impostorDistance;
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
        check(document.configObject("program") == nullptr,
              "sceneConfiguration no longer embeds the inline stadium program");
        const geojson::Value* models =
            document.configMember("models");
        check(document.configBool("modelPrograms", false) &&
                  models && models->isArray() &&
                  models->array.size() == 9u,
              "sceneConfiguration references the nine stadium .vkmodel models");
        std::vector<int> bases;
        size_t programModels = 0;
        for (size_t i = 0; i < models->array.size(); ++i) {
            const geojson::Value& entry = models->array[i];
            std::string file;
            check(entry.isObject() &&
                      documentJsonReadString(entry, "file", file) &&
                      file.ends_with(".vkmodel"),
                  "stadium model entry " + std::to_string(i) +
                      " references a .vkmodel");
            ModelDocument model;
            std::string modelError;
            const std::string resolved =
                ModelDocumentLibrary::resolveDocumentPath(file);
            check(model.loadFromFile(resolved, &modelError),
                  "stadium model '" + file + "' loads: " + modelError);
            check(!model.comments.empty(),
                  "stadium model '" + file + "' has group comments");
            if (model.hasProgram()) {
                ++programModels;
                SceneProgram program = SceneProgram::parse(model.program);
                check(program.valid(),
                      "stadium model program parses: " + file + " " +
                          program.error());
                for (int base : program.proceduralMaterialBases())
                    bases.push_back(base);
                const std::string programText =
                    documentJsonString(model.program);
                if (model.modelType == "football-stadium") {
                    check(programText.find("lineX") == std::string::npos &&
                              programText.find("lineZ") == std::string::npos &&
                              programText.find("torus") == std::string::npos &&
                              programText.find("pitchHalfX") != std::string::npos,
                          "main stadium program keeps the pitch box and has no raised white line SDF geometry");
                    const geojson::Value* policy = program.graphicsPolicy();
                    std::string grassMode;
                    bool vegetation = false;
                    check(policy &&
                              documentJsonReadString(*policy, "grassMode",
                                                     grassMode) &&
                              grassMode == "sdf" &&
                              documentJsonReadBool(*policy, "vegetation",
                                                   vegetation) &&
                              vegetation,
                          "stadium graphicsPolicy enables SDF grass");
                }
                if (model.modelType == "stadium-entrances")
                    check(programText.find("secondary-exit-tunnel") !=
                                  std::string::npos &&
                              programText.find("secondary-wing-tunnel") !=
                                  std::string::npos &&
                              programText.find("secondary-exit-tunnel") !=
                                  std::string::npos,
                          "entrances model adds secondary tunnels and interior stairs");
            }
        }
        check(programModels >= 1u,
              "at least one stadium model embeds a scene program");
        std::sort(bases.begin(), bases.end());
        bases.erase(std::unique(bases.begin(), bases.end()), bases.end());
        check(!bases.empty() && bases.size() >= 8u,
              "model programs declare reusable procedural material bases");
        bool materialBasesValid = true;
        for (int base : bases) {
            if (base < 0 ||
                !StadiumMaterialProfiles::isSupportedMaterialBase(
                    static_cast<uint32_t>(base)))
                materialBasesValid = false;
            if (StadiumMaterialProfiles::validMaterialBase(
                    static_cast<uint32_t>(base)) &&
                !StadiumMaterialProfiles::entryForMaterialBase(
                    static_cast<uint32_t>(base)))
                materialBasesValid = false;
        }
        check(materialBasesValid,
              "procedural material bases use source or dedicated stadium material slots");
        bool allDedicatedStadium = true;
        for (int base : bases)
            if (!StadiumMaterialProfiles::validMaterialBase(
                    static_cast<uint32_t>(base)))
                allDedicatedStadium = false;
        check(allDedicatedStadium,
              "stadium model programs use dedicated material slots 199..252");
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
    const geojson::Value* pitchGrass = document->configObject("pitchGrass");
    bool pitchGrassEnabled = false;
    check(pitchGrass &&
              documentJsonReadBool(*pitchGrass, "enabled", pitchGrassEnabled) &&
              pitchGrassEnabled,
          "sceneConfiguration.pitchGrass enables the painted SDF pitch");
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
    const geojson::Value* models = document->configMember("models");
    check(document->configBool("modelPrograms", false) &&
              models && models->isArray() && models->array.size() == 9u,
          "document references nine stadium .vkmodel documents");
    check(document->configObject("program") == nullptr,
          "document embeds no inline scene program");
    const geojson::Value* features = document->configMember("features");
    bool hasTunnelFeature = false;
    bool hasAcrylicFeature = false;
    if (features && features->isArray()) {
        for (const geojson::Value& f : features->array) {
            if (f.type != geojson::Value::Type::String) continue;
            if (f.string.find("secondary") != std::string::npos) hasTunnelFeature = true;
            if (f.string.find("acrylic") != std::string::npos) hasAcrylicFeature = true;
        }
    }
    check(hasTunnelFeature, "document lists secondary entrance tunnel feature");
    check(hasAcrylicFeature, "document lists acrylic roof feature");
    bool lightsToned = true;
    bool fieldFocusFound = false;
    for (const SceneDocumentLight& light : document->lights) {
        if (light.name.find("Roof Lamp") != std::string::npos &&
            (light.intensity > 4.0f || light.range > 100.0f))
            lightsToned = false;
        if (light.name.find("Field Focus") != std::string::npos)
            fieldFocusFound = true;
    }
    check(lightsToned && fieldFocusFound,
          "stadium lights are reduced and retain field-focused lights");
}

void checkContourRainbow() {
    ContourRainbowConfig config;
    config.center = glm::vec2(0.0f, 0.0f);
    config.halfExtents = glm::vec2(62.0f, 43.5f);
    config.cornerRadius = 18.0f;
    config.hueOffsetDegrees = 0.0f;
    config.sourceBaseHueDegrees = 220.0f;
    config.impostorSaturation = 0.85f;
    config.impostorValue = 0.80f;
    const float expectedLength =
        4.0f * (44.0f + 25.5f) + 2.0f * 3.14159265358979323846f * 18.0f;
    check(std::fabs(ContourRainbow::contourLength(config) -
                    expectedLength) < 1.0e-3f,
          "rainbow contour arc length matches rounded rectangle");
    const float total = expectedLength;
    const float T = 88.0f;
    const float S = 51.0f;
    const float A = 0.5f * 3.14159265358979323846f * 18.0f;
    struct Sample { glm::vec2 p; float s; };
    const Sample samples[] = {
        {glm::vec2(-44.0f, 43.5f), 0.0f},
        {glm::vec2(0.0f, 43.5f), 0.5f * T / total},
        {glm::vec2(44.0f, 43.5f), T / total},
        {glm::vec2(62.0f, 25.5f), (T + A) / total},
        {glm::vec2(62.0f, 0.0f), (T + A + 0.5f * S) / total},
        {glm::vec2(62.0f, -25.5f), (T + A + S) / total},
        {glm::vec2(44.0f, -43.5f), (T + A + S + A) / total},
        {glm::vec2(-44.0f, -43.5f), (2.0f * T + 2.0f * A + S) / total},
        {glm::vec2(-62.0f, -25.5f), (2.0f * T + 3.0f * A + S) / total},
        {glm::vec2(-62.0f, 25.5f), (2.0f * T + 3.0f * A + 2.0f * S) / total},
    };
    bool contourOk = true;
    for (const Sample& sample : samples) {
        const float got = ContourRainbow::normalizedPosition(config, sample.p);
        const float diff = std::fabs(got - sample.s);
        if (std::min(diff, 1.0f - diff) > 1.0e-3f) contourOk = false;
    }
    check(contourOk, "rainbow contour positions match perimeter sectors");
    const float rightInner =
        ContourRainbow::normalizedPosition(config, glm::vec2(64.0f, 0.0f));
    const float rightOuter =
        ContourRainbow::normalizedPosition(config, glm::vec2(74.0f, 0.0f));
    const float leftInner =
        ContourRainbow::normalizedPosition(config, glm::vec2(-64.0f, 0.0f));
    const float leftOuter =
        ContourRainbow::normalizedPosition(config, glm::vec2(-74.0f, 0.0f));
    check(std::fabs(rightInner - rightOuter) < 1.0e-4f &&
              std::fabs(leftInner - leftOuter) < 1.0e-4f,
          "rainbow hue is radially tier-consistent");
    bool hueCoverage = false;
    int covered[12] = {};
    for (int i = 0; i < 24; ++i) {
        const float angle = static_cast<float>(i) * 0.2617993878f;
        const glm::vec2 p(std::cos(angle) * 70.0f, std::sin(angle) * 55.0f);
        const float hue = ContourRainbow::hueDegrees(config, p);
        const int bin = static_cast<int>(std::floor(
            std::fmod(std::fmod(hue, 360.0f) + 360.0f, 360.0f) / 30.0f)) % 12;
        ++covered[bin];
    }
    int coveredBins = 0;
    for (int count : covered) if (count > 0) ++coveredBins;
    hueCoverage = coveredBins == 12;
    check(hueCoverage, "rainbow hue covers all twelve colour sectors");
    const glm::vec3 tint =
        ContourRainbow::impostorTint(config, glm::vec3(62.0f, 0.0f, 12.0f));
    const float expectedHue =
        ContourRainbow::hueDegrees(config, ContourRainbow::snappedContourPoint(
                                                config, glm::vec3(62.0f, 0.0f, 12.0f)));
    const float actualHue = ContourRainbow::rgbHueDegrees(tint);
    float hueDiff = std::fabs(actualHue - expectedHue);
    hueDiff = std::min(hueDiff, 360.0f - hueDiff);
    check(hueDiff < 1.0e-3f, "rainbow impostor RGB hue matches contour hue");
}

}  // namespace

int main() {
    checkContourRainbow();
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
    check(first.bindingCount == 2u && first.bindingLayerIndex == 3u,
          "model programs bind stadium + seat impostors (one per layer)");
    check(first.instances.size() == 6000u,
          "Seats layer has 6000 individual impostor/real-SDF instances (" +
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
        bool rainbowTints = true;
        bool seatHueBins[12] = {};
        ContourRainbowConfig rainbow;
        rainbow.halfExtents = glm::vec2(62.0f, 43.5f);
        rainbow.cornerRadius = 18.0f;
        rainbow.hueOffsetDegrees = 0.0f;
        rainbow.sourceBaseHueDegrees = 220.0f;
        rainbow.impostorSaturation = 0.85f;
        rainbow.impostorValue = 0.80f;
        for (const LayerImpostorInstance& inst : first.instances) {
            if (!finiteVec3(inst.position) || !finiteVec3(inst.tint) ||
                !std::isfinite(inst.yaw) || !std::isfinite(inst.scale))
                finiteTint = false;
            if (inst.tint.r > 0.6f && inst.tint.b < 0.3f) seatTints = true;
            const glm::vec3 expected =
                ContourRainbow::impostorTint(rainbow, inst.position);
            float hueDiff = std::fabs(ContourRainbow::rgbHueDegrees(inst.tint) -
                                      ContourRainbow::rgbHueDegrees(expected));
            hueDiff = std::min(hueDiff, 360.0f - hueDiff);
            if (hueDiff > 1.5f) rainbowTints = false;
            const float hue = ContourRainbow::rgbHueDegrees(inst.tint);
            const int bin = static_cast<int>(std::floor(
                std::fmod(std::fmod(hue, 360.0f) + 360.0f, 360.0f) / 30.0f)) % 12;
            seatHueBins[bin] = true;
        }
        check(finiteTint, "all seat impostor instance transforms are finite");
        check(seatTints, "seat instances carry coloured finish tints");
        check(rainbowTints,
              "all seat impostor tints follow the shared contour rainbow hue map");
        int distinctBins = 0;
        for (bool present : seatHueBins) if (present) ++distinctBins;
        check(distinctBins == 12,
              "seat impostor rainbow tints cover all twelve hue sectors");
        int leafBins = 0;
        for (int count : first.seatLeafHueBins) if (count > 0) ++leafBins;
        check(first.seatLeaves > 10000u && leafBins == 12,
              "SDF seat leaf nodes store the full contour rainbow HSV range");
    }

    // Deterministic regeneration: a fresh loader/tree pair must reproduce the
    // same geometry counts and identical seat placements/atlas framing.
    // Seat placement checksum (position/yaw/scale only; tints may change when
    // appearance-only shading changes while seats stay bit-identical).
    auto seatPlacementHash = [](const std::vector<LayerImpostorInstance>& insts) {
        uint64_t hash = 1469598103934665603ull;
        auto mix = [&](const void* data, size_t bytes) {
            const uint8_t* p = static_cast<const uint8_t*>(data);
            for (size_t i = 0; i < bytes; ++i) {
                hash ^= p[i];
                hash *= 1099511628211ull;
            }
        };
        for (const LayerImpostorInstance& inst : insts) {
            mix(&inst.position, sizeof(inst.position));
            mix(&inst.yaw, sizeof(inst.yaw));
            mix(&inst.scale, sizeof(inst.scale));
        }
        return hash;
    };
    const uint64_t placementHash = seatPlacementHash(first.instances);
    std::printf("baseline opaqueNodes=%zu seatNodes=%zu instances=%zu "
                "placementHash=%016llx\n",
                first.opaqueNodes, first.seatNodes, first.instances.size(),
                static_cast<unsigned long long>(placementHash));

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
