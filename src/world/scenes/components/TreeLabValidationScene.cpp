#include "src/world/scenes/components/TreeLabValidationScene.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/math/geometry/Transformation.hpp"
#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/Simplifier.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"
#include "src/world/trees/TreeGeometry.hpp"
#include "src/world/scenes/BiomeForestBuildSettings.hpp"
#include "src/world/scenes/BiomeTreeCache.hpp"
#include "src/world/scenes/BiomeTreeModel.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"
#include "src/world/trees/LayerFoliage.hpp"
#include "src/world/trees/TreeBiomeCatalog.hpp"
#include "src/world/trees/TreeHandler.hpp"
#include "src/world/trees/TreeMaterialStampPlan.hpp"
#include "src/world/trees/TreeImpostor.hpp"
#include "src/world/trees/TreeImpostorSpot.hpp"
#include "src/world/trees/TreeValidationCatalog.hpp"
#include "src/world/trees/TreeValidationCamera.hpp"
#include "src/world/trees/TreeValidationEntry.hpp"
#include "src/world/trees/document/TreeDocument.hpp"
#include "src/world/trees/document/TreeDocumentLibrary.hpp"
#include "src/world/trees/foliage/FoliageSystem.hpp"
#include "src/world/trees/foliage/FoliageTreeFamily.hpp"
#include "src/world/trees/species/TreeAgeStage.hpp"
#include "src/world/trees/species/TreeSpeciesId.hpp"

namespace {

std::string lowerCopy(std::string text) {
    for (char& c : text) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return text;
}

bool parseIntStrict(const std::string& text, int& out) {
    if (text.empty()) return false;
    char* end = nullptr;
    const long value = std::strtol(text.c_str(), &end, 10);
    if (!end || *end != '\0') return false;
    out = static_cast<int>(value);
    return true;
}

treebiome::Family familyForFoliage(foliage::TreeFamily family) {
    switch (family) {
        case foliage::TreeFamily::CorkOak: return treebiome::Family::Cork;
        case foliage::TreeFamily::Eucalyptus:
            return treebiome::Family::Eucalyptus;
        case foliage::TreeFamily::Pine: return treebiome::Family::Pine;
        default: return treebiome::Family::Cork;
    }
}

const tree::TreeValidationEntry* entryFor(int species, int stage) {
    if (species < 0 || stage < 0 ||
        species >= static_cast<int>(tree::kTreeSpeciesCount) ||
        stage >= static_cast<int>(tree::kTreeAgeStageCount))
        return nullptr;
    const auto entries = tree::TreeValidationCatalog::entries();
    const size_t index = static_cast<size_t>(species) *
                             static_cast<size_t>(tree::kTreeAgeStageCount) +
                         static_cast<size_t>(stage);
    if (index >= entries.size()) return nullptr;
    return &entries[index];
}

int speciesIndexFromText(const std::string& text) {
    int value = 0;
    if (parseIntStrict(text, value) && value >= 0 &&
        value < static_cast<int>(tree::kTreeSpeciesCount))
        return value;
    const std::string needle = lowerCopy(text);
    for (int i = 0; i < static_cast<int>(tree::kTreeSpeciesCount); ++i) {
        const auto id = static_cast<tree::TreeSpeciesId>(i);
        if (lowerCopy(tree::treeSpeciesSlug(id)) == needle ||
            lowerCopy(tree::treeSpeciesName(id)) == needle)
            return i;
    }
    return -1;
}

int stageIndexFromText(const std::string& text) {
    int value = 0;
    if (parseIntStrict(text, value) && value >= 0 &&
        value < static_cast<int>(tree::kTreeAgeStageCount))
        return value;
    const std::string needle = lowerCopy(text);
    for (int i = 0; i < static_cast<int>(tree::kTreeAgeStageCount); ++i) {
        if (lowerCopy(tree::treeAgeStageName(
                static_cast<tree::TreeAgeStage>(i))) == needle)
            return i;
    }
    if (needle == "sapling") return 0;
    if (needle == "young") return 1;
    if (needle == "mature") return 2;
    if (needle == "old") return 3;
    if (needle == "ancient") return 4;
    return -1;
}

std::string envOr(const char* name) {
    const char* value = std::getenv(name);
    return value && *value ? std::string(value) : std::string();
}

} // namespace

TreeLabValidationScene::TreeLabValidationScene(
    const foliage::FoliageSettings& foliage,
    std::shared_ptr<sceneforest::BiomeTreeCache> treeCache)
    : foliage_(foliage), treeCache_(std::move(treeCache)) {
    stageLayerIndices_.fill(static_cast<size_t>(-1));
}

void TreeLabValidationScene::setSceneLayers(
    const std::vector<SceneLayerInfo>& layers) {
    stageLayerIndices_.fill(static_cast<size_t>(-1));
    groundLayerIndex_ = static_cast<size_t>(-1);
    for (size_t i = 0; i < layers.size(); ++i) {
        if (layers[i].name == "Opaque") groundLayerIndex_ = i;
        for (size_t s = 0; s < kStageCount; ++s) {
            if (layers[i].name == kStageLayerNames[s])
                stageLayerIndices_[s] = i;
        }
    }
}

glm::vec3 TreeLabValidationScene::stagePosition(int stageIndex) {
    const int clamped = std::clamp(stageIndex, 0, 4);
    return glm::vec3(
        (static_cast<float>(clamped) - 2.0f) * kStageSpacing, 0.0f, 0.0f);
}

int TreeLabValidationScene::selectedSpeciesIndex(
    const SceneDocument& document) {
    std::string text = envOr("VULKAN_TREE_VALIDATION_SPECIES");
    if (text.empty())
        text = document.configString("defaultSpecies", "cork-oak");
    const int index = speciesIndexFromText(text);
    return index >= 0 ? index : 0;
}

int TreeLabValidationScene::selectedStageIndex(
    const SceneDocument& document) {
    std::string text = envOr("VULKAN_TREE_VALIDATION_STAGE");
    if (text.empty())
        text = document.configString("defaultStage", "mature");
    const int index = stageIndexFromText(text);
    return index >= 0 ? index : 2;
}

int TreeLabValidationScene::selectedCameraIndex(
    const SceneDocument& document) {
    std::string text = envOr("VULKAN_TREE_VALIDATION_VIEW");
    if (text.empty())
        text = document.configString("defaultView", "three-quarter");
    const std::string needle = lowerCopy(text);
    const auto cameras = tree::TreeValidationCatalog::cameras();
    int numeric = 0;
    if (parseIntStrict(text, numeric) && numeric >= 0 &&
        numeric < static_cast<int>(cameras.size()))
        return numeric;
    for (size_t i = 0; i < cameras.size(); ++i) {
        if (cameras[i].name && lowerCopy(cameras[i].name) == needle)
            return static_cast<int>(i);
    }
    for (size_t i = 0; i < cameras.size(); ++i) {
        if (lowerCopy(treeValidationCameraKindName(cameras[i].kind)) ==
            needle)
            return static_cast<int>(i);
    }
    return 2;
}

SceneCameraPose TreeLabValidationScene::cameraPose(
    const SceneDocument& document) {
    const int species = selectedSpeciesIndex(document);
    const int stage = selectedStageIndex(document);
    const tree::TreeValidationEntry* entry = entryFor(species, stage);
    if (!entry) return {};
    const auto cameras = tree::TreeValidationCatalog::cameras();
    const int cameraIndex = selectedCameraIndex(document);
    if (cameraIndex < 0 || cameraIndex >= static_cast<int>(cameras.size()))
        return {};
    const tree::TreeValidationCamera& camera =
        cameras[static_cast<size_t>(cameraIndex)];
    const float height = std::max(1.0f, entry->worldHeight);
    const glm::vec3 root = stagePosition(stage);
    const glm::vec3 target =
        root + glm::vec3(0.0f, height * camera.targetHeightFraction, 0.0f);
    const float yaw = glm::radians(camera.yawDeg);
    const float pitch = glm::radians(camera.pitchDeg);
    const glm::quat orientation =
        glm::angleAxis(yaw, glm::vec3(0.0f, 1.0f, 0.0f)) *
        glm::angleAxis(pitch, glm::vec3(1.0f, 0.0f, 0.0f));
    const glm::vec3 forward =
        orientation * glm::vec3(0.0f, 0.0f, -1.0f);
    // The preset focal lengths are authored for the preset FOV; the app
    // default camera is 60 degrees vertical, so scale the distance to keep the
    // same framing fraction.
    const float fovScale =
        std::tan(glm::radians(camera.fovDeg * 0.5f)) /
        std::tan(glm::radians(60.0f * 0.5f));
    const float distance =
        std::max(0.25f, height * camera.distanceScale * fovScale);
    const glm::vec3 position = target - forward * distance;
    SceneCameraPose pose = makeSceneCameraPose(
        position, camera.yawDeg, camera.pitchDeg, 0.0f);
    pose.farPlane = 4000.0f;
    return pose;
}

SceneCameraPose TreeLabValidationScene::cameraPose() const {
    if (const SceneDocument* document = sceneDocument())
        return cameraPose(*document);
    return {};
}

void TreeLabValidationScene::loadScene(
    std::vector<Octree*>& octrees,
    std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
    std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) {
    const SceneDocument* document = sceneDocument();
    if (!document) {
        std::cerr << "[TreeLabValidation] no scene document; skipping trees\n";
        return;
    }
    const int species = selectedSpeciesIndex(*document);
    const auto entries = tree::TreeValidationCatalog::entries();
    const size_t baseEntry = static_cast<size_t>(species) *
                             static_cast<size_t>(tree::kTreeAgeStageCount);
    if (baseEntry >= entries.size()) return;

    const float rootHalf = static_cast<float>(
        std::max(16.0, [&]() {
            double value = 128.0;
            if (const geojson::Value* node =
                    document->configMember("rootHalfExtent");
                node && node->type == geojson::Value::Type::Number)
                value = node->number;
            return value;
        }()));
    Octree::OctreeNodeDataHandler noop = [](const OctreeNodeData&) {};
    Octree::OctreeNodeDataHandler update =
        !updateHandlers.empty() && updateHandlers[0] ? updateHandlers[0] : noop;
    Octree::OctreeNodeDataHandler remove =
        !deleteHandlers.empty() && deleteHandlers[0] ? deleteHandlers[0] : noop;

    const auto cameras = tree::TreeValidationCatalog::cameras();
    const int selectedCamera = selectedCameraIndex(*document);
    const bool showRoots =
        selectedCamera >= 0 &&
        selectedCamera < static_cast<int>(cameras.size()) &&
        cameras[static_cast<size_t>(selectedCamera)].showRoots;
    const std::string groundEnv = envOr("VULKAN_TREE_VALIDATION_GROUND");
    const bool groundVisible = !showRoots &&
        (groundEnv.empty() || (groundEnv != "0" && groundEnv != "false"));

    if (groundVisible && groundLayerIndex_ != static_cast<size_t>(-1) &&
        groundLayerIndex_ < octrees.size() && octrees[groundLayerIndex_]) {
        Octree& ground = *octrees[groundLayerIndex_];
        ground.setMin(glm::vec3(-rootHalf, -rootHalf, -rootHalf));
        ground.setLength(2.0f * rootHalf);
        ground.reset();
        // Thick slab: the top face stays at y=0 but the body must contain
        // octree sample corners below the surface (a 1 m slab aligned to the
        // 8 m tile grid can sit entirely between grid samples and read Empty).
        const float slabHalfThickness = 10.0f;
        const float slabExtent = rootHalf * 0.98f;
        const Transformation model(
            glm::vec3(slabExtent, slabHalfThickness, slabExtent),
            glm::vec3(0.0f, -slabHalfThickness, 0.0f), 0.0f, 0.0f, 0.0f);
        const BoxDistanceFunction box(model, 8.0f);
        const SimpleBrush brush(1);
        const TriplanarMappingPainter painter(glm::vec2(1.0f));
        ground.apply(AddSignedDistanceOperation(), box, brush, painter, 8.0f,
                     Simplifier(0.05f), update, remove);
    }

    sceneforest::BuildSettings settings =
        sceneforest::makeBuildSettings(foliage_);
    settings.treeUvScale = glm::vec2(1.0f, 1.0f);
    if (!treeCache_) treeCache_ = std::make_shared<sceneforest::BiomeTreeCache>();
    const Simplifier simplifier(0.05f);

    for (size_t stage = 0; stage < kStageCount; ++stage) {
        const size_t layerIndex = stageLayerIndices_[stage];
        if (layerIndex == static_cast<size_t>(-1) ||
            layerIndex >= octrees.size() || octrees[layerIndex] == nullptr) {
            std::cerr << "[TreeLabValidation] missing stage layer '"
                      << kStageLayerNames[stage] << "'; skipping\n";
            continue;
        }
        const tree::TreeValidationEntry& entry = entries[baseEntry + stage];
        TreeDocument treeDocument;
        std::string loadError;
        const std::string resolved =
            TreeDocumentLibrary::resolveDocumentPath(entry.treePath);
        if (!treeDocument.loadFromFile(resolved, &loadError)) {
            std::cerr << "[TreeLabValidation] failed loading "
                      << entry.treePath << ": " << loadError << '\n';
            continue;
        }
        const foliage::TreeFamily foliageFamily =
            foliage::foliageFamilyForSpecies(treeDocument.parameters.species);
        const treebiome::Family biomeFamily =
            familyForFoliage(foliageFamily);
        std::shared_ptr<const sceneforest::BiomeTreeModel> model =
            treeCache_->getOrBuildAuthoredModel(
                treeDocument, biomeFamily, settings, nullptr,
                "TreeLabValidation");
        if (!model || !model->tree) {
            std::cerr << "[TreeLabValidation] failed building model for "
                      << entry.treeType << '\n';
            continue;
        }
        tree::TreeMaterialStampPlan materialPlan;
        std::string planError;
        if (!tree::TreeMaterialStampPlan::build(
                treeDocument.parameters.materials, materialPlan, &planError)) {
            std::cerr << "[TreeLabValidation] stage=" << stage
                      << " treeType=" << entry.treeType
                      << " species=" << entry.speciesSlug
                      << " semantic material preflight failed: " << planError
                      << '\n';
            continue;
        }
        treeCache_->requestMaterialActivation(materialPlan);
        Octree& target = *octrees[layerIndex];
        target.setMin(glm::vec3(-rootHalf, -rootHalf, -rootHalf));
        target.setLength(2.0f * rootHalf);
        target.reset();
        const glm::vec3 position = stagePosition(static_cast<int>(stage));

        treeimpostor::Spot spot;
        spot.position = position;
        spot.normal = glm::vec3(0.0f, 1.0f, 0.0f);
        spot.yaw = 0.0f;
        spot.scale = 1.0f;
        spot.material = -1;
        spot.generation = 0;

        auto impostor = std::make_shared<LayerImpostor>();
        impostor->atlasData = model->atlas;
        impostor->revision = model->atlas ? model->atlas->revision : 0u;
        impostor->instances = treeimpostor::makeInstances(
            *model->atlas, std::vector<treeimpostor::Spot>{spot},
            model->worldHeight);
        // Authored .vktree skeleton nodes are stored in canonical model units;
        // the forest/foreground transform scales them to model.worldHeight via
        // the same factor makeInstances() computes for the impostor billboard.
        const float instanceScale = impostor->instances.empty()
            ? 1.0f : impostor->instances.front().scale;
        const Transformation treeTransform(glm::vec3(instanceScale), position,
                                           0.0f, 0.0f, 0.0f);
        // Authored validation-library documents carry canonical-unit skeletons
        // with a coarse default meshMinSize; stamp at a world-space validation
        // resolution so thin branches and roots keep their silhouette instead
        // of collapsing into coarse voxel blobs. The semantic stamp overload
        // retains the radius-floor based on handler.params.meshMinSize while
        // applying this explicit minimum-size override in one geometry/apply.
        const float minSize = std::clamp(
            treeDocument.worldHeight * 0.04f, 0.25f, 0.65f);
        std::string stampError;
        if (!model->tree->applyToOctree(
                target, noop, noop, treeTransform, materialPlan, simplifier,
                settings.treeUvScale, &stampError, minSize)) {
            std::cerr << "[TreeLabValidation] stage=" << stage
                      << " treeType=" << entry.treeType
                      << " species=" << entry.speciesSlug
                      << " semantic stamp failed: " << stampError << '\n';
            continue;
        }

        auto foliageAsset = std::make_shared<LayerFoliage>();
        foliageAsset->tree = model->tree;
        foliageAsset->family = foliageFamily;
        foliageAsset->seedBase = model->seedBase;
        foliageAsset->tint = glm::vec3(1.0f);
        foliageAsset->settingsHash = foliage::hashSettings(foliage_);
        foliageAsset->revision =
            impostor->revision ^
            static_cast<uint64_t>(0x54524545u + stage);
        foliageAsset->cards = foliage::FoliageSystem::buildTemplate(
            *model->tree, foliageFamily, foliage_, model->seedBase, -1,
            foliageAsset->tint, model->foliageWindResponse);
        foliageAsset->transforms.push_back(treeTransform);
        stageImpostors_[stage] = std::move(impostor);
        stageFoliage_[stage] = std::move(foliageAsset);
        std::cout << "[TreeLabValidation] species=" << entry.speciesSlug
                  << " stage=" << tree::treeAgeStageName(entry.ageStage)
                  << " height=" << entry.worldHeight << " m nodes="
                  << model->tree->stats.nodes << " clusters="
                  << model->tree->stats.foliageClusters << '\n';
    }
}

std::vector<SceneContentBuilder::LayerImpostorBinding>
TreeLabValidationScene::layerImpostors() const {
    std::vector<LayerImpostorBinding> bindings;
    for (size_t stage = 0; stage < kStageCount; ++stage) {
        if (stageLayerIndices_[stage] != static_cast<size_t>(-1) &&
            stageImpostors_[stage]) {
            bindings.push_back(
                {stageLayerIndices_[stage], stageImpostors_[stage]});
        }
    }
    return bindings;
}

std::vector<SceneContentBuilder::LayerFoliageBinding>
TreeLabValidationScene::layerFoliage() const {
    std::vector<LayerFoliageBinding> bindings;
    for (size_t stage = 0; stage < kStageCount; ++stage) {
        if (stageLayerIndices_[stage] != static_cast<size_t>(-1) &&
            stageFoliage_[stage]) {
            bindings.push_back(
                {stageLayerIndices_[stage], stageFoliage_[stage]});
        }
    }
    return bindings;
}
