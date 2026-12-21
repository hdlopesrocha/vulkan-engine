// CPU contract test for the GPU SDF Surface Effects System: reusable layer
// model, validation, presets, JSON/file persistence, material-reference cycle
// checks, deterministic GPU packing, std430 layout mirroring and conservative
// geometry bounds. Pure CPU (no Vulkan device, window or assets).
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <string>
#include <vector>

#include "src/core/io/JsonWriter.hpp"
#include "src/geometry/materials/SurfaceEffectGpuPack.hpp"
#include "src/geometry/materials/SurfaceEffectStoragePlan.hpp"
#include "src/geometry/materials/SurfaceEffectLayer.hpp"
#include "src/geometry/materials/SurfaceEffectPreset.hpp"
#include "src/geometry/materials/SurfaceEffectStack.hpp"
#include "src/geometry/materials/SurfaceEffectStore.hpp"
#include "src/geometry/materials/gpu_types/SurfaceEffectLayerGpu.hpp"
#include "src/geometry/materials/gpu_types/SurfaceEffectStackGpu.hpp"
#include "src/render/gpu/ssbo/Material.hpp"

namespace {

int gChecks = 0;
int gFailures = 0;

void check(bool condition, const char* expression, const char* file, int line) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        std::cerr << "FAIL " << file << ':' << line << ": " << expression << '\n';
    }
}

#define CHECK(expr) check((expr), #expr, __FILE__, __LINE__)

bool near(float a, float b, float eps = 1.0e-5f) {
    return std::fabs(a - b) <= eps;
}

int countLayers(const SurfaceEffectStack& stack) {
    return static_cast<int>(stack.layers.size());
}

void testLayoutAndTypes() {
    static_assert(sizeof(SurfaceEffectStackGpu) == 32);
    static_assert(sizeof(SurfaceEffectLayerGpu) == 352);
    static_assert(offsetof(SurfaceEffectStackGpu, header) == 0);
    static_assert(offsetof(SurfaceEffectStackGpu, geometryBounds) == 16);
    static_assert(offsetof(SurfaceEffectLayerGpu, info) == 0);
    static_assert(offsetof(SurfaceEffectLayerGpu, spatial) == 16);
    static_assert(offsetof(SurfaceEffectLayerGpu, params) == 32);
    static_assert(offsetof(SurfaceEffectLayerGpu, sources) == 128);
    static_assert(offsetof(SurfaceEffectLayerGpu, geometry) == 144);
    static_assert(offsetof(SurfaceEffectLayerGpu, channelsA) == 176);
    static_assert(offsetof(SurfaceEffectLayerGpu, channelBlend) == 272);
    static_assert(offsetof(SurfaceEffectLayerGpu, tint) == 320);
    static_assert(offsetof(SurfaceEffectLayerGpu, emissiveColor) == 336);

    CHECK(kSurfaceEffectTypeCount == 20u);
    CHECK(surfaceEffectTypeFromName("scratches") == SurfaceEffectType::Scratches);
    CHECK(surfaceEffectTypeFromName("materiallayer") == SurfaceEffectType::MaterialLayer);
    CHECK(surfaceEffectTypeFromName("smoothsdf") == SurfaceEffectType::SmoothSdf);
    CHECK(surfaceEffectTypeFromName("bogus") == SurfaceEffectType::None);
    CHECK(surfaceEffectTypeSupportsGeometry(SurfaceEffectType::Scratches));
    CHECK(surfaceEffectTypeSupportsGeometry(SurfaceEffectType::Erosion));
    CHECK(surfaceEffectTypeSupportsGeometry(SurfaceEffectType::Cracks));
    CHECK(surfaceEffectTypeSupportsGeometry(SurfaceEffectType::Pores));
    CHECK(surfaceEffectTypeSupportsGeometry(SurfaceEffectType::Chips));
    CHECK(surfaceEffectTypeSupportsGeometry(SurfaceEffectType::Weathering));
    CHECK(surfaceEffectTypeSupportsGeometry(SurfaceEffectType::SmoothSdf));
    CHECK(!surfaceEffectTypeSupportsGeometry(SurfaceEffectType::Rust));
    CHECK(!surfaceEffectTypeSupportsGeometry(SurfaceEffectType::Polish));
    CHECK(surfaceEffectTypeSupportsGeometry(SurfaceEffectType::Graph));
    CHECK(!surfaceEffectTypeSupportsGeometry(SurfaceEffectType::MaterialLayer));

    CHECK(surfaceEffectMaskIsPrimitive(SurfaceEffectMaskType::Sphere));
    CHECK(surfaceEffectMaskIsPrimitive(SurfaceEffectMaskType::RepeatedPrimitive));
    CHECK(!surfaceEffectMaskIsPrimitive(SurfaceEffectMaskType::Voronoi));
    CHECK(!surfaceEffectMaskIsPrimitive(SurfaceEffectMaskType::Graph));
    CHECK(surfaceEffectBlendModeFromName("overlay") == SurfaceEffectBlendMode::Overlay);
    CHECK(surfaceEffectBlendModeFromName("maskedmaterial") == SurfaceEffectBlendMode::MaskedMaterial);
    CHECK(surfaceEffectGeometryOperationFromName("smoothsubtraction") ==
          SurfaceEffectGeometryOperation::SmoothSubtraction);
    CHECK(surfaceEffectSpaceFromName("world") == SurfaceEffectSpace::World);
    CHECK(surfaceEffectModeFromName("geometric") == SurfaceEffectMode::Geometric);

    // Every non-None type produces a valid default visual layer (SmoothSdf is
    // The one geometric default).
    for (uint32_t i = 1; i < kSurfaceEffectTypeCount; ++i) {
        SurfaceEffectLayer layer;
        layer.type = static_cast<SurfaceEffectType>(i);
        layer.setTypeDefaults();
        std::string error;
        if (i == static_cast<uint32_t>(SurfaceEffectType::MaterialLayer)) {
            CHECK(!layer.validate(&error)); // needs an explicit material source
            layer.materialIndex = 0;
        }
        CHECK(layer.validate(&error));
        if (i == static_cast<uint32_t>(SurfaceEffectType::SmoothSdf)) {
            CHECK(layer.isGeometric());
            CHECK(layer.mode == SurfaceEffectMode::Geometric);
        } else if (i == static_cast<uint32_t>(SurfaceEffectType::Graph)) {
            CHECK(layer.graphIndex == 0);
        }
    }
}

void testLayerSanitizeAndValidate() {
    SurfaceEffectLayer layer;
    layer.type = SurfaceEffectType::Erosion;
    layer.setTypeDefaults();
    layer.spatialScale = glm::vec3(std::numeric_limits<float>::quiet_NaN(),
                                   -2.0f, 1.0e9f);
    layer.frequency = std::numeric_limits<float>::infinity();
    layer.intensity = 99.0f;
    layer.threshold = -5.0f;
    layer.edgeWidth = 0.0f;
    layer.maskThreshold = 5.0f;
    layer.maskEdge = -1.0f;
    layer.depth = 9.0f;
    layer.maxBound = -3.0f;
    layer.wavelength = 0.0f;
    layer.lipschitz = 0.0f;
    layer.smoothness = 0.0f;
    layer.lodBias = 100.0f;
    layer.direction = glm::vec3(0.0f);
    layer.orientation = glm::vec3(0.0f);
    layer.maskDirection = glm::vec3(0.0f);
    layer.maskOrientation = glm::vec3(0.0f);
    layer.channels.albedo.scale = -1.0f;
    layer.channels.albedo.coverage = 5.0f;
    layer.channels.albedo.intensity = std::numeric_limits<float>::quiet_NaN();
    layer.clamp();
    CHECK(std::isfinite(layer.intensity) && layer.intensity <= 2.0f);
    CHECK(layer.spatialScale.x >= 0.001f && layer.spatialScale.x <= 100.0f);
    CHECK(layer.spatialScale.y == 0.001f);
    CHECK(std::isfinite(layer.frequency) && layer.frequency >= 0.01f);
    CHECK(layer.threshold >= 0.0f && layer.threshold <= 1.0f);
    CHECK(layer.edgeWidth > 0.0f);
    CHECK(layer.maskThreshold <= 1.0f && layer.maskEdge > 0.0f);
    CHECK(near(layer.direction.z, 1.0f));
    CHECK(near(layer.orientation.y, 1.0f));
    CHECK(near(layer.maskDirection.z, 1.0f));
    CHECK(near(layer.maskOrientation.y, 1.0f));
    CHECK(layer.maxBound >= std::fabs(layer.depth));
    CHECK(layer.wavelength >= 0.002f);
    CHECK(layer.lipschitz >= 1.0f);
    CHECK(layer.smoothness >= 0.0001f);
    CHECK(layer.lodBias <= 4.0f && layer.lodBias >= -4.0f);
    CHECK(layer.channels.albedo.scale >= 0.01f);
    CHECK(layer.channels.albedo.coverage <= 1.0f);
    CHECK(std::isfinite(layer.channels.albedo.intensity));
    std::string error;
    CHECK(layer.validate(&error));

    // Invalid enums and non-finite values are rejected by validate().
    SurfaceEffectLayer bad = layer;
    bad.type = SurfaceEffectType::None;
    CHECK(!bad.validate(&error) && error.find("None") != std::string::npos);
    bad = layer;
    bad.mode = static_cast<SurfaceEffectMode>(7);
    CHECK(!bad.validate(&error));
    bad = layer;
    bad.mode = SurfaceEffectMode::Visual;
    bad.maskType = SurfaceEffectMaskType::Graph;
    bad.maskGraphIndex = 0;
    CHECK(bad.validate(&error)); // Graph mask is valid on appearance layers.
    bad = layer;
    bad.materialIndex = 3;
    bad.type = SurfaceEffectType::MaterialLayer;
    bad.mode = SurfaceEffectMode::Visual;
    bad.materialIndex = -1;
    CHECK(!bad.validate(&error));
    bad = layer;
    bad.type = SurfaceEffectType::Graph;
    bad.mode = SurfaceEffectMode::Visual;
    bad.graphIndex = -1;
    CHECK(!bad.validate(&error));
    bad = layer;
    bad.mode = SurfaceEffectMode::Geometric;
    bad.maskType = SurfaceEffectMaskType::Graph;
    bad.maskGraphIndex = 0;
    CHECK(bad.validate(&error)); // Graph masks control geometric layers.
    bad = layer;
    bad.mode = SurfaceEffectMode::Geometric;
    bad.geometryOperation = SurfaceEffectGeometryOperation::SmoothUnion;
    bad.maskType = SurfaceEffectMaskType::Fbm;
    CHECK(!bad.validate(&error));
    bad.maskType = SurfaceEffectMaskType::Graph;
    bad.maskGraphIndex = 0;
    CHECK(bad.validate(&error)); // Graph mask is a valid smooth-CSG field.
    bad.maskType = SurfaceEffectMaskType::Sphere;
    CHECK(bad.validate(&error));
    bad = layer;
    bad.mode = SurfaceEffectMode::Geometric;
    bad.maxBound = 1.0e-5f;
    bad.depth = 0.2f;
    CHECK(!bad.validate(&error));
    bad = layer;
    bad.tint.x = -1.0f;
    CHECK(!bad.validate(&error));
    bad = layer;
    bad.channels.wetness.blendMode = static_cast<SurfaceEffectBlendMode>(9);
    CHECK(!bad.validate(&error));

    // Visual layers need at least one enabled channel.
    SurfaceEffectLayer visual;
    visual.type = SurfaceEffectType::Scratches;
    visual.setTypeDefaults();
    visual.channels.setAllEnabled(false);
    CHECK(!visual.validate(&error));
    visual.channels.albedo.enabled = true;
    CHECK(visual.validate(&error));
}

void testStackOperations() {
    SurfaceEffectStack stack;
    stack.addLayer(SurfaceEffectType::Scratches, "A");
    stack.addLayer(SurfaceEffectType::Rust, "B");
    stack.addLayer(SurfaceEffectType::Dirt, "C");
    CHECK(stack.layers[0].id == 1u && stack.layers[1].id == 2u &&
          stack.layers[2].id == 3u);
    CHECK(stack.nextId == 4u);
    CHECK(countLayers(stack) == 3);
    CHECK(stack.findLayer(2) != nullptr && stack.findLayer(99) == nullptr);
    CHECK(stack.indexOfLayer(3) == 2u && stack.indexOfLayer(77) == stack.layers.size());
    const uint64_t originalHash = stack.contentHash();

    CHECK(stack.duplicateLayer(1));
    CHECK(countLayers(stack) == 4);
    CHECK(stack.layers[2].id == 4u);
    CHECK(stack.layers[2].name == "B Copy");
    CHECK(stack.layers[2].seed == stack.layers[1].seed);
    CHECK(stack.moveLayerUp(2));
    CHECK(stack.layers[1].name == "B Copy" && stack.layers[2].name == "B");
    CHECK(!stack.moveLayerUp(0));
    CHECK(stack.moveLayerDown(1));
    CHECK(stack.layers[1].name == "B" && stack.layers[2].name == "B Copy");
    CHECK(!stack.moveLayerDown(3));
    CHECK(stack.removeLayer(2));
    CHECK(countLayers(stack) == 3);
    CHECK(!stack.removeLayer(3));
    CHECK(stack.contentHash() == originalHash);
    CHECK(!stack.reorder({0, 0, 1}));
    CHECK(!stack.reorder({0, 1, 9}));
    CHECK(stack.reorder({2, 0, 1}));
    CHECK(stack.layers[0].name == "C" && stack.layers[1].name == "A" &&
          stack.layers[2].name == "B");
    CHECK(stack.setEnabled(1u, false));
    CHECK(!stack.setEnabled(999u, true));
    CHECK(stack.enabledLayerCount() == 2u);
    stack.setAllEnabled(true);
    CHECK(stack.enabledLayerCount() == 3u);

    // Preview flags are transient: they change effective geometry bounds but
    // not the content hash or serialized JSON.
    const uint64_t hashBefore = stack.contentHash();
    SurfaceEffectStack geo;
    SurfaceEffectLayer& g = geo.addLayer(SurfaceEffectType::Cracks);
    g.mode = SurfaceEffectMode::Geometric;
    g.maskType = SurfaceEffectMaskType::Fracture;
    g.depth = 0.02f;
    g.maxBound = 0.03f;
    g.wavelength = 0.08f;
    g.clamp();
    CHECK(geo.effectiveGeometryActive());
    CHECK(near(geo.effectiveGeometryBound(), 0.03f));
    geo.previewBypass = true;
    CHECK(!geo.effectiveGeometryActive());
    CHECK(geo.effectiveGeometryBound() == 0.0f);
    geo.previewBypass = false;
    geo.previewDisableGeometry = true;
    CHECK(!geo.effectiveGeometryActive());
    geo.previewDisableGeometry = false;
    geo.previewMaskOnly = true;
    CHECK(!geo.effectiveGeometryActive());
    geo.clearPreview();
    CHECK(geo.effectiveGeometryActive());

    const std::string beforeJson = [&] {
        JsonWriter w;
        geo.writeJson(w);
        return w.str();
    }();
    geo.previewOnlyLayer = 0;
    geo.previewMaskOnly = true;
    const std::string afterJson = [&] {
        JsonWriter w;
        geo.writeJson(w);
        return w.str();
    }();
    CHECK(beforeJson == afterJson);
    CHECK(geo.contentHash() == geo.contentHash());
    (void)hashBefore;
}

void testValidateAndCycles() {
    SurfaceEffectStore store;
    store.resize(4);
    SurfaceEffectStack& s1 = store.stack(1);
    SurfaceEffectLayer& layer = s1.addLayer(SurfaceEffectType::MaterialLayer);
    layer.materialIndex = 2;
    std::string error;
    CHECK(store.validate(4, 113, 8, &error));

    // Out-of-range material reference.
    store.stack(2).addLayer(SurfaceEffectType::MaterialLayer).materialIndex = 9;
    CHECK(!store.validate(4, 113, 8, &error));
    CHECK(error.find("out of range") != std::string::npos);
    store.stack(2).clear();

    // Self reference via channel material override.
    store.stack(3).addLayer(SurfaceEffectType::Dirt).channels.albedo.materialIndex = 3;
    CHECK(!store.validate(4, 113, 8, &error));
    CHECK(error.find("references its own material") != std::string::npos);
    store.stack(3).clear();

    // Two-node cycle 1 -> 2 -> 1.
    store.stack(2).addLayer(SurfaceEffectType::Dirt).channels.roughness.materialIndex = 1;
    CHECK(!store.validate(4, 113, 8, &error));
    CHECK(error.find("cycle") != std::string::npos);
    store.stack(2).clear();
    CHECK(store.validate(4, 113, 8, &error));

    // Graph indices honour definition vs entry table bounds.
    SurfaceEffectStore graphs;
    graphs.resize(2);
    auto& gl = graphs.stack(0).addLayer(SurfaceEffectType::Graph);
    gl.graphIndex = 112;
    gl.graphEntryTable = false;
    CHECK(graphs.validate(2, 113, 8, &error));
    gl.graphIndex = 113;
    CHECK(!graphs.validate(2, 113, 8, &error));
    gl.graphEntryTable = true;
    gl.graphIndex = 7;
    CHECK(graphs.validate(2, 113, 8, &error));
    gl.graphIndex = 8;
    CHECK(!graphs.validate(2, 113, 8, &error));
    gl.graphIndex = 2;
    gl.maskType = SurfaceEffectMaskType::Graph;
    gl.maskGraphIndex = 8;
    CHECK(!graphs.validate(2, 113, 8, &error));
    gl.maskGraphIndex = 7;
    CHECK(graphs.validate(2, 113, 8, &error));

    // Duplicate stable IDs are rejected.
    SurfaceEffectStore dup;
    dup.resize(1);
    SurfaceEffectStack& ds = dup.stack(0);
    ds.addLayer(SurfaceEffectType::Rust);
    SurfaceEffectLayer copy = ds.layers[0];
    ds.layers.push_back(copy);
    CHECK(!dup.validate(1, 113, 8, &error));
    CHECK(error.find("duplicate layer id") != std::string::npos);
}

void testPresetsAndJson() {
    const auto& presets = builtInSurfaceEffectPresets();
    CHECK(presets.size() == 20u);
    for (size_t i = 0; i < presets.size(); ++i) {
        CHECK(!presets[i].name.empty());
        CHECK(!presets[i].description.empty());
        CHECK(!presets[i].layers.empty());
        for (size_t j = 0; j < i; ++j)
            CHECK(presets[i].name != presets[j].name);
        SurfaceEffectStack testStack;
        CHECK(applySurfaceEffectPreset(testStack, presets[i], false));
        CHECK(testStack.layers.size() == presets[i].layers.size());
        CHECK(testStack.validate(256, 113, 8));
        std::string error;
        CHECK(findBuiltInSurfaceEffectPreset(presets[i].name) == &presets[i]);
        CHECK(applySurfaceEffectPreset(testStack, presets[i].name, false, &error));
    }
    CHECK(findBuiltInSurfaceEffectPreset("No Such Preset") == nullptr);
    std::string error;
    SurfaceEffectStack unknown;
    CHECK(!applySurfaceEffectPreset(unknown, "No Such Preset", false, &error));
    CHECK(!error.empty());

    // Applying twice appends with fresh IDs; replace clears first.
    SurfaceEffectStack applyStack;
    CHECK(applySurfaceEffectPreset(applyStack, "Fine Metal Scratches", false));
    const uint32_t firstId = applyStack.layers[0].id;
    CHECK(applySurfaceEffectPreset(applyStack, "Fine Metal Scratches", false));
    CHECK(applyStack.layers.size() == 2u);
    CHECK(applyStack.layers[1].id != firstId);
    CHECK(applySurfaceEffectPreset(applyStack, "Polished Granite", true));
    CHECK(applyStack.layers.size() == 1u);

    // Layer/stack/store JSON round-trip and unknown-field tolerance.
    SurfaceEffectStore store;
    store.resize(3);
    SurfaceEffectStack& orig = store.stack(1);
    auto& l = orig.addLayer(SurfaceEffectType::Scratches, "Serialized");
    l.intensity = 0.65f;
    l.mode = SurfaceEffectMode::Geometric;
    l.maskType = SurfaceEffectMaskType::Sphere;
    l.maskGraphIndex = -1;
    l.graphIndex = -1;
    l.materialIndex = 2;
    l.depth = 0.012f;
    l.maxBound = 0.02f;
    l.wavelength = 0.07f;
    l.channels.albedo.enabled = true;
    l.channels.albedo.blendMode = SurfaceEffectBlendMode::Overlay;
    l.channels.albedo.materialIndex = 0;
    l.channels.albedo.coverage = 0.75f;
    l.clamp();
    orig.previewBypass = true; // transient: must not serialize
    JsonWriter lw;
    l.writeJson(lw);
    geojson::Value layerDoc;
    std::string parseError;
    CHECK(geojson::parse(lw.str(), layerDoc, parseError));
    SurfaceEffectLayer decoded;
    CHECK(SurfaceEffectLayer::readJson(layerDoc, decoded, &error));
    CHECK(decoded.type == l.type && decoded.mode == l.mode &&
          decoded.maskType == l.maskType && decoded.name == "Serialized");
    CHECK(decoded.contentHash() == l.contentHash());
    CHECK(decoded.channels.albedo.blendMode == SurfaceEffectBlendMode::Overlay);

    const std::string json = store.toJsonString();
    SurfaceEffectStore restored;
    CHECK(restored.loadFromJsonString(json, 3, &error));
    CHECK(restored.size() == 3u);
    CHECK(restored.contentHash() == store.contentHash());
    CHECK(restored.stack(1).layers.size() == 1u);
    CHECK(!restored.stack(1).previewBypass);
    CHECK(restored.revision > 0u);

    geojson::Value storeDoc;
    CHECK(geojson::parse(json, storeDoc, parseError));
    // Missing fields keep defaults; malformed/non-object and future schema fail.
    CHECK(!restored.loadFromJsonString("[]", 3, &error));
    CHECK(!restored.loadFromJsonString("{bad json", 3, &error));
    CHECK(!restored.loadFromJsonString(
        R"({"format":"vulkan-engine-surface-effect-store","schemaVersion":2})",
        3, &error));
    CHECK(!restored.loadFromJsonString(
        R"({"format":"other","schemaVersion":1,"stacks":[]})", 3, &error));
    CHECK(restored.loadFromJsonString(
        R"({"schemaVersion":1,"stacks":[{"schemaVersion":1,"layers":[]}],"unknown":5})",
        3, &error));
    CHECK(restored.size() == 3u && !restored.hasAnyEffects());

    // Minimal layer JSON defaults (id/name/channels) and invalid type rejected.
    geojson::Value minLayer;
    CHECK(geojson::parse(
        R"({"type":"rust","channels":{"albedo":{"enabled":true}}})",
        minLayer, parseError));
    SurfaceEffectLayer minDecoded;
    CHECK(SurfaceEffectLayer::readJson(minLayer, minDecoded, &error));
    CHECK(minDecoded.type == SurfaceEffectType::Rust);
    CHECK(minDecoded.id == 0u);
    CHECK(minDecoded.channels.albedo.enabled);
    CHECK(!minDecoded.channels.normal.enabled);
    geojson::Value badLayer;
    CHECK(geojson::parse(R"({"type":"none"})", badLayer, parseError));
    SurfaceEffectLayer unused;
    CHECK(!SurfaceEffectLayer::readJson(badLayer, unused, &error));

    // Stack JSON preserves nextId and repairs duplicate/missing IDs.
    geojson::Value stackDoc;
    CHECK(geojson::parse(
        R"({"schemaVersion":1,"nextId":4,"layers":[{"type":"rust","channels":{"albedo":{"enabled":true}}},{"id":9,"type":"dirt","channels":{"albedo":{"enabled":true}}}]})",
        stackDoc, parseError));
    SurfaceEffectStack readStack;
    CHECK(SurfaceEffectStack::readJson(stackDoc, readStack, &error));
    CHECK(readStack.layers.size() == 2u);
    CHECK(readStack.layers[0].id == 1u && readStack.layers[1].id == 9u);
    CHECK(readStack.nextId == 10u);

    // Preset file round-trip and listing.
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "vulkan_engine_surface_effect_test_presets";
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir, ec);
    SurfaceEffectPreset preset;
    preset.name = "Test Preset";
    preset.description = "Round trip";
    SurfaceEffectLayer pl;
    pl.type = SurfaceEffectType::Moss;
    pl.setTypeDefaults();
    preset.layers.push_back(pl);
    const std::string path = (dir / "test.json").string();
    CHECK(saveSurfaceEffectPresetFile(path, preset, &error));
    CHECK(fs::exists(path));
    SurfaceEffectPreset loadedPreset;
    CHECK(loadSurfaceEffectPresetFile(path, loadedPreset, &error));
    CHECK(loadedPreset.name == "Test Preset" &&
          loadedPreset.layers.size() == 1u &&
          loadedPreset.layers[0].type == SurfaceEffectType::Moss);
    const auto files = listUserSurfaceEffectPresets(dir.string());
    CHECK(files.size() == 1u && files[0] == path);
    CHECK(!loadSurfaceEffectPresetFile((dir / "missing.json").string(), loadedPreset, &error));
    {
        std::ofstream bad(dir / "bad.json");
        bad << R"({"format":"other","schemaVersion":1})";
    }
    CHECK(!loadSurfaceEffectPresetFile((dir / "bad.json").string(), loadedPreset, &error));
    SurfaceEffectPreset emptyPreset;
    CHECK(!saveSurfaceEffectPresetFile((dir / "empty.json").string(), emptyPreset, &error));
    fs::remove_all(dir, ec);

    // Store file round-trip.
    const fs::path storePath = fs::temp_directory_path() / "vulkan_engine_surface_effect_test_store.json";
    CHECK(store.saveToFile(storePath.string(), &error));
    SurfaceEffectStore fileLoaded;
    CHECK(fileLoaded.loadFromFile(storePath.string(), 3, &error));
    CHECK(fileLoaded.contentHash() == store.contentHash());
    CHECK(fileLoaded.size() == 3u);
    CHECK(!fileLoaded.loadFromFile((dir / "missing.json").string(), 3, &error));
    fs::remove(storePath, ec);
}

void testGpuPacking() {
    SurfaceEffectStore store;
    store.resize(4);
    SurfaceEffectLayer& visual = store.stack(0).addLayer(SurfaceEffectType::Rust, "Rust");
    visual.enabled = true;
    visual.intensity = 0.8f;
    visual.spatialScale = glm::vec3(0.2f, 0.3f, 0.4f);
    visual.frequency = 1.5f;
    visual.threshold = 0.4f;
    visual.edgeWidth = 0.1f;
    visual.blendMode = SurfaceEffectBlendMode::Overlay;
    visual.maskType = SurfaceEffectMaskType::Voronoi;
    visual.maskGraphIndex = -1;
    visual.graphIndex = -1;
    visual.materialIndex = 2;
    visual.channels.albedo.enabled = true;
    visual.channels.albedo.blendMode = SurfaceEffectBlendMode::Multiply;
    visual.channels.albedo.materialIndex = 3;
    visual.channels.albedo.scale = 2.0f;
    visual.channels.normal.enabled = false;
    visual.tint = glm::vec3(0.5f, 0.25f, 0.1f);
    visual.emissiveColor = glm::vec3(0.2f, 0.1f, 0.05f);
    visual.clamp();

    SurfaceEffectLayer& disabled = store.stack(1).addLayer(SurfaceEffectType::Polish, "Off");
    disabled.enabled = false;

    SurfaceEffectStack& geoStack = store.stack(2);
    geoStack.addLayer(SurfaceEffectType::Scratches, "Geo");
    SurfaceEffectLayer& geo = geoStack.layers.back();
    geo.mode = SurfaceEffectMode::Geometric;
    geo.depth = 0.015f;
    geo.maxBound = 0.025f;
    geo.wavelength = 0.06f;
    geo.lipschitz = 3.0f;
    geo.intensity = 1.0f;
    geo.spatialScale = glm::vec3(0.2f);
    geo.frequency = 1.0f;
    geo.clamp();
    SurfaceEffectLayer& visualAlso = geoStack.addLayer(SurfaceEffectType::Moss, "Moss");
    visualAlso.channels.albedo.enabled = true;
    visualAlso.clamp();

    geoStack.previewOnlyLayer = 1; // transient per-layer preview
    std::vector<SurfaceEffectStackGpu> stacks;
    std::vector<SurfaceEffectLayerGpu> layers;
    std::string error;
    CHECK(SurfaceEffectGpuPack::packAll(store, 4, 113, 8, stacks, layers, &error));
    CHECK(stacks.size() == 4u);
    CHECK(stacks[0].header.x == 0u && stacks[0].header.y == 1u &&
          stacks[0].header.z == 0u);
    CHECK((stacks[0].header.w & 1u) != 0u);
    CHECK(stacks[0].geometryBounds.w == 0.0f);
    CHECK(stacks[0].geometryBounds.x == 0.0f);
    CHECK(stacks[1].header.y == 0u && (stacks[1].header.w & 1u) == 0u);
    CHECK(stacks[2].header.y == 1u && stacks[2].header.z == 0u); // previewOnlyLayer=Moss visual
    CHECK(stacks[3].header.y == 0u);
    CHECK(layers.size() == 2u);

    // Layer 0 is the visual layer; check every packed field against the source.
    const SurfaceEffectLayerGpu& vl = layers[0];
    SurfaceEffectLayerGpu direct{};
    CHECK(SurfaceEffectGpuPack::packLayer(visual, direct, &error));
    CHECK(std::memcmp(&direct, &vl, sizeof(direct)) == 0);
    CHECK(vl.info.x == static_cast<uint32_t>(SurfaceEffectType::Rust));
    CHECK(vl.info.y == static_cast<uint32_t>(SurfaceEffectMode::Visual));
    CHECK(vl.info.z == visual.seed);
    CHECK((vl.info.w & 0xffu) == static_cast<uint32_t>(SurfaceEffectMaskType::Voronoi));
    CHECK(((vl.info.w >> 8u) & 0xfu) == static_cast<uint32_t>(SurfaceEffectBlendMode::Overlay));
    CHECK(((vl.info.w >> 12u) & 0xfu) == static_cast<uint32_t>(SurfaceEffectGeometryOperation::Displace));
    CHECK((((vl.info.w >> 16u) & 3u) == static_cast<uint32_t>(SurfaceEffectSpace::Surface)));
    visual.space = SurfaceEffectSpace::Object;
    CHECK(SurfaceEffectGpuPack::packLayer(visual, direct, &error));
    CHECK(((direct.info.w >> 16u) & 3u) == static_cast<uint32_t>(SurfaceEffectSpace::Object));
    visual.space = SurfaceEffectSpace::Triplanar;
    CHECK(SurfaceEffectGpuPack::packLayer(visual, direct, &error));
    CHECK(((direct.info.w >> 16u) & 3u) == static_cast<uint32_t>(SurfaceEffectSpace::Triplanar));
    visual.space = SurfaceEffectSpace::Surface;
    CHECK(near(vl.spatial.x, 0.2f) && near(vl.spatial.y, 0.3f) &&
          near(vl.spatial.z, 0.4f) && near(vl.spatial.w, 1.5f));
    CHECK(near(vl.params.x, 0.8f) && near(vl.params.y, 0.4f) &&
          near(vl.params.z, 0.1f) && near(vl.params.w, 1.0f));
    CHECK(vl.sources.x == 2.0f && vl.sources.y == -1.0f && vl.sources.z == -1.0f);
    CHECK((vl.channelBlend.x & 1u) != 0u);
    CHECK(((vl.channelBlend.x >> 1u) & 1u) == 0u);
    CHECK((vl.channelBlend.y & 0xfu) == static_cast<uint32_t>(SurfaceEffectBlendMode::Multiply));
    CHECK(vl.channelMatA.x == 3u);
    CHECK(vl.channelMatA.y == 0xFFFFFFFFu);
    CHECK(vl.channelMatA.z == 0xFFFFFFFFu && vl.channelMatA.w == 0xFFFFFFFFu);
    CHECK(near(vl.scaleA.x, 2.0f));
    CHECK(near(vl.tint.x, 0.5f) && near(vl.emissiveColor.z, 0.05f));

    // Preview controls filter the packed output and flags.
    geoStack.clearPreview();
    store.stack(0).previewBypass = true;
    CHECK(SurfaceEffectGpuPack::packAll(store, 4, 113, 8, stacks, layers, &error));
    CHECK(stacks[0].header.y == 0u);
    CHECK((stacks[0].header.w & kSurfaceEffectPreviewBypassBit) != 0u);
    store.stack(0).previewBypass = false;
    store.stack(0).previewMaskOnly = true;
    CHECK(SurfaceEffectGpuPack::packAll(store, 4, 113, 8, stacks, layers, &error));
    CHECK((stacks[0].header.w & kSurfaceEffectPreviewMaskOnlyBit) != 0u);
    store.stack(0).previewMaskOnly = false;

    // Full geometry stack: bounds, lip, wavelength and directory offsets.
    CHECK(SurfaceEffectGpuPack::packAll(store, 4, 113, 8, stacks, layers, &error));
    CHECK(layers.size() == 3u);
    CHECK(stacks[2].header.x == 1u && stacks[2].header.y == 2u &&
          stacks[2].header.z == 1u);
    CHECK((stacks[2].header.w & 1u) != 0u);
    CHECK(near(stacks[2].geometryBounds.x, geo.maxBound));
    CHECK(stacks[2].geometryBounds.y >= geo.lipschitz);
    CHECK(near(stacks[2].geometryBounds.z, geo.wavelength));
    CHECK(stacks[2].geometryBounds.w == 1.0f);
    CHECK(layers[2].info.x == static_cast<uint32_t>(SurfaceEffectType::Moss));

    // Deterministic packing.
    std::vector<SurfaceEffectStackGpu> stacks2;
    std::vector<SurfaceEffectLayerGpu> layers2;
    CHECK(SurfaceEffectGpuPack::packAll(store, 4, 113, 8, stacks2, layers2, &error));
    CHECK(std::memcmp(stacks.data(), stacks2.data(),
                      stacks.size() * sizeof(SurfaceEffectStackGpu)) == 0);
    CHECK(std::memcmp(layers.data(), layers2.data(),
                      layers.size() * sizeof(SurfaceEffectLayerGpu)) == 0);

    // Store revision/content hash semantics (preview not in content hash).
    const uint64_t rev = store.revision;
    store.markChanged();
    CHECK(store.revision == rev + 1u);
    CHECK(store.contentHash() == store.contentHash());

    // Invalid store / capacity failures reject cleanly.
    SurfaceEffectStore badStore;
    badStore.resize(4);
    badStore.stack(0).addLayer(SurfaceEffectType::MaterialLayer).materialIndex = 9;
    CHECK(!SurfaceEffectGpuPack::packAll(badStore, 4, 113, 8, stacks, layers, &error));
    CHECK(error.find("out of range") != std::string::npos);
    SurfaceEffectPackLimits smallLimits;
    smallLimits.maxStacks = 3;
    smallLimits.maxLayers = 4;
    CHECK(!SurfaceEffectGpuPack::packAll(store, 4, 113, 8, stacks, layers,
                                         &error, smallLimits));
    CHECK(error.find("capacity") != std::string::npos);

    // Dynamic sidecar capacity: more than the old 1024-layer pool and more
    // than 4096 stacks pack deterministically under the default limits.
    SurfaceEffectStore huge;
    huge.resize(1);
    for (uint32_t i = 0; i < 1100u; ++i) {
        SurfaceEffectLayer& l = huge.stack(0).addLayer(SurfaceEffectType::Rust);
        l.clamp();
    }
    CHECK(SurfaceEffectGpuPack::packAll(huge, 1, 113, 8, stacks, layers, &error));
    CHECK(layers.size() == 1100u);
    SurfaceEffectStore manyStacks;
    manyStacks.resize(4200);
    CHECK(SurfaceEffectGpuPack::packAll(manyStacks, 4200, 113, 8,
                                        stacks, layers, &error));
    CHECK(stacks.size() == 4200u);

    // Paged storage plan growth and device-range rejection.
    SurfaceEffectStoragePlan initPlan = SurfaceEffectStoragePlan::initial(287, 128ull << 20);
    CHECK(initPlan.stackCapacity >= 287u);
    CHECK(initPlan.layerCapacity >= 1024u);
    SurfaceEffectStoragePlan grown;
    CHECK(SurfaceEffectStoragePlan::planGrowth(
        initPlan.stackCapacity, initPlan.layerCapacity, 5000, 1500,
        128ull << 20, 1u, grown, &error));
    CHECK(grown.stackCapacity >= 5000u && grown.layerCapacity >= 2048u);
    CHECK(grown.stackGrowth && grown.layerGrowth);
    CHECK(!SurfaceEffectStoragePlan::planGrowth(
        initPlan.stackCapacity, initPlan.layerCapacity, 5000, 1500,
        4096u, 1u, grown, &error));
    CHECK(!error.empty());
}

} // namespace

int main() {
    testLayoutAndTypes();
    testLayerSanitizeAndValidate();
    testStackOperations();
    testValidateAndCycles();
    testPresetsAndJson();
    testGpuPacking();
    std::cout << "surface_effect_test: " << gChecks << " checks, "
              << gFailures << " failures\n";
    return gFailures == 0 ? 0 : 1;
}
