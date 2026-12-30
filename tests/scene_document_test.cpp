// CPU contract test for the `.vkscene` scene document format and the built-in
// scene document library. Build/run: scripts/test_scene_documents.sh

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/scenes/OpenWorldTerrainSettings.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"
#include "src/world/scenes/document/SceneDocumentLibrary.hpp"
#include "src/world/scenes/document/GeoReferenceDocument.hpp"
#include "src/core/io/DocumentJson.hpp"

namespace {

int g_checks = 0;
int g_failures = 0;

void check(bool condition, const std::string& what) {
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::fprintf(stderr, "FAIL: %s\n", what.c_str());
    }
}

bool nearf(float a, float b, float eps = 1.0e-4f) {
    return std::fabs(a - b) <= eps;
}

std::string readText(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in),
                       std::istreambuf_iterator<char>());
}

geojson::Value objectValue() {
    geojson::Value value;
    value.type = geojson::Value::Type::Object;
    return value;
}

geojson::Value parsed(const std::string& text) {
    geojson::Value value;
    std::string error;
    if (!geojson::parse(text, value, error)) return geojson::Value{};
    return value;
}

void testBuiltins() {
    SceneDocumentLibrary library;
    std::string error;
    check(library.loadBuiltins(&error), "built-in scene document library loads");
    if (!error.empty()) std::fprintf(stderr, "library error: %s\n", error.c_str());
    check(library.documents().size() >= 45,
          "at least 45 built-in .vkscene documents loaded (" +
              std::to_string(library.documents().size()) + ")");

    const std::set<std::string> expected = {
        "empty", "main", "open-world", "dynamic-materials", "lisbon",
        "madeira", "madeira-river-cinematic", "desert", "test", "music",
        "pattern-test", "blend-test",
        "displacement-test", "visibility-test", "lighting-test",
        "surface-mapping", "sdf-materials", "realism", "wall-destruction",
        "real-brick-wall-destruction",
        "surface-effects-lab", "procedural-texture-lab",
        "brick-text-cinematic", "procedural-biome-text", "football-stadium",
        "football-stadium-human-walk", "human-character",
        "human-anatomy-validation", "human-locomotion-validation",
        "human-environment-interaction-validation",
        "human-social-interaction-validation",
        "tree-lab-validation", "volumetric-sunlight",
        "matrix-sphere", "water-environments", "brush-showcase"};
    for (const std::string& type : expected) {
        const SceneDocument* document = library.findByType(type);
        check(document != nullptr, "built-in scene document present: " + type);
        if (!document) continue;
        std::string validationError;
        check(document->validate(&validationError),
              "built-in document validates: " + type + " " + validationError);
        check(document->formatVersion == SceneDocument::kFormatVersion,
              "built-in document version is current: " + type);
        check(!document->requiredFeatures.empty(),
              "built-in document lists required features: " + type);
        check(!document->lights.empty(),
              "built-in document authors lights: " + type);
        check(type == "empty" ? !document->camera.valid : document->camera.valid,
              "built-in document camera presence: " + type);
        // Deterministic round-trip: serialized text and content hash stay
        // identical through deserialize -> serialize.
        const std::string text = document->serialize();
        SceneDocument loaded;
        std::string parseError;
        check(loaded.deserialize(text, &parseError),
              "built-in document round-trips: " + type + " " + parseError);
        check(loaded.serialize() == text,
              "built-in document canonical serialization stable: " + type);
        check(loaded.contentHash() == document->contentHash(),
              "built-in document content hash stable: " + type);
    }

    bool allBuiltinsRealWorldScale = true;
    bool mainKeepsLegacyScale = false;
    bool showcaseTerrainScale = false;
    for (const SceneDocument& document : library.documents()) {
        const geojson::Value* painter = document.configMember("painterScale");
        if (document.sceneType == "main") {
            mainKeepsLegacyScale = painter == nullptr;
            continue;
        }
        if (document.sceneType == "brush-showcase") {
            // 10 m triplanar cycle tuned for the showcase's 8-50 m authored
            // brush-landscape objects and the brush edits painted onto them.
            showcaseTerrainScale = painter && documentJsonIsFiniteNumber(*painter) &&
                nearf(static_cast<float>(painter->number), 0.1f);
            continue;
        }
        if (!painter || !documentJsonIsFiniteNumber(*painter) ||
            !nearf(static_cast<float>(painter->number), 1.0f))
            allBuiltinsRealWorldScale = false;
    }
    check(allBuiltinsRealWorldScale,
          "every built-in scene except main/brush-showcase authors sceneConfiguration.painterScale 1.0");
    check(mainKeepsLegacyScale,
          "main keeps its implicit historical 0.01 painterScale (100 m cycle)");
    check(showcaseTerrainScale,
          "brush-showcase authors 0.1 painterScale (10 m cycle) for its authored landscape");

    const SceneDocument* main = library.findByType("main");
    if (main) {
        check(main->displayName == "Main", "main display name");
        check(main->category == "Procedural Worlds", "main category");
        check(main->globalForest && !main->sceneForest,
              "main adopts the app-global forest");
        check(main->camera.valid && nearf(main->camera.position.x, -512.0f) &&
                  nearf(main->camera.position.y, 2048.0f) &&
                  nearf(main->camera.yawDeg, -90.0f),
              "main camera pose comes from document");
        check(main->lights.size() == 1 &&
                  main->lights[0].name == "Sun" &&
                  main->lights[0].type == SceneDocumentLight::Type::Directional,
              "main sun light comes from document");
        check(main->dynamicLayers.size() == 9 &&
                  main->dynamicLayers.front().global &&
                  main->dynamicLayers.front().id == 3 &&
                  main->dynamicLayers.front().name == "Cork Oak - Young",
              "main declares global forest layers");
        const geojson::Value* treeRef = documentJsonMember(
            main->dynamicLayers.front().extraFields, "tree");
        const geojson::Value* modelRef = documentJsonMember(
            main->dynamicLayers.front().extraFields, "model");
        check(treeRef && treeRef->type == geojson::Value::Type::String &&
                  treeRef->string.find(".vktree") != std::string::npos &&
                  modelRef && modelRef->type == geojson::Value::Type::String &&
                  modelRef->string.find(".vkmodel") != std::string::npos,
              "forest layers reference .vktree and generated .vkmodel");
        check(main->configFloat("terrain", 0.0f) == 0.0f &&
                  main->configMember("terrain") != nullptr,
              "main terrain configuration present");
        const geojson::Value* terrain = main->configMember("terrain");
        double radius = 0.0;
        check(terrain && documentJsonReadNumber(*terrain, "mapRadius", radius) &&
                  nearf(static_cast<float>(radius), 4096.0f),
              "main terrain mapRadius documented");
        check(main->configMember("waterLevel") != nullptr &&
                  main->configMember("infiniteTerrain") != nullptr,
              "main water/infinite terrain configuration present");
    }

    const SceneDocument* openWorld = library.findByType("open-world");
    if (openWorld) {
        check(openWorld->sceneForest && !openWorld->globalForest,
              "open-world scene forest policy");
        check(openWorld->dynamicLayers.size() == 9 &&
                  openWorld->dynamicLayers.front().role == "scene-forest" &&
                  !openWorld->dynamicLayers.front().global,
              "open-world declares scene-local forest layers");
        check(nearf(openWorld->camera.farPlane, 40960.0f),
              "open-world far plane documented");
        check(openWorld->terrainConfiguration.isObject() &&
                  openWorld->terrainConfiguration.find("algorithm") != nullptr,
              "open-world terrainConfiguration encoded");
        OpenWorldTerrainSettings terrain;
        terrain.readConfiguration(openWorld->terrainConfiguration);
        check(terrain.algorithm == OpenWorldTerrainAlgorithm::ClassicFbm,
              "open-world default algorithm is Classic fBM");
        check(nearf(terrain.classicFbm.ridgeAmplitude, 160.0f, 1.0e-3f),
              "open-world classic fBM ridge amplitude parsed");
    }

    const SceneDocument* lisbon = library.findByType("lisbon");
    if (lisbon) {
        check(lisbon->dynamicLayers.size() == 14,
              "lisbon declares 5 landmarks + 9 forest layers");
        std::set<int> ids;
        for (const SceneDocumentLayer& layer : lisbon->dynamicLayers) {
            ids.insert(layer.id);
        }
        check(ids.count(12) == 1 && ids.count(16) == 1 && ids.count(3) == 1 &&
                  ids.count(11) == 1,
              "lisbon layer ids reserved and unique");
        check(lisbon->dynamicLayers[0].role == "landmark" &&
                  lisbon->dynamicLayers[9].role == "scene-forest",
              "lisbon landmarks precede forest declaration");
        check(nearf(lisbon->camera.farPlane, 80000.0f),
              "lisbon far plane documented");
        check(lisbon->assets.assets.size() == 2,
              "lisbon asset manifest lists OSM forest/water data");
        check(lisbon->configString("georeference", "") ==
                  "assets/geo/lisbon.vkgeo",
              "lisbon points at its .vkgeo georeference document");
        check(!lisbon->configMember("centerEasting") &&
                  !lisbon->configMember("targetSrs") &&
                  !lisbon->configMember("heightmapDirectory"),
              "lisbon sceneConfiguration no longer embeds georeference fields");
    }

    const SceneDocument* madeira = library.findByType("madeira");
    if (madeira) {
        check(madeira->configString("georeference", "") ==
                  "assets/geo/madeira.vkgeo",
              "madeira points at its .vkgeo georeference document");
        check(!madeira->configMember("centerEasting") &&
                  !madeira->configMember("oceanHalfExtent") &&
                  !madeira->configMember("utmZone"),
              "madeira sceneConfiguration no longer embeds georeference fields");
    }

    const SceneDocument* test = library.findByType("test");
    if (test) {
        check(test->testShapePicker && !test->musicReactive && test->editable,
              "test presentation flags");
        check(test->lights.size() == 2, "test studio key + warm fill");
        check(test->objects.empty() && test->configMember("defaultShape"),
              "test document declares default shape config");
    }

    const SceneDocument* brickText = library.findByType("brick-text-cinematic");
    if (brickText) {
        check(brickText->configString("text", "") == "v0.5.1",
              "brick-text-cinematic authors v0.5.1 brick-sign text");
    }
    const SceneDocument* biomeText = library.findByType("procedural-biome-text");
    if (biomeText) {
        check(nearf(biomeText->configFloat("mappingScale", 0.0f), 0.14f,
                    1.0e-5f),
              "procedural-biome-text scales mappingScale inversely to 0.14");
    }

    const SceneDocument* music = library.findByType("music");
    if (music) {
        check(music->musicReactive, "music scene reactive flag");
        check(music->objects.size() == 7,
              "music capsules live in scene objects array");
        check(music->configInt("patternSlotCount", 0) == 9,
              "music pattern slot count documented");
        check(music->lights.size() == 2, "music two authored lights");
    }

    const SceneDocument* lighting = library.findByType("lighting-test");
    if (lighting) {
        check(lighting->lights.size() == 6, "lighting-test 6 lights");
        size_t points = 0;
        for (const SceneDocumentLight& light : lighting->lights) {
            if (light.type == SceneDocumentLight::Type::Point) ++points;
        }
        check(points == 5, "lighting-test 5 point lights");
    }

    const SceneDocument* lab = library.findByType("surface-effects-lab");
    if (lab) {
        check(lab->objects.size() == 33, "surface-effects-lab 33 objects (32 samples + floor)");
        check(lab->configInt("materialBase", 0) == 254 &&
                  lab->configInt("materialCount", 0) == 33,
              "surface-effects-lab reserved material range");
    }

    const SceneDocument* proceduralLab = library.findByType("procedural-texture-lab");
    if (proceduralLab) {
        check(!proceduralLab->editable, "procedural lab non-editable flag");
        check(proceduralLab->lights.size() == 3,
              "procedural lab studio rig authored in document");
        check(proceduralLab->camera.valid &&
                  proceduralLab->camera.farPlane == 8000.0f,
              "procedural lab camera present");
    }
}

void testUnknownFieldsAndVersions() {
    SceneDocumentLibrary library;
    std::string error;
    check(library.loadBuiltins(&error), "library loads for format mutations");
    const SceneDocument* main = library.findByType("main");
    if (!main) return;
    geojson::Value root = parsed(main->serialize());
    geojson::Value custom = objectValue();
    geojson::Value text;
    text.type = geojson::Value::Type::String;
    text.string = "preserve-me";
    documentJsonSetMember(custom, "note", text);
    documentJsonSetMember(root, "vendorExtension", custom);

    SceneDocument loaded;
    check(loaded.deserialize(documentJsonString(root), &error),
          "unknown top-level scene field accepted");
    geojson::Value node = parsed(loaded.serialize());
    check(documentJsonMember(node, "vendorExtension") != nullptr,
          "unknown top-level scene field preserved on export");
    check(loaded.serialize().find("preserve-me") != std::string::npos,
          "unknown field payload preserved");
    check(loaded.contentHash() != main->contentHash(),
          "unknown field changes content hash");

    geojson::Value future = parsed(main->serialize());
    documentJsonSetMember(future, "version", [&] {
        geojson::Value v;
        v.type = geojson::Value::Type::Number;
        v.number = 2;
        return v;
    }());
    SceneDocument bad;
    check(!bad.deserialize(documentJsonString(future), &error) &&
              error.find("newer") != std::string::npos,
          "future scene version rejected");

    check(!bad.deserialize("{not json", &error), "malformed scene JSON rejected");
    check(!bad.deserialize("{\"format\":\"other\",\"version\":1}", &error),
          "unknown scene format rejected");
    check(!bad.deserialize("{\"format\":\"vulkan-scene\",\"version\":1}",
                           &error),
          "missing sceneType/sceneName rejected");
    geojson::Value missingName = parsed(main->serialize());
    if (geojson::Value* member = documentJsonMutableMember(missingName, "sceneName"))
        member->type = geojson::Value::Type::Null;
    check(!bad.deserialize(documentJsonString(missingName), &error),
          "missing sceneName rejected");
}

void testValidationRejections() {
    SceneDocument document;
    document.sceneType = "empty";
    document.sceneName = "Validation";
    std::string error;
    check(document.validate(&error), "fresh scene document validates");
    check(document.extraFields.isObject(),
          "default extra fields is an object");
    check(!document.deserialize("{\"format\":\"vulkan-scene\",\"version\":1,"
                                "\"sceneType\":\"empty\",\"sceneName\":\"A\","
                                "\"sceneConfiguration\":{\"octree\":[]}}",
                                &error),
          "forbidden octree payload rejected");

    geojson::Value root = parsed(document.serialize());
    geojson::Value config = objectValue();
    geojson::Value nested = objectValue();
    geojson::Value nodes;
    nodes.type = geojson::Value::Type::Array;
    documentJsonSetMember(nested, "nodes", nodes);
    documentJsonSetMember(config, "nested", nested);
    documentJsonSetMember(root, "sceneConfiguration", config);
    check(!document.deserialize(documentJsonString(root), &error),
          "nested forbidden nodes key rejected");

    // Allowed similarly named keys are not false positives.
    geojson::Value allowedRoot = parsed(document.serialize());
    geojson::Value allowedConfig = objectValue();
    geojson::Value allowedList;
    allowedList.type = geojson::Value::Type::Array;
    documentJsonSetMember(allowedConfig, "sdfMaterials", allowedList);
    documentJsonSetMember(allowedRoot, "sceneConfiguration", allowedConfig);
    check(document.deserialize(documentJsonString(allowedRoot), &error),
          "non-forbidden configuration key accepted");

    // Invalid layer duplicates/renderer.
    SceneDocument layers;
    layers.sceneType = "empty";
    layers.sceneName = "Layers";
    SceneDocumentLayer a;
    a.name = "A";
    a.id = 7;
    SceneDocumentLayer b = a;
    b.name = "B";
    layers.dynamicLayers = {a, b};
    check(!layers.validate(&error) &&
              error.find("duplicate dynamic layer id") != std::string::npos,
          "duplicate explicit dynamic layer id rejected");
    layers.dynamicLayers = {a};
    layers.dynamicLayers[0].renderer = "opengl";
    check(!layers.validate(&error), "invalid layer renderer rejected");

    // Invalid light.
    SceneDocument lights;
    lights.sceneType = "empty";
    lights.sceneName = "Lights";
    SceneDocumentLight light;
    light.name = "Bad";
    light.direction = glm::vec3(0.0f);
    lights.lights = {light};
    check(!lights.validate(&error), "zero directional light direction rejected");
    light.direction = glm::vec3(0.0f, -1.0f, 0.0f);
    light.intensity = -1.0f;
    lights.lights = {light};
    check(!lights.validate(&error), "negative light intensity rejected");

    // Invalid camera (populated fields are validated even when valid is false).
    SceneDocument camera;
    camera.sceneType = "empty";
    camera.sceneName = "Camera";
    camera.camera.valid = true;
    camera.camera.position = glm::vec3(0.0f);
    camera.camera.farPlane = -1.0f;
    check(!camera.validate(&error), "negative camera far plane rejected");
    camera.camera.valid = false;
    check(!camera.validate(&error),
          "invalid camera flag still validates populated fields");

    // Reserved ids and duplicate names are rejected.
    layers.dynamicLayers = {a};
    layers.dynamicLayers[0].id = 0;
    layers.dynamicLayers[0].renderer = "solid";
    check(!layers.validate(&error), "reserved dynamic layer id rejected");
    SceneDocumentLayer duplicateName = a;
    duplicateName.id = -1;
    layers.dynamicLayers = {a, duplicateName};
    check(!layers.validate(&error), "duplicate dynamic layer name rejected");

    // Strict seed and field type parsing.
    SceneDocument strict;
    strict.sceneType = "empty";
    strict.sceneName = "Strict";
    check(!strict.deserialize(
              "{\"format\":\"vulkan-scene\",\"version\":1,"
              "\"sceneType\":\"empty\",\"sceneName\":\"Strict\","
              "\"seed\":\"12junk\"}",
              &error),
          "non-decimal seed string rejected");
    check(!strict.deserialize(
              "{\"format\":\"vulkan-scene\",\"version\":1,"
              "\"sceneType\":\"empty\",\"sceneName\":\"Strict\","
              "\"seed\":-1}",
              &error),
          "negative numeric seed rejected");
    check(!strict.deserialize(
              "{\"format\":\"vulkan-scene\",\"version\":1,"
              "\"sceneType\":\"empty\",\"sceneName\":\"Strict\","
              "\"lights\":[{\"type\":\"directional\","
              "\"direction\":[0,-1,0],\"enabled\":\"yes\"}]}",
              &error),
          "wrong-typed light boolean rejected");
    check(!strict.deserialize(
              "{\"format\":\"vulkan-scene\",\"version\":1,"
              "\"sceneType\":\"empty\",\"sceneName\":\"Strict\","
              "\"dynamicLayers\":[{\"name\":\"Bad\",\"id\":3,"
              "\"renderer\":\"solid\",\"enabled\":\"yes\"}]}",
              &error),
          "wrong-typed dynamic layer boolean rejected");

    // Forbidden asset type.
    SceneDocument assetDoc;
    assetDoc.sceneType = "empty";
    assetDoc.sceneName = "Asset";
    AnimationAsset asset;
    asset.key = "cached";
    asset.type = "gpu_buffer";
    asset.path = "cached.bin";
    assetDoc.assets.assets = {asset};
    check(!assetDoc.validate(&error), "forbidden GPU asset type rejected");

    // Invalid project-wide fields.
    SceneDocument size;
    size.sceneType = "empty";
    size.sceneName = "Size";
    size.worldSize = 0.0f;
    check(!size.validate(&error), "non-positive worldSize rejected");
    size.worldSize = 128.0f;
    size.chunkSize = 256.0f;
    check(!size.validate(&error), "chunkSize larger than worldSize rejected");
}

void testGeoReferenceDocuments() {
    GeoReferenceDocument lisbon;
    std::string error;
    check(lisbon.loadFromFile("assets/geo/lisbon.vkgeo", &error),
          "lisbon .vkgeo loads: " + error);
    check(lisbon.validate(&error), "lisbon .vkgeo validates: " + error);
    check(lisbon.site == "Lisbon" && lisbon.utmZone == 29 &&
              lisbon.targetSrs == "EPSG:32629" &&
              nearf(static_cast<float>(lisbon.pixelSize), 125.0f),
          "lisbon .vkgeo carries UTM 29N georeference values");
    check(lisbon.oceanHalfExtent == 0.0 && lisbon.oceanRootSize == 0.0,
          "lisbon .vkgeo omits the ocean slab");
    const std::string serialized = lisbon.serialize();
    GeoReferenceDocument round;
    check(round.deserialize(serialized, &error) &&
              round.serialize() == serialized,
          "lisbon .vkgeo canonical round-trip");
    check(GeoReferenceDocument::resolvePath("assets/geo/lisbon.vkgeo").find(
              "lisbon.vkgeo") != std::string::npos,
          "georeference path resolves from assets/geo");

    GeoReferenceDocument madeira;
    check(madeira.loadFromFile("assets/geo/madeira.vkgeo", &error) &&
              madeira.validate(&error),
          "madeira .vkgeo loads/validates: " + error);
    check(madeira.site == "Madeira" && madeira.utmZone == 28 &&
              madeira.oceanHalfExtent == 200000.0 &&
              madeira.oceanRootSize == 1048576.0,
          "madeira .vkgeo carries ocean slab and UTM 28N values");
    check(!round.deserialize("{\"format\":\"vulkan-georeference\","
                             "\"version\":9}", &error) &&
              error.find("newer") != std::string::npos,
          "future .vkgeo version rejected");
    check(!round.deserialize("{\"format\":\"other\",\"version\":1}",
                             &error),
          "foreign .vkgeo format rejected");
}

void testTerrainConfigurationCodec() {
    OpenWorldTerrainSettings settings;
    settings.algorithm = OpenWorldTerrainAlgorithm::FibonacciCurves;
    settings.classicFbm.amplitude = 640.0f;
    settings.classicFbm.waterLevel = 3.0f;
    settings.classicFbm.ridgedMountains = true;
    settings.fibonacci.maxHeight = 700.0f;
    settings.fibonacci.hierarchyDepth = 4;
    settings.fibonacci.waterLevel = 2.0f;
    settings.fibonacci.ridgeProfile = FibonacciRidgeProfile::SharpCrest;
    settings.sanitize();

    const geojson::Value json = settings.writeConfiguration();
    check(json.isObject(), "terrain configuration writes JSON object");
    OpenWorldTerrainSettings read;
    read.readConfiguration(json);
    check(read.algorithm == OpenWorldTerrainAlgorithm::FibonacciCurves,
          "terrain algorithm round-trip");
    check(nearf(read.classicFbm.amplitude, settings.classicFbm.amplitude),
          "classic fBM amplitude round-trip");
    check(nearf(read.classicFbm.waterLevel, settings.classicFbm.waterLevel),
          "classic fBM water level round-trip");
    check(read.classicFbm.ridgedMountains,
          "classic fBM ridged mountain flag round-trip");
    check(nearf(read.fibonacci.maxHeight, settings.fibonacci.maxHeight),
          "fibonacci maxHeight round-trip");
    check(read.fibonacci.hierarchyDepth == settings.fibonacci.hierarchyDepth,
          "fibonacci hierarchy depth round-trip");
    check(nearf(read.fibonacci.waterLevel, settings.fibonacci.waterLevel),
          "fibonacci water level round-trip");
    check(read.fibonacci.ridgeProfile == FibonacciRidgeProfile::SharpCrest,
          "fibonacci ridge profile round-trip");
}

void testPortableExportAndAssets() {
    namespace fs = std::filesystem;
    const fs::path base = fs::path("logs/vkscene/scene-document-test");
    std::error_code ec;
    fs::remove_all(base, ec);
    fs::create_directories(base / "source" / "nested", ec);
    fs::create_directories(base / "package", ec);
    const fs::path sourceAsset = base / "source" / "nested" / "texture.bin";
    {
        std::ofstream out(sourceAsset, std::ios::binary);
        out << "scene-asset-bytes";
    }

    SceneDocument document;
    document.name = "Portable Scene";
    document.sceneType = "empty";
    document.sceneName = "Portable";
    AnimationAsset asset;
    asset.key = "demo_texture";
    asset.type = "texture";
    asset.path = sourceAsset.generic_string();
    asset.required = true;
    document.assets.assets = {asset};
    geojson::Value portableConfig = objectValue();
    geojson::Value sourcePathValue;
    sourcePathValue.type = geojson::Value::Type::String;
    sourcePathValue.string = sourceAsset.generic_string();
    documentJsonSetMember(portableConfig, "fontPath", sourcePathValue);
    geojson::Value nestedConfig = objectValue();
    documentJsonSetMember(nestedConfig, "heightmapDirectory", sourcePathValue);
    documentJsonSetMember(portableConfig, "terrain", nestedConfig);
    document.sceneConfiguration = portableConfig;

    std::string error;
    std::vector<std::string> warnings;
    check(document.validate(&error), "asset document validates");
    check(document.validateAssetAvailability("", &error, &warnings),
          "existing required asset validates");
    const uint64_t hashBefore = document.contentHash();
    const fs::path packageDir = base / "package";
    std::string exportedPath;
    check(document.exportPortable(packageDir.string(), "", &exportedPath, &error),
          "portable scene package exports: " + error);
    check(exportedPath == (packageDir / "scene.vkscene").generic_string(),
          "portable scene package path is scene.vkscene");
    const std::string exportedText = readText(exportedPath);
    check(exportedText.find("assets/demo_texture/texture.bin") !=
              std::string::npos,
          "portable export rewrites asset path");
    check(fs::exists(packageDir / "assets" / "demo_texture" / "texture.bin"),
          "portable export copies asset file");

    SceneDocument loaded;
    check(loaded.loadFromFile(exportedPath, &error),
          "portable packaged scene loads: " + error);
    const AnimationAsset* loadedAsset = loaded.assets.find("demo_texture");
    check(loadedAsset && loadedAsset->path == "assets/demo_texture/texture.bin",
          "portable asset path round-trips");
    std::string rewrittenFontPath;
    check(documentJsonReadString(loaded.sceneConfiguration, "fontPath",
                              rewrittenFontPath) &&
              rewrittenFontPath == "assets/demo_texture/texture.bin",
          "portable export rewrites sceneConfiguration asset path");
    const geojson::Value* terrainConfig =
        documentJsonMember(loaded.sceneConfiguration, "terrain");
    std::string rewrittenHeightmap;
    check(terrainConfig &&
              documentJsonReadString(*terrainConfig, "heightmapDirectory",
                                  rewrittenHeightmap) &&
              rewrittenHeightmap == "assets/demo_texture/texture.bin",
          "portable export rewrites nested configuration asset path");
    check(loaded.contentHash() != hashBefore,
          "portable asset rewrite changes content hash");

    // Direct save/load round-trip (inside the package so its relative assets
    // resolve from the document directory).
    const fs::path directPath = packageDir / "direct.vkscene";
    check(loaded.saveToFile(directPath.string(), &error),
          "scene document saveToFile");
    SceneDocument direct;
    check(direct.loadFromFile(directPath.string(), &error),
          "scene document loadFromFile");
    check(direct.serialize() == loaded.serialize(),
          "file round-trip canonical serialization");

    // Missing required asset fails; optional missing asset warns but loads.
    SceneDocument missing = document;
    missing.assets.assets[0].path = "logs/vkscene/scene-document-test/missing.bin";
    check(!missing.validateAssetAvailability("", &error, &warnings),
          "missing required asset rejected");
    check(!missing.exportReferenced((base / "missing.vkscene").string(), "",
                                    &error),
          "referenced export rejects missing required asset");
    missing.assets.assets[0].required = false;
    warnings.clear();
    check(missing.validateAssetAvailability("", &error, &warnings) &&
              !warnings.empty(),
          "missing optional asset warns but validates");
    missing.assets.assets.clear();
    fs::remove_all(base, ec);
}

} // namespace

int main() {
    testBuiltins();
    testUnknownFieldsAndVersions();
    testValidationRejections();
    testGeoReferenceDocuments();
    testTerrainConfigurationCodec();
    testPortableExportAndAssets();
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
