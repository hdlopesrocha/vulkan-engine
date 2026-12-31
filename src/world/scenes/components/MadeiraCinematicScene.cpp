#include "src/world/scenes/components/MadeiraCinematicScene.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/io/DocumentJson.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/core/settings/FoliageSettings.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/OctreeTransaction.hpp"
#include "src/geometry/octree/Simplifier.hpp"
#include "src/geometry/sdf/primitives/SatelliteDistance.hpp"
#include "src/world/scenes/BiomeForestBuildSettings.hpp"
#include "src/world/scenes/BiomeForestBuilder.hpp"
#include "src/world/scenes/BiomeTreeCache.hpp"
#include "src/world/scenes/BiomeTreeModel.hpp"
#include "src/world/scenes/MadeiraCinematicRiver.hpp"
#include "src/world/scenes/document/GeoReferenceDocument.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"
#include "src/world/trees/LayerFoliage.hpp"
#include "src/world/trees/TreeBiomeCatalog.hpp"
#include "src/world/trees/TreeHandler.hpp"
#include "src/world/trees/TreeMaterialStampPlan.hpp"
#include "src/world/trees/TreeImpostor.hpp"
#include "src/world/trees/TreeImpostorSpot.hpp"
#include "src/world/trees/TreeParameters.hpp"
#include "src/world/trees/document/TreeDocument.hpp"
#include "src/world/trees/document/TreeDocumentLibrary.hpp"
#include "src/world/trees/foliage/FoliageSystem.hpp"
#include "src/world/trees/foliage/FoliageTreeFamily.hpp"
#include "src/world/trees/species/TreeAgeStage.hpp"
#include "src/world/trees/species/TreeSpeciesId.hpp"
#include "src/world/trees/species/TreeSpeciesPresets.hpp"

namespace {

std::string lowerCopy(std::string text) {
    for (char& c : text) {
        c = static_cast<char>(
            std::tolower(static_cast<unsigned char>(c)));
    }
    return text;
}

std::vector<std::string> heightmapSources(const std::string& configured) {
    namespace fs = std::filesystem;
    std::vector<std::string> directories;
    const std::string resolved =
        GeoReferenceDocument::resolvePath(configured);
    if (!resolved.empty()) directories.push_back(resolved);
    if (!configured.empty()) {
        for (const fs::path& candidate :
             {fs::path("..") / configured, fs::path("../..") / configured,
              fs::path("bin") / configured}) {
            const std::string text = candidate.lexically_normal().generic_string();
            if (std::find(directories.begin(), directories.end(), text) ==
                directories.end()) {
                directories.push_back(text);
            }
        }
    }
    for (const std::string& directory : directories) {
        std::error_code error;
        if (!fs::is_directory(directory, error)) continue;
        std::vector<std::string> tiles;
        for (const fs::directory_entry& entry :
             fs::directory_iterator(directory, error)) {
            if (error) break;
            if (!entry.is_regular_file(error)) continue;
            if (entry.path().extension() != ".tif") continue;
            tiles.push_back(entry.path().string());
        }
        if (!tiles.empty()) {
            std::sort(tiles.begin(), tiles.end());
            return tiles;
        }
    }
    return {};
}

struct DeterministicRng {
    uint32_t state = 1u;

    explicit DeterministicRng(uint32_t seed) : state(seed ? seed : 1u) {}

    uint32_t nextU32() {
        uint32_t x = state;
        x ^= x << 13u;
        x ^= x >> 17u;
        x ^= x << 5u;
        state = x;
        return x;
    }

    float nextFloat() {
        return static_cast<float>(nextU32() >> 8u) /
               static_cast<float>(0x00ffffffu + 1u);
    }
};

uint32_t seedForLayer(uint32_t base, size_t index) {
    uint32_t value = base ^ (0x9e3779b9u *
                             static_cast<uint32_t>(index + 1u));
    value ^= value >> 16u;
    value *= 0x7feb352du;
    value ^= value >> 15u;
    return value ? value : 1u;
}

std::string documentHaystack(const TreeDocument& document) {
    std::string text;
    text += document.treeType;
    text += ' ';
    text += document.layerName;
    text += ' ';
    text += document.name;
    text += ' ';
    text += document.description;
    text += ' ';
    text += document.sourcePath;
    text += ' ';
    text += tree::treeSpeciesSlug(document.parameters.species);
    return lowerCopy(text);
}

bool matchesKeywords(const TreeDocument& document,
                     const std::vector<std::string>& keywords) {
    const std::string haystack = documentHaystack(document);
    for (const std::string& keyword : keywords) {
        if (!keyword.empty() && haystack.find(keyword) != std::string::npos)
            return true;
    }
    return false;
}

const TreeDocument* findAuthoredDocument(
    const TreeDocumentLibrary& library,
    const std::vector<std::string>& keywords,
    const std::vector<std::string>& fallbackTypes,
    const std::vector<std::string>& usedTypes) {
    for (const TreeDocument& document : library.documents()) {
        if (std::find(usedTypes.begin(), usedTypes.end(), document.treeType) !=
            usedTypes.end())
            continue;
        if (matchesKeywords(document, keywords)) return &document;
    }
    for (const std::string& type : fallbackTypes) {
        if (std::find(usedTypes.begin(), usedTypes.end(), type) !=
            usedTypes.end())
            continue;
        if (const TreeDocument* document = library.findByType(type))
            return document;
    }
    return nullptr;
}

tree::TreeParameters makeBananaFallbackParameters(int seed) {
    tree::TreeParameters params = tree::treeSpeciesParameters(
        tree::TreeSpeciesId::GenericShrub, tree::TreeAgeStage::Mature, seed);
    params.species = tree::TreeSpeciesId::GenericShrub;
    params.crownShape = tree::CrownShape::Ellipsoid;
    params.crownCenterY = 0.86f;
    params.crownRadiusXZ = 1.05f;
    params.crownRadiusY = 0.64f;
    params.trunkInitialHeight = 0.22f;
    params.rootRadius = 0.075f;
    params.attractorCount = 150;
    params.maxIterations = 200;
    params.maxNodes = 140;
    params.meshMinSize = 0.35f;
    params.foliage.enabled = true;
    params.foliage.density = 0.95f;
    params.foliage.minDepthFraction = 0.24f;
    params.foliage.minBranchOrder = 1;
    params.foliage.size = 0.30f;
    params.foliage.sizeJitter = 0.38f;
    params.foliage.lengthScale = 1.85f;
    params.foliage.widthScale = 1.35f;
    params.foliage.thickness = 0.45f;
    params.foliage.surfaceOnly = true;
    params.foliage.surfaceThreshold = 0.45f;
    params.foliage.maxClusters = 48;
    params.foliage.shape = tree::FoliageShape::Elliptic;
    params.foliage.primaryColor = glm::vec3(0.20f, 0.50f, 0.12f);
    params.foliage.secondaryColor = glm::vec3(0.46f, 0.70f, 0.22f);
    params.foliage.springDensityScale = 1.0f;
    params.foliage.autumnDensityScale = 0.95f;
    params.foliage.winterDensityScale = 0.75f;
    params.foliage.evergreen = true;
    params.foliage.seed = (seed % 997) + 1;
    return params;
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

} // namespace

MadeiraCinematicScene::MadeiraCinematicScene(
    const foliage::FoliageSettings& foliage,
    std::shared_ptr<sceneforest::BiomeTreeCache> treeCache)
    : inner_(foliage, treeCache),
      foliage_(foliage),
      treeCache_(std::move(treeCache)) {
    foregroundLayerIndices_.fill(static_cast<size_t>(-1));
}

void MadeiraCinematicScene::setSceneLayers(
    const std::vector<SceneLayerInfo>& layers) {
    foregroundLayerIndices_.fill(static_cast<size_t>(-1));
    for (size_t i = 0; i < layers.size(); ++i) {
        if (layers[i].name == kTropicalLayerName)
            foregroundLayerIndices_[0] = i;
        else if (layers[i].name == kBananaLayerName)
            foregroundLayerIndices_[1] = i;
        else if (layers[i].name == kRiparianLayerName)
            foregroundLayerIndices_[2] = i;
    }
    inner_.setSceneDocument(sceneDocumentRef());
    inner_.setSceneLayers(layers);
}

void MadeiraCinematicScene::loadScene(
    std::vector<Octree*>& octrees,
    std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
    std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) {
    inner_.setSceneDocument(sceneDocumentRef());
    inner_.loadScene(octrees, updateHandlers, deleteHandlers);
    buildForeground(octrees);
}

std::vector<SceneContentBuilder::LayerImpostorBinding>
MadeiraCinematicScene::layerImpostors() const {
    std::vector<LayerImpostorBinding> bindings = inner_.layerImpostors();
    for (size_t i = 0; i < kForegroundLayerCount; ++i) {
        if (foregroundImpostors_[i] &&
            foregroundLayerIndices_[i] != static_cast<size_t>(-1)) {
            bindings.push_back(
                {foregroundLayerIndices_[i], foregroundImpostors_[i]});
        }
    }
    return bindings;
}

std::vector<SceneContentBuilder::LayerFoliageBinding>
MadeiraCinematicScene::layerFoliage() const {
    std::vector<LayerFoliageBinding> bindings = inner_.layerFoliage();
    for (size_t i = 0; i < kForegroundLayerCount; ++i) {
        if (foregroundFoliage_[i] &&
            foregroundLayerIndices_[i] != static_cast<size_t>(-1)) {
            bindings.push_back(
                {foregroundLayerIndices_[i], foregroundFoliage_[i]});
        }
    }
    return bindings;
}

SceneCameraPose MadeiraCinematicScene::cameraPose() const {
    return inner_.cameraPose();
}

std::shared_ptr<sceneforest::SceneForestBuild>
MadeiraCinematicScene::takePendingSceneForest() {
    return inner_.takePendingSceneForest();
}


bool MadeiraCinematicScene::stampForegroundUnit(
    size_t layer, size_t layerIndex, Octree& target,
    const std::string& layerName, const std::string& sourceLabel,
    bool authored, treebiome::Family family,
    const std::shared_ptr<const sceneforest::BiomeTreeModel>& model,
    const std::vector<treeimpostor::Spot>& spots,
    const tree::TreeMaterialStampPlan* materialPlan,
    bool semanticStamp, int trunkMaterial,
    const glm::vec3& rootMin, float mapRootSize,
    const std::string& riverName, bool resetTargetLayer,
    std::atomic<bool>* cancel,
    const std::function<bool(const char*, size_t, size_t)>* testHook,
    std::string* error) {
    if (error) error->clear();
    auto fail = [&](const std::string& operation, size_t instance,
                    const std::string& detail, const std::string& rollback) {
        std::ostringstream out;
        out << "[MadeiraCinematic] foreground '" << layerName
            << "' unit=" << layerName << " layerIndex=" << layerIndex
            << " source=" << sourceLabel << " instance="
            << (instance < spots.size() ? std::to_string(instance)
                                        : std::string("n/a"))
            << " operation=" << operation << " error="
            << (detail.empty() ? "unknown error" : detail)
            << " rollback=" << rollback;
        std::cerr << out.str() << std::endl;
        if (error) *error = out.str();
        return false;
    };
    if (!model || !model->tree || !model->atlas) {
        return fail("asset_prepare", spots.size(),
                    "missing tree model or atlas", "not-required");
    }
    if (semanticStamp && (materialPlan == nullptr || !materialPlan->valid())) {
        return fail("material_preflight", spots.size(),
                    "semantic material plan is invalid", "not-required");
    }
    auto runTestHook = [&](const char* hookPhase, size_t instance) {
        return testHook == nullptr || !*testHook ||
               (*testHook)(hookPhase, layer, instance);
    };
    if (cancel != nullptr &&
        cancel->load(std::memory_order_acquire)) {
        return fail("cancel", spots.size(), "cancelled before first stamp",
                    "not-required");
    }
    if (!runTestHook("before_transaction", spots.size())) {
        return fail("before_transaction", spots.size(),
                    "injected before transaction", "not-required");
    }

    // Build unit-owned assets privately before mutation/publication. Any
    // exception here leaves the target octree and previously published units
    // untouched.
    auto impostor = std::make_shared<LayerImpostor>();
    impostor->atlasData = model->atlas;
    impostor->revision = model->atlas->revision;
    impostor->instances = treeimpostor::makeInstances(
        *model->atlas, spots, model->worldHeight);
    auto foliageAsset = std::make_shared<LayerFoliage>();
    foliageAsset->tree = model->tree;
    foliageAsset->family =
        static_cast<foliage::TreeFamily>(static_cast<int>(family));
    foliageAsset->seedBase = model->seedBase;
    foliageAsset->tint = glm::vec3(1.0f);
    foliageAsset->settingsHash = foliage::hashSettings(foliage_);
    foliageAsset->revision =
        model->atlas->revision ^
        static_cast<uint64_t>(0x4d414445u + layer);
    try {
        foliageAsset->cards = foliage::FoliageSystem::buildTemplate(
            *model->tree, foliageAsset->family, foliage_, model->seedBase, -1,
            foliageAsset->tint, model->foliageWindResponse);
    } catch (const std::exception& e) {
        return fail("asset_template", spots.size(), e.what(), "not-required");
    } catch (...) {
        return fail("asset_template", spots.size(), "unknown exception",
                    "not-required");
    }
    foliageAsset->transforms.reserve(impostor->instances.size());

    if (resetTargetLayer) {
        target.setMin(rootMin);
        target.setLength(mapRootSize);
        target.reset();
    }
    const size_t instanceCount = std::min(impostor->instances.size(),
                                          spots.size());
    OctreeTransaction transaction(target);
    std::string transactionError;
    if (!transaction.begin(&transactionError)) {
        return fail("begin_transaction", instanceCount,
                    transactionError, "not-required");
    }
    auto captureStats = [&]() {
        const OctreeTransaction::Stats st = transaction.stats();
        std::cout << "[MadeiraCinematic] unit transaction '" << layerName
                  << "': journal " << st.journalEntries << " entries/"
                  << st.journalBytes << " B, peak=" << st.peakJournalBytes
                  << " B, createdNodes=" << st.createdNodes
                  << ", deferredBlocks=" << st.deferredBlocks
                  << ", changedCubes=" << st.changedCubes
                  << ", begin=" << st.beginMs << " ms, finish="
                  << st.finishMs << " ms" << std::endl;
    };
    auto rollbackFailure = [&](size_t instance, const std::string& operation,
                               const std::string& detail) {
        std::string rollbackError;
        const bool rolledBack = transaction.active()
            ? transaction.rollback(&rollbackError)
            : false;
        captureStats();
        const std::string rollbackText = rolledBack
            ? std::string("completed")
            : std::string("FAILED: ") +
                  (rollbackError.empty() ? "unknown rollback error"
                                         : rollbackError);
        return fail(operation, instance, detail, rollbackText);
    };

    Octree::OctreeNodeDataHandler noop = [](const OctreeNodeData&) {};
    const Simplifier simplifier(0.05f);
    const int rawTrunkMaterial =
        trunkMaterial >= 0 ? trunkMaterial : treebiome::trunkMaterial(family);
    size_t stamped = 0;
    for (size_t i = 0; i < instanceCount; ++i) {
        if (cancel != nullptr &&
            cancel->load(std::memory_order_acquire)) {
            return rollbackFailure(i, "cancel",
                                   "cancelled before this instance");
        }
        if (!runTestHook("before_instance", i)) {
            return rollbackFailure(i, "before_instance",
                                   "injected before instance stamp");
        }
        if (cancel != nullptr &&
            cancel->load(std::memory_order_acquire)) {
            return rollbackFailure(i, "cancel",
                                   "cancelled before instance stamp");
        }
        const LayerImpostorInstance& instance = impostor->instances[i];
        const Transformation transform(glm::vec3(instance.scale),
                                       instance.position,
                                       glm::degrees(instance.yaw), 0.0f, 0.0f);
        try {
            if (semanticStamp) {
                std::string stampError;
                if (!model->tree->applyToOctree(
                        target, noop, noop, transform, *materialPlan,
                        simplifier, glm::vec2(1.0f, 1.0f), &stampError)) {
                    return rollbackFailure(
                        i, "semantic_stamp",
                        stampError.empty() ? "unknown error" : stampError);
                }
            } else {
                model->tree->applyToOctree(
                    target, noop, noop, transform, rawTrunkMaterial,
                    simplifier, glm::vec2(1.0f, 1.0f));
            }
        } catch (const std::exception& e) {
            return rollbackFailure(i, "stamp_exception", e.what());
        } catch (...) {
            return rollbackFailure(i, "stamp_exception",
                                   "unknown exception");
        }
        foliageAsset->transforms.push_back(transform);
        ++stamped;
        if (!runTestHook("after_instance", i)) {
            return rollbackFailure(i, "after_instance",
                                   "injected after instance stamp");
        }
        if (cancel != nullptr &&
            cancel->load(std::memory_order_acquire)) {
            return rollbackFailure(i, "cancel",
                                   "cancelled after instance stamp");
        }
    }
    if (!runTestHook("after_stamps", instanceCount)) {
        return rollbackFailure(instanceCount, "asset_finalize",
                               "injected asset finalization failure after stamps");
    }
    if (foliageAsset->transforms.size() != instanceCount ||
        impostor->instances.size() < instanceCount) {
        return rollbackFailure(instanceCount, "asset_finalize",
                               "unit asset record count mismatch");
    }
    if (!transaction.commit(&transactionError)) {
        captureStats();
        return fail("commit_transaction", instanceCount, transactionError,
                    "FAILED: commit did not complete");
    }
    captureStats();
    foregroundImpostors_[layer] = std::move(impostor);
    foregroundFoliage_[layer] = std::move(foliageAsset);
    std::cout << "[MadeiraCinematic] foreground '" << layerName << "': "
              << stamped << " instances, source=" << sourceLabel
              << (authored ? " (authored .vktree)" : " (generated fallback)")
              << ", river=" << riverName << ", terrain height range checked"
              << std::endl;
    if (error) error->clear();
    return true;
}

void MadeiraCinematicScene::buildForeground(std::vector<Octree*>& octrees) {
    const SceneDocument* document = sceneDocument();
    if (!document) return;
    if (std::getenv("VULKAN_NO_TREES") != nullptr) return;
    if (const char* env = std::getenv("VULKAN_MADEIRA_FOREGROUND");
        env != nullptr && env[0] == '0') {
        return;
    }
    if (const char* perFamily = std::getenv("VULKAN_TREES_PER_FAMILY");
        perFamily != nullptr && std::atol(perFamily) == 0) {
        return;
    }

    const geojson::Value* config = document->configMember("madeiraCinematic");
    if (config && config->isObject()) {
        bool enabled = true;
        if (documentJsonReadBool(*config, "enabled", enabled) && !enabled)
            return;
    } else if (document->sceneType != "madeira-river-cinematic") {
        return;
    }
    if (!treeCache_) {
        std::cerr << "[MadeiraCinematic] no tree model cache; tropical "
                     "foreground skipped"
                  << std::endl;
        return;
    }

    auto configNumber = [&](const char* key, double fallback) {
        double value = fallback;
        if (config && config->isObject() &&
            documentJsonReadNumber(*config, key, value) &&
            std::isfinite(value)) {
            return value;
        }
        return fallback;
    };
    auto configString = [&](const char* key, const std::string& fallback) {
        std::string value = fallback;
        if (config && config->isObject() &&
            documentJsonReadString(*config, key, value) && !value.empty())
            return value;
        return fallback;
    };

    const std::string riverName =
        configString("riverName", MadeiraCinematicRiver::kRiverName);
    const float corridorStartM =
        static_cast<float>(configNumber("corridorStartKm", 6.0) * 1000.0);
    const float corridorEndM =
        static_cast<float>(configNumber("corridorEndKm", 13.2) * 1000.0);
    const float focusStartRawM =
        static_cast<float>(configNumber("focusStartKm", 10.0) * 1000.0);
    const float focusEndRawM =
        static_cast<float>(configNumber("focusEndKm", 13.0) * 1000.0);
    const float minOffset =
        static_cast<float>(std::max(28.0, configNumber("minOffsetMeters", 34.0)));
    const float maxOffset =
        static_cast<float>(std::max<double>(
            minOffset + 10.0, configNumber("maxOffsetMeters", 150.0)));
    const uint32_t baseSeed = static_cast<uint32_t>(
        std::max(1.0, configNumber("seed", 20261223.0)));
    double foregroundScale = 1.0;
    if (const char* env = std::getenv("VULKAN_MADEIRA_FOREGROUND_SCALE")) {
        const double parsed = std::atof(env);
        if (std::isfinite(parsed) && parsed > 0.0) foregroundScale = parsed;
    }
    auto scaledCount = [&](const char* key, double fallback) {
        const double raw = configNumber(key, fallback) * foregroundScale;
        return std::clamp(static_cast<int>(std::lround(raw)), 0, 400);
    };
    const std::array<int, kForegroundLayerCount> counts{{
        scaledCount("tropicalTrees", 72.0),
        scaledCount("bananaPlants", 48.0),
        scaledCount("riparianTrees", 36.0),
    }};

    GeoReferenceDocument geo;
    std::string geoError;
    const std::string geoPath = document->configString(
        "georeference", "assets/geo/madeira.vkgeo");
    if (!geo.loadFromFile(
            GeoReferenceDocument::resolvePath(geoPath),
            &geoError)) {
        std::cerr << "[MadeiraCinematic] georeference load failed: " << geoError
                  << std::endl;
        return;
    }
    std::vector<glm::vec2> river;
    std::string riverError;
    if (!MadeiraCinematicRiver::loadWorldPolyline(
            geo, riverName, geo.waterData, river, &riverError)) {
        std::cerr << "[MadeiraCinematic] river polyline unavailable: "
                  << riverError << std::endl;
        return;
    }
    const float riverLength = MadeiraCinematicRiver::polylineLength(river);
    if (riverLength < 1000.0f || river.size() < 2) {
        std::cerr << "[MadeiraCinematic] river polyline too short; foreground "
                     "skipped"
                  << std::endl;
        return;
    }
    const float startM = std::clamp(corridorStartM, 0.0f, riverLength);
    const float endM =
        std::clamp(std::max(corridorEndM, corridorStartM + 100.0f), 0.0f,
                   riverLength);
    const float focusStartM = std::clamp(focusStartRawM, startM, endM);
    const float focusEndM = std::clamp(focusEndRawM, focusStartM, endM);

    const std::vector<std::string> sources =
        heightmapSources(geo.heightmapDirectory);
    if (sources.empty()) {
        std::cerr << "[MadeiraCinematic] no heightmap tiles for foreground "
                     "placement"
                  << std::endl;
        return;
    }
    const float extentX = static_cast<float>(geo.extentX);
    const float extentZ = static_cast<float>(geo.extentZ);
    const BoundingBox mapBox(
        glm::vec3(-extentX, static_cast<float>(geo.minY), -extentZ),
        glm::vec3(extentX, static_cast<float>(geo.maxY), extentZ));
    const float mapRootSize = static_cast<float>(geo.mapRootSize);
    const glm::vec3 mapCenter = mapBox.getCenter();
    const glm::vec3 rootMin(-0.5f * mapRootSize,
                            mapCenter.y - 0.5f * mapRootSize,
                            -0.5f * mapRootSize);
    auto satellite = std::make_shared<SatelliteDistance>(
        sources, mapBox,
        glm::dvec2(geo.centerEasting, geo.centerNorthing), geo.targetSrs,
        static_cast<float>(geo.pixelSize),
        static_cast<float>(geo.minElevation),
        static_cast<float>(geo.maxElevation));
    if (!satellite->isLoaded()) {
        std::cerr << "[MadeiraCinematic] DEM load failed for foreground: "
                  << satellite->error() << std::endl;
        return;
    }

    TreeDocumentLibrary library;
    std::string libraryError;
    const bool haveLibrary = library.loadBuiltins(&libraryError);
    if (!haveLibrary && !libraryError.empty()) {
        std::cout << "[MadeiraCinematic] authored tree library unavailable ("
                  << libraryError << "); using generated fallbacks"
                  << std::endl;
    }

    sceneforest::BuildSettings settings =
        sceneforest::makeBuildSettings(foliage_);
    settings.treeUvScale = glm::vec2(1.0f, 1.0f);

    struct LayerSpec {
        const char* layerName = "";
        std::vector<std::string> keywords;
        std::vector<std::string> fallbackTypes;
        float offsetScale = 1.0f;
        float maxHeight = 650.0f;
        float fallbackWorldHeight = 12.0f;
        tree::TreeSpeciesId fallbackSpecies = tree::TreeSpeciesId::CorkOak;
        tree::TreeAgeStage fallbackAge = tree::TreeAgeStage::Mature;
    };
    const std::array<LayerSpec, kForegroundLayerCount> specs{{
        {kTropicalLayerName,
         {"canary-laurel", "canary laurel", "laurel", "canela", "mahogany",
          "mogno", "madeira-til", "madeira til", "til-tree"},
         {"cork-oak-old", "eucalyptus-mature"},
         1.0f,
         650.0f,
         16.0f,
         tree::TreeSpeciesId::CorkOak,
         tree::TreeAgeStage::Old},
        {kBananaLayerName,
         {"banana", "bananeira", "musa"},
         {},
         0.55f,
         450.0f,
         3.8f,
         tree::TreeSpeciesId::GenericShrub,
         tree::TreeAgeStage::Mature},
        {kRiparianLayerName,
         {"madeira-til", "heather", "urze", "juniper", "zimbro", "white-willow",
          "willow", "figueira", "fig"},
         {"eucalyptus-mature", "cork-oak-middle-aged"},
         0.68f,
         520.0f,
         9.0f,
         tree::TreeSpeciesId::Willow,
         tree::TreeAgeStage::Mature},
    }};

    std::vector<std::string> usedTypes;
    for (size_t layer = 0; layer < kForegroundLayerCount; ++layer) {
        const size_t layerIndex = foregroundLayerIndices_[layer];
        if (layerIndex == static_cast<size_t>(-1) ||
            layerIndex >= octrees.size() || octrees[layerIndex] == nullptr) {
            std::cout << "[MadeiraCinematic] foreground layer '"
                      << specs[layer].layerName
                      << "' missing; skipping its placement" << std::endl;
            continue;
        }
        if (counts[layer] <= 0) continue;
        const LayerSpec& spec = specs[layer];
        DeterministicRng rng(seedForLayer(baseSeed, layer));
        std::vector<treeimpostor::Spot> spots;
        spots.reserve(static_cast<size_t>(counts[layer]));
        const int maxAttempts = std::max(64, counts[layer] * 12);
        for (int attempt = 0;
             attempt < maxAttempts &&
             spots.size() < static_cast<size_t>(counts[layer]);
             ++attempt) {
            float distance = 0.0f;
            if (rng.nextFloat() < 0.74f && focusEndM > focusStartM + 10.0f) {
                distance =
                    focusStartM + (focusEndM - focusStartM) * rng.nextFloat();
            } else {
                distance = startM + (endM - startM) * rng.nextFloat();
            }
            glm::vec2 point(0.0f);
            glm::vec2 tangent(0.0f, 1.0f);
            if (!MadeiraCinematicRiver::samplePolyline(river, distance, point,
                                                       tangent))
                continue;
            glm::vec2 normal(-tangent.y, tangent.x);
            const float side = rng.nextFloat() < 0.5f ? -1.0f : 1.0f;
            const float maxForLayer =
                std::min(maxOffset * spec.offsetScale, maxOffset);
            const float minForLayer = std::min(minOffset, maxForLayer);
            const float u = rng.nextFloat();
            const float offset =
                minForLayer +
                (maxForLayer - minForLayer) * std::pow(u, 1.25f);
            const float x = point.x + normal.x * side * offset;
            const float z = point.y + normal.y * side * offset;
            if (!std::isfinite(x) || !std::isfinite(z)) continue;
            if (std::fabs(x) > extentX - 120.0f ||
                std::fabs(z) > extentZ - 120.0f)
                continue;
            const float height = satellite->getHeightAt(x, z);
            if (!std::isfinite(height) || height <= 2.0f ||
                height > spec.maxHeight)
                continue;
            const float slopeSample = std::max(
                std::max(std::fabs(satellite->getHeightAt(x + 12.0f, z) - height),
                         std::fabs(satellite->getHeightAt(x - 12.0f, z) - height)),
                std::max(std::fabs(satellite->getHeightAt(x, z + 12.0f) - height),
                         std::fabs(satellite->getHeightAt(x, z - 12.0f) -
                                  height)));
            if (slopeSample > 18.0f) continue;
            treeimpostor::Spot spot;
            spot.position = glm::vec3(x, height, z);
            spot.normal = glm::vec3(0.0f, 1.0f, 0.0f);
            spot.yaw = rng.nextFloat() * 6.28318530718f;
            spot.scale = 0.82f + 0.36f * rng.nextFloat();
            spot.material = -1;
            spot.generation = 0;
            spots.push_back(spot);
        }
        if (spots.empty()) {
            std::cout << "[MadeiraCinematic] foreground layer '"
                      << spec.layerName << "' has no valid placements"
                      << std::endl;
            continue;
        }

        std::shared_ptr<const sceneforest::BiomeTreeModel> model;
        treebiome::Family family = treebiome::Family::Cork;
        std::string sourceLabel;
        bool authored = false;
        const TreeDocument* authoredDoc = nullptr;
        if (haveLibrary) {
            authoredDoc = findAuthoredDocument(
                library, spec.keywords, spec.fallbackTypes, usedTypes);
        }
        if (authoredDoc != nullptr) {
            family = familyForFoliage(
                foliage::foliageFamilyForSpecies(authoredDoc->parameters.species));
            model = treeCache_->getOrBuildAuthoredModel(
                *authoredDoc, family, settings, nullptr,
                "MadeiraCinematicForeground");
            sourceLabel = authoredDoc->treeType;
            authored = true;
            usedTypes.push_back(authoredDoc->treeType);
        }
        if (!model) {
            tree::TreeParameters params;
            float worldHeight = spec.fallbackWorldHeight;
            if (layer == 1) {
                params = makeBananaFallbackParameters(
                    static_cast<int>(seedForLayer(baseSeed, layer) % 100000u));
                family = treebiome::Family::Cork;
                worldHeight = 3.8f;
                sourceLabel = "generated-banana-broadleaf";
            } else {
                params = tree::treeSpeciesParameters(
                    spec.fallbackSpecies, spec.fallbackAge,
                    static_cast<int>(seedForLayer(baseSeed, layer) % 100000u));
                params.generationLod = tree::TreeGenerationLod::Medium;
                params.maxNodes =
                    std::min(params.maxNodes,
                             layer == 2 ? 160 : 200);
                params.foliage.maxClusters =
                    std::min(params.foliage.maxClusters,
                             layer == 2 ? 120 : 150);
                params.meshMinSize = layer == 2 ? 0.45f : 0.70f;
                family = layer == 2 ? treebiome::Family::Eucalyptus
                                    : treebiome::Family::Cork;
                sourceLabel = layer == 2 ? "generated-willow"
                                         : "generated-broadleaf";
            }
            // Generated foreground fallbacks are synthetic editor/cinematic
            // models, not authored .vktree semantic assets. Explicitly clear
            // their preset default binding and use the documented legacy raw
            // material policy rather than pretending they are authored
            // semantic bindings.
            params.materials = {};
            model = treeCache_->getOrBuildModel(params, worldHeight, family,
                                                settings, nullptr,
                                                "MadeiraCinematicForeground");
            authored = false;
            std::cout << "[MadeiraCinematic] foreground '" << spec.layerName
                      << "': generated fallback uses explicit legacy raw "
                         "material policy (empty semantic binding)"
                      << std::endl;
        }
        if (!model || !model->tree || !model->atlas) {
            std::cerr << "[MadeiraCinematic] foreground model build failed for '"
                      << spec.layerName << "'" << std::endl;
            continue;
        }
        tree::TreeMaterialStampPlan materialPlan;
        bool semanticStamp = false;
        if (!model->materials.empty()) {
            std::string planError;
            if (!tree::TreeMaterialStampPlan::build(
                    model->materials, materialPlan, &planError)) {
                std::cerr << "[MadeiraCinematic] foreground '" << spec.layerName
                          << "' source=" << sourceLabel
                          << " semantic material preflight failed: "
                          << planError << std::endl;
                continue;
            }
            semanticStamp = true;
            treeCache_->requestMaterialActivation(materialPlan);
        }

        const int trunkMaterial =
            model->trunkMaterial >= 0 ? model->trunkMaterial
                                      : treebiome::trunkMaterial(family);
        std::string unitError;
        if (!stampForegroundUnit(
                layer, layerIndex, *octrees[layerIndex], spec.layerName,
                sourceLabel, authored, family, model, spots,
                semanticStamp ? &materialPlan : nullptr, semanticStamp,
                trunkMaterial, rootMin, mapRootSize, riverName, true, nullptr,
                nullptr, &unitError)) {
            std::cerr << "[MadeiraCinematic] foreground '" << spec.layerName
                      << "' skipped after transactional stamp failure"
                      << std::endl;
        }
    }
}
