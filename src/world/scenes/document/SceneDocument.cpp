#include "src/world/scenes/document/SceneDocument.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <limits>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

#include "src/core/io/JsonWriter.hpp"
#include "src/core/settings/document/SettingsDocumentKind.hpp"
#include "src/core/io/DocumentJson.hpp"
#include "src/world/weather/document/WeatherDocumentLibrary.hpp"
#include "src/world/weather/document/WeatherDocument.hpp"

namespace {

void normalizeObject(geojson::Value& value) {
    if (!value.isObject()) {
        value = geojson::Value{};
        value.type = geojson::Value::Type::Object;
    }
}

std::string lowerCopy(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) {
                       return static_cast<char>(std::tolower(c));
                   });
    return value;
}

bool forbiddenLookup(const geojson::Value& value,
                     const std::set<std::string>& keys, std::string& found) {
    if (value.isObject()) {
        for (const auto& [name, child] : value.object) {
            const std::string lower = lowerCopy(name);
            if (keys.count(lower)) {
                found = name;
                return true;
            }
            if (forbiddenLookup(child, keys, found)) return true;
        }
    } else if (value.isArray()) {
        for (const geojson::Value& child : value.array) {
            if (forbiddenLookup(child, keys, found)) return true;
        }
    }
    return false;
}

const std::set<std::string>& forbiddenKeys() {
    static const std::set<std::string> keys = {
        "octree", "octrees", "octreenodes", "octree_nodes", "octree_state",
        "octreebytes", "octree_bytes", "octreefile", "nodes", "children",
        "childblocks", "child_blocks", "childblock", "topology", "sdftopology",
        "sdf_topology", "sdfnodes", "sdf_nodes", "node_array", "nodearray",
        "nodecount", "node_count", "gpucache", "gpu_cache", "vulkanbuffer",
        "vulkan_buffer", "buffers", "gpu_buffers", "gpubuffers", "gbuffer",
        "sdf", "sdfarray", "sdf_array", "sdfdata", "sdf_data",
        "octree_data", "octreedata", "octree_payload", "octreepayload",
        "allocations", "cachedgeometry", "cached_geometry", "geometrycache",
        "geometry_cache", "meshcache", "mesh_cache", "savedoctree",
        "saved_scene", "savedscene", "chunk_meshes", "chunkmeshes",
        "compressed_layers", "compressedlayers", "sdf_compressed",
        "sdfcompressed", "vertex_buffer", "index_buffer", "mesh_data"
    };
    return keys;
}

bool knownTopLevelKey(const std::string& key) {
    static const std::set<std::string> keys = {
        "format", "compatibilityFormat", "version", "metadata", "name",
        "description", "engineVersion", "createdUtc", "sceneType", "sceneName",
        "worldSize", "chunkSize", "seed", "sceneConfiguration",
        "terrainConfiguration", "initialEnvironment", "proceduralSeeds",
        "materials", "dynamicLayers", "objects", "assets", "requiredFeatures",
        "dependencyVersions", "presentation", "camera", "lights",
        "weatherProfile", "weatherSimulation"
    };
    return keys.count(key) != 0;
}

uint64_t fnv(uint64_t h, const void* data, size_t size) {
    const auto* bytes = static_cast<const unsigned char*>(data);
    for (size_t i = 0; i < size; ++i) {
        h ^= bytes[i];
        h *= 1099511628211ull;
    }
    return h;
}

uint64_t fnvString(uint64_t h, const std::string& text) {
    h = fnv(h, text.data(), text.size());
    const unsigned char sep = 0xffu;
    return fnv(h, &sep, 1u);
}

void writeObjectBlock(JsonWriter& w, const geojson::Value& value) {
    documentJsonWrite(w, value);
}

bool readObjectBlock(const geojson::Value& node, const char* key,
                     geojson::Value& dst, std::string* error) {
    const geojson::Value* value = documentJsonMember(node, key);
    if (!value) return true;
    if (!value->isObject()) {
        if (error) *error = std::string(key) + " must be a JSON object";
        return false;
    }
    dst = *value;
    return true;
}

} // namespace

SceneDocument::SceneDocument() {
    normalizeObject(sceneConfiguration);
    normalizeObject(terrainConfiguration);
    normalizeObject(initialEnvironment);
    normalizeObject(proceduralSeeds);
    normalizeObject(materials);
    normalizeObject(dependencyVersions);
    extraFields.type = geojson::Value::Type::Object;
    assets.normalize();
    normalize();
}

const geojson::Value* SceneDocument::configMember(const char* key) const {
    return documentJsonMember(sceneConfiguration, key);
}

bool SceneDocument::configNumber(const char* key, double& out) const {
    return documentJsonReadNumber(sceneConfiguration, key, out);
}

float SceneDocument::configFloat(const char* key, float fallback) const {
    double value = 0.0;
    if (!documentJsonReadNumber(sceneConfiguration, key, value)) return fallback;
    return static_cast<float>(value);
}

int SceneDocument::configInt(const char* key, int fallback) const {
    double value = 0.0;
    if (!documentJsonReadNumber(sceneConfiguration, key, value)) return fallback;
    return static_cast<int>(std::llround(value));
}

bool SceneDocument::configBool(const char* key, bool fallback) const {
    bool value = fallback;
    if (!documentJsonReadBool(sceneConfiguration, key, value)) return fallback;
    return value;
}

std::string SceneDocument::configString(const char* key,
                                        const std::string& fallback) const {
    std::string value;
    if (!documentJsonReadString(sceneConfiguration, key, value)) return fallback;
    return value;
}

const geojson::Value* SceneDocument::configObject(const char* key) const {
    const geojson::Value* value = documentJsonMember(sceneConfiguration, key);
    return value && value->isObject() ? value : nullptr;
}

void SceneDocument::normalize() {
    normalizeObject(sceneConfiguration);
    normalizeObject(terrainConfiguration);
    normalizeObject(initialEnvironment);
    normalizeObject(proceduralSeeds);
    normalizeObject(materials);
    normalizeObject(dependencyVersions);
    normalizeObject(extraFields);
    if (name.empty()) name = sceneName.empty() ? sceneType : sceneName;
    if (sceneName.empty()) sceneName = name;
    if (displayName.empty()) displayName = sceneName;
    if (category.empty()) category = "Scenes";
    assets.normalize();
}

bool SceneDocument::containsForbiddenState(std::string* foundKey) const {
    std::string found;
    const geojson::Value* blocks[] = {
        &sceneConfiguration, &terrainConfiguration, &initialEnvironment,
        &proceduralSeeds, &materials, &dependencyVersions, &extraFields
    };
    for (const geojson::Value* block : blocks) {
        if (forbiddenLookup(*block, forbiddenKeys(), found)) {
            if (foundKey) *foundKey = found;
            return true;
        }
    }
    for (const geojson::Value& object : objects) {
        if (forbiddenLookup(object, forbiddenKeys(), found)) {
            if (foundKey) *foundKey = found;
            return true;
        }
    }
    for (const SceneDocumentLayer& layer : dynamicLayers) {
        if (forbiddenLookup(layer.extraFields, forbiddenKeys(), found)) {
            if (foundKey) *foundKey = found;
            return true;
        }
    }
    for (const AnimationAsset& asset : assets.assets) {
        std::string assetError;
        if (!asset.validateBasic(&assetError)) {
            if (foundKey) *foundKey = assetError;
            return true;
        }
    }
    return false;
}

bool SceneDocument::validate(std::string* error,
                             std::vector<std::string>* warnings) const {
    (void)warnings;
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    std::string weatherError;
    if (!weatherProfile.validate(&weatherError))
        return fail("weatherProfile: " + weatherError);
    if (!weatherSimulation.validate(&weatherError))
        return fail("weatherSimulation: " + weatherError);
    if (sceneType.empty()) return fail("scene type is empty");
    if (sceneName.empty()) return fail("scene name is empty");
    // Planetary scenes use a 2^24 m (16,777,216 m) Earth root cube; keep a
    // bounded sanity ceiling while allowing that scale.
    if (!std::isfinite(worldSize) || worldSize <= 0.0f ||
        worldSize > 3.0e7f)
        return fail("scene worldSize invalid");
    if (!std::isfinite(chunkSize) || chunkSize <= 0.0f || chunkSize > worldSize)
        return fail("scene chunkSize invalid");
    const geojson::Value* blocks[] = {
        &sceneConfiguration, &terrainConfiguration, &initialEnvironment,
        &proceduralSeeds, &materials, &dependencyVersions
    };
    for (const geojson::Value* block : blocks) {
        if (!block->isObject()) return fail("scene recipe blocks must be JSON objects");
    }
    for (const geojson::Value& object : objects) {
        if (!object.isObject()) return fail("scene objects entries must be objects");
    }
    std::set<int> explicitIds;
    std::set<std::string> layerNames;
    for (size_t i = 0; i < dynamicLayers.size(); ++i) {
        std::string layerError;
        if (!dynamicLayers[i].validate(&layerError)) {
            return fail("dynamicLayers[" + std::to_string(i) + "]: " + layerError);
        }
        if (!layerNames.insert(dynamicLayers[i].name).second) {
            return fail("duplicate dynamic layer name: " +
                        dynamicLayers[i].name);
        }
        if (dynamicLayers[i].id >= 0) {
            if (!explicitIds.insert(dynamicLayers[i].id).second) {
                return fail("duplicate dynamic layer id " +
                            std::to_string(dynamicLayers[i].id));
            }
        }
    }
    for (const std::string& feature : requiredFeatures) {
        if (feature.empty()) return fail("scene required feature id is empty");
    }
    for (size_t i = 0; i < lights.size(); ++i) {
        std::string lightError;
        if (!lights[i].validate(&lightError)) {
            return fail("lights[" + std::to_string(i) + "]: " + lightError);
        }
    }
    std::string cameraError;
    if (!camera.validate(&cameraError)) return fail(cameraError);
    std::string found;
    if (containsForbiddenState(&found)) {
        return fail("scene document contains forbidden generated scene state: " +
                    found);
    }
    std::string assetError;
    if (!assets.validateEntries(&assetError)) return fail(assetError);
    return true;
}

bool SceneDocument::validateAssetAvailability(
    const std::string& assetBaseDirectory, std::string* error,
    std::vector<std::string>* warnings) const {
    return assets.validate(assetBaseDirectory, error, warnings);
}

bool SceneDocument::validateWeatherProfileAvailability(
    const std::string& sceneDirectory, std::string* error,
    std::vector<std::string>* warnings) const {
    if (!weatherProfile.enabled) return true;
    const std::string path = WeatherDocumentLibrary::resolveReferencePath(
        weatherProfile, sceneDirectory);
    if (path.empty()) {
        const std::string message =
            "weather profile dependency not found: path='" +
            weatherProfile.path + "' id='" + weatherProfile.profileId + "'";
        if (error) *error = message;
        if (warnings) warnings->push_back(message);
        return false;
    }
    WeatherDocument document;
    std::string loadError;
    if (!document.loadFromFile(path, &loadError)) {
        if (error) *error = "weather profile '" + path + "': " + loadError;
        return false;
    }
    if (!weatherProfile.profileId.empty() &&
        document.metadata.id != weatherProfile.profileId) {
        if (error) {
            *error = "weather profile id mismatch at '" + path + "': expected '" +
                     weatherProfile.profileId + "', got '" +
                     document.metadata.id + "'";
        }
        return false;
    }
    return true;
}

uint64_t SceneDocument::contentHash() const {
    const std::string text = serialize();
    uint64_t h = 1469598103934665603ull;
    h = fnvString(h, sceneType);
    h = fnvString(h, sceneName);
    h = fnvString(h, text);
    return h;
}

std::string SceneDocument::serialize() const {
    JsonWriter w;
    w.beginObject();
    w.key("format");
    w.string(kFormatIdentifier);
    w.key("compatibilityFormat");
    w.string(kCompatibilityFormatIdentifier);
    w.key("version");
    w.integer(formatVersion);
    w.key("metadata");
    w.beginObject();
    w.key("name");
    w.string(name);
    w.key("description");
    w.string(description);
    w.key("engineVersion");
    w.string(engineVersion);
    w.key("createdUtc");
    w.string(createdUtc);
    w.endObject();
    w.key("sceneType");
    w.string(sceneType);
    w.key("sceneName");
    w.string(sceneName);
    w.key("worldSize");
    w.number(static_cast<double>(worldSize));
    w.key("chunkSize");
    w.number(static_cast<double>(chunkSize));
    w.key("seed");
    w.string(std::to_string(seed));
    w.key("presentation");
    w.beginObject();
    w.key("displayName");
    w.string(displayName);
    w.key("category");
    w.string(category);
    w.key("testShapePicker");
    w.boolean(testShapePicker);
    w.key("musicReactive");
    w.boolean(musicReactive);
    w.key("editable");
    w.boolean(editable);
    w.key("globalForest");
    w.boolean(globalForest);
    w.key("sceneForest");
    w.boolean(sceneForest);
    w.endObject();
    w.key("camera");
    camera.writeJson(w);
    w.key("lights");
    w.beginArray();
    for (const SceneDocumentLight& light : lights) light.writeJson(w);
    w.endArray();
    w.key("sceneConfiguration");
    writeObjectBlock(w, sceneConfiguration);
    w.key("terrainConfiguration");
    writeObjectBlock(w, terrainConfiguration);
    w.key("initialEnvironment");
    writeObjectBlock(w, initialEnvironment);
    w.key("weatherProfile");
    documentJsonWrite(w, weatherProfile.toJson());
    w.key("weatherSimulation");
    documentJsonWrite(w, weatherSimulation.toJson());
    w.key("proceduralSeeds");
    writeObjectBlock(w, proceduralSeeds);
    w.key("materials");
    writeObjectBlock(w, materials);
    w.key("dynamicLayers");
    w.beginArray();
    for (const SceneDocumentLayer& layer : dynamicLayers) layer.writeJson(w);
    w.endArray();
    w.key("objects");
    w.beginArray();
    for (const geojson::Value& object : objects) documentJsonWrite(w, object);
    w.endArray();
    w.key("assets");
    assets.writeJson(w);
    w.key("requiredFeatures");
    w.beginArray();
    for (const std::string& feature : requiredFeatures) w.string(feature);
    w.endArray();
    w.key("dependencyVersions");
    writeObjectBlock(w, dependencyVersions);
    if (extraFields.isObject()) {
        for (const auto& [key, value] : extraFields.object) {
            if (knownTopLevelKey(key)) continue;
            w.key(key);
            documentJsonWrite(w, value);
        }
    }
    w.endObject();
    return w.str();
}

bool SceneDocument::deserialize(const std::string& json, std::string* error) {
    geojson::Value root;
    std::string parseError;
    if (!geojson::parse(json, root, parseError)) {
        if (error) *error = "JSON parse error: " + parseError;
        return false;
    }
    if (!root.isObject()) {
        if (error) *error = "scene root must be a JSON object";
        return false;
    }
    const geojson::Value* format = documentJsonMember(root, "format");
    if (!format || format->type != geojson::Value::Type::String) {
        if (error) *error = "scene format identifier is missing";
        return false;
    }
    if (format->string != kFormatIdentifier &&
        format->string != kCompatibilityFormatIdentifier) {
        if (error) *error = "unrecognized scene format: " + format->string;
        return false;
    }
    SceneDocument loaded;
    int sourceVersion = kFormatVersion;
    if (const geojson::Value* version = documentJsonMember(root, "version")) {
        if (!documentJsonIsFiniteNumber(*version) || version->number < 1.0) {
            if (error) *error = "scene version is invalid";
            return false;
        }
        sourceVersion = static_cast<int>(std::llround(version->number));
    }
    if (sourceVersion > kFormatVersion) {
        if (error) {
            *error = "scene version " + std::to_string(sourceVersion) +
                     " is newer than supported (max " +
                     std::to_string(kFormatVersion) + ")";
        }
        return false;
    }
    loaded.formatVersion = kFormatVersion;

    if (const geojson::Value* metadata = documentJsonMember(root, "metadata")) {
        if (metadata->isObject()) {
            documentJsonReadString(*metadata, "name", loaded.name);
            documentJsonReadString(*metadata, "description", loaded.description);
            documentJsonReadString(*metadata, "engineVersion", loaded.engineVersion);
            documentJsonReadString(*metadata, "createdUtc", loaded.createdUtc);
        }
    }
    if (!documentJsonReadString(root, "sceneType", loaded.sceneType) ||
        loaded.sceneType.empty()) {
        if (error) *error = "scene type is missing";
        return false;
    }
    if (!documentJsonReadString(root, "sceneName", loaded.sceneName) ||
        loaded.sceneName.empty()) {
        if (error) *error = "scene name is missing";
        return false;
    }
    if (const geojson::Value* nameNode = documentJsonMember(root, "name");
        nameNode && nameNode->type == geojson::Value::Type::String) {
        loaded.name = nameNode->string;
    }
    double number = 0.0;
    if (documentJsonReadNumber(root, "worldSize", number)) {
        if (number <= 0.0) {
            if (error) *error = "scene worldSize must be positive";
            return false;
        }
        loaded.worldSize = static_cast<float>(number);
    }
    if (documentJsonReadNumber(root, "chunkSize", number)) {
        if (number <= 0.0) {
            if (error) *error = "scene chunkSize must be positive";
            return false;
        }
        loaded.chunkSize = static_cast<float>(number);
    }
    if (const geojson::Value* seedNode = documentJsonMember(root, "seed")) {
        if (seedNode->type == geojson::Value::Type::String) {
            const std::string& text = seedNode->string;
            bool digitsOnly = !text.empty();
            for (char c : text) {
                if (c < '0' || c > '9') {
                    digitsOnly = false;
                    break;
                }
            }
            unsigned long long parsed = 0;
            const auto result =
                std::from_chars(text.data(), text.data() + text.size(), parsed);
            if (!digitsOnly || result.ec != std::errc() ||
                result.ptr != text.data() + text.size()) {
                if (error) *error = "scene seed invalid";
                return false;
            }
            loaded.seed = static_cast<uint64_t>(parsed);
        } else if (documentJsonIsFiniteNumber(*seedNode) &&
                   seedNode->number >= 0.0 &&
                   std::floor(seedNode->number) == seedNode->number &&
                   seedNode->number < 18446744073709551616.0) {
            loaded.seed = static_cast<uint64_t>(seedNode->number);
        } else {
            if (error) *error = "scene seed invalid";
            return false;
        }
    }
    if (const geojson::Value* presentation = documentJsonMember(root, "presentation")) {
        if (!presentation->isObject()) {
            if (error) *error = "scene presentation must be an object";
            return false;
        }
        documentJsonReadString(*presentation, "displayName", loaded.displayName);
        documentJsonReadString(*presentation, "category", loaded.category);
        documentJsonReadBool(*presentation, "testShapePicker", loaded.testShapePicker);
        documentJsonReadBool(*presentation, "musicReactive", loaded.musicReactive);
        documentJsonReadBool(*presentation, "editable", loaded.editable);
        documentJsonReadBool(*presentation, "globalForest", loaded.globalForest);
        documentJsonReadBool(*presentation, "sceneForest", loaded.sceneForest);
    }
    if (const geojson::Value* cameraNode = documentJsonMember(root, "camera")) {
        if (!SceneDocumentCamera::readJson(*cameraNode, loaded.camera, error))
            return false;
    }
    if (const geojson::Value* lightsNode = documentJsonMember(root, "lights")) {
        if (!lightsNode->isArray()) {
            if (error) *error = "scene lights must be an array";
            return false;
        }
        for (const geojson::Value& node : lightsNode->array) {
            SceneDocumentLight light;
            if (!SceneDocumentLight::readJson(node, light, error)) return false;
            loaded.lights.push_back(std::move(light));
        }
    }
    if (!readObjectBlock(root, "sceneConfiguration",
                         loaded.sceneConfiguration, error) ||
        !readObjectBlock(root, "terrainConfiguration",
                         loaded.terrainConfiguration, error) ||
        !readObjectBlock(root, "initialEnvironment",
                         loaded.initialEnvironment, error) ||
        !readObjectBlock(root, "proceduralSeeds", loaded.proceduralSeeds,
                         error) ||
        !readObjectBlock(root, "materials", loaded.materials, error) ||
        !readObjectBlock(root, "dependencyVersions",
                         loaded.dependencyVersions, error)) {
        return false;
    }
    if (const geojson::Value* weatherProfileNode =
            documentJsonMember(root, "weatherProfile")) {
        if (!WeatherProfileReference::fromJson(*weatherProfileNode,
                                               loaded.weatherProfile, error))
            return false;
    }
    if (const geojson::Value* weatherSimulationNode =
            documentJsonMember(root, "weatherSimulation")) {
        if (!WeatherSimulationConfig::fromJson(*weatherSimulationNode,
                                               loaded.weatherSimulation, error))
            return false;
    }
    if (const geojson::Value* layers = documentJsonMember(root, "dynamicLayers")) {
        if (!layers->isArray()) {
            if (error) *error = "scene dynamicLayers must be an array";
            return false;
        }
        for (const geojson::Value& node : layers->array) {
            SceneDocumentLayer layer;
            if (!SceneDocumentLayer::readJson(node, layer, error)) return false;
            loaded.dynamicLayers.push_back(std::move(layer));
        }
    }
    if (const geojson::Value* objectsNode = documentJsonMember(root, "objects")) {
        if (!objectsNode->isArray()) {
            if (error) *error = "scene objects must be an array";
            return false;
        }
        for (const geojson::Value& object : objectsNode->array) {
            if (!object.isObject()) {
                if (error) *error = "scene objects entries must be objects";
                return false;
            }
            loaded.objects.push_back(object);
        }
    }
    if (const geojson::Value* assetsNode = documentJsonMember(root, "assets")) {
        if (!AnimationAssetManifest::readJson(*assetsNode, loaded.assets, error))
            return false;
    }
    if (const geojson::Value* features = documentJsonMember(root, "requiredFeatures")) {
        if (features->isArray()) {
            for (const geojson::Value& item : features->array) {
                if (item.type == geojson::Value::Type::String) {
                    loaded.requiredFeatures.push_back(item.string);
                } else {
                    if (error) *error = "scene requiredFeatures entries must be strings";
                    return false;
                }
            }
        } else if (features->isObject()) {
            for (const auto& [featureName, value] : features->object) {
                if (value.type == geojson::Value::Type::Bool && !value.boolean)
                    continue;
                loaded.requiredFeatures.push_back(featureName);
            }
        } else {
            if (error) *error = "scene requiredFeatures must be an array";
            return false;
        }
    }
    geojson::Value extras;
    extras.type = geojson::Value::Type::Object;
    for (const auto& [key, value] : root.object) {
        if (knownTopLevelKey(key)) continue;
        documentJsonSetMember(extras, key, value);
    }
    loaded.extraFields = std::move(extras);
    loaded.normalize();
    std::string validationError;
    if (!loaded.validate(&validationError)) {
        if (error) *error = "scene validation failed: " + validationError;
        return false;
    }
    *this = std::move(loaded);
    return true;
}

bool SceneDocument::saveToFile(const std::string& path, std::string* error) const {
    try {
        const std::filesystem::path p(path);
        if (p.has_parent_path()) {
            std::filesystem::create_directories(p.parent_path());
        }
        const std::string text = serialize();
        const std::string temp = path + ".tmp";
        {
            std::ofstream out(temp, std::ios::binary | std::ios::trunc);
            if (!out) {
                if (error) *error = "cannot open scene file for writing: " + path;
                return false;
            }
            out.write(text.data(), static_cast<std::streamsize>(text.size()));
            out.flush();
            if (!out) {
                out.close();
                std::error_code cleanup;
                std::filesystem::remove(temp, cleanup);
                if (error) *error = "failed writing scene file: " + path;
                return false;
            }
        }
        std::error_code ec;
        std::filesystem::rename(temp, path, ec);
        if (ec) {
            std::filesystem::remove(path, ec);
            ec.clear();
            std::filesystem::rename(temp, path, ec);
            if (ec) {
                std::error_code cleanup;
                std::filesystem::remove(temp, cleanup);
                if (error) *error = "failed to replace scene file: " + ec.message();
                return false;
            }
        }
        return true;
    } catch (const std::exception& e) {
        if (error) *error = e.what();
        return false;
    }
}

bool SceneDocument::loadFromFile(const std::string& path, std::string* error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        if (error) *error = "cannot open scene file: " + path;
        return false;
    }
    std::ostringstream contents;
    contents << in.rdbuf();
    SceneDocument loaded;
    std::string parseError;
    if (!loaded.deserialize(contents.str(), &parseError)) {
        if (error) *error = parseError;
        return false;
    }
    std::string cwdError, parentError;
    std::vector<std::string> cwdWarnings, parentWarnings;
    const bool cwdOk =
        loaded.validateAssetAvailability("", &cwdError, &cwdWarnings);
    bool parentOk = false;
    const std::filesystem::path parent =
        std::filesystem::path(path).parent_path();
    if (!parent.empty()) {
        parentOk = loaded.validateAssetAvailability(
            parent.string(), &parentError, &parentWarnings);
    }
    if (!cwdOk && !parentOk) {
        if (error) {
            *error = "asset validation failed: " +
                     (parent.empty() ? cwdError : parentError);
        }
        return false;
    }
    if (!loaded.validateWeatherProfileAvailability(parent.string(), error,
                                                   nullptr)) {
        return false;
    }
    *this = std::move(loaded);
    return true;
}

bool SceneDocument::exportReferenced(const std::string& path,
                                     const std::string& assetBaseDirectory,
                                     std::string* error) const {
    std::string validationError;
    if (!validate(&validationError, nullptr)) {
        if (error) *error = validationError;
        return false;
    }
    if (!validateAssetAvailability(assetBaseDirectory, error, nullptr))
        return false;
    if (!validateWeatherProfileAvailability(assetBaseDirectory, error, nullptr))
        return false;
    return saveToFile(path, error);
}

bool SceneDocument::exportPortable(const std::string& directory,
                                   const std::string& assetBaseDirectory,
                                   std::string* documentFilePathOut,
                                   std::string* error) const {
    std::string validationError;
    if (!validate(&validationError, nullptr)) {
        if (error) *error = validationError;
        return false;
    }
    namespace fs = std::filesystem;
    try {
        std::error_code ec;
        fs::create_directories(directory, ec);
        if (ec) {
            if (error) {
                *error = "cannot create portable scene directory: " + ec.message();
            }
            return false;
        }
        SceneDocument portable = *this;
        AnimationAssetManifest rewritten;
        if (!assets.copyPortable(assetBaseDirectory,
                                 (fs::path(directory) / "assets").string(),
                                 rewritten, error)) {
            return false;
        }
        std::map<std::string, std::string> pathRewrites;
        for (size_t i = 0; i < assets.assets.size() &&
                           i < rewritten.assets.size(); ++i) {
            const std::string& oldPath = assets.assets[i].path;
            const std::string& newPath = rewritten.assets[i].path;
            if (!oldPath.empty() && !newPath.empty() && oldPath != newPath) {
                pathRewrites[oldPath] = newPath;
            }
        }
        auto rewriteValue = [&](auto&& self, geojson::Value& value) -> void {
            if (value.type == geojson::Value::Type::String) {
                const auto found = pathRewrites.find(value.string);
                if (found != pathRewrites.end()) value.string = found->second;
            } else if (value.type == geojson::Value::Type::Array) {
                for (geojson::Value& item : value.array) self(self, item);
            } else if (value.type == geojson::Value::Type::Object) {
                for (auto& [key, item] : value.object) {
                    (void)key;
                    self(self, item);
                }
            }
        };
        if (!pathRewrites.empty()) {
            geojson::Value* blocks[] = {
                &portable.sceneConfiguration, &portable.terrainConfiguration,
                &portable.initialEnvironment, &portable.proceduralSeeds,
                &portable.materials, &portable.dependencyVersions,
                &portable.extraFields
            };
            for (geojson::Value* block : blocks) rewriteValue(rewriteValue, *block);
            for (geojson::Value& object : portable.objects)
                rewriteValue(rewriteValue, object);
        }
        portable.assets = std::move(rewritten);
        if (portable.weatherProfile.enabled) {
            std::string weatherPath = WeatherDocumentLibrary::resolveReferencePath(
                portable.weatherProfile, assetBaseDirectory);
            if (weatherPath.empty())
                weatherPath = WeatherDocumentLibrary::resolveReferencePath(
                    portable.weatherProfile, {});
            if (weatherPath.empty()) {
                if (error) {
                    *error = "weather profile dependency not found: path='" +
                             portable.weatherProfile.path + "' id='" +
                             portable.weatherProfile.profileId + "'";
                }
                return false;
            }
            WeatherDocument weather;
            std::string weatherError;
            if (!weather.loadFromFile(weatherPath, &weatherError)) {
                if (error) *error = "weather profile '" + weatherPath +
                                    "': " + weatherError;
                return false;
            }
            std::string filename = fs::path(weatherPath).filename().string();
            if (fs::path(filename).extension() !=
                settingsDocumentKindExtension(SettingsDocumentKind::Weather))
                filename += settingsDocumentKindExtension(SettingsDocumentKind::Weather);
            const fs::path targetDir = fs::path(directory) / "assets" / "weather";
            fs::create_directories(targetDir, ec);
            if (ec) {
                if (error) *error = "cannot create portable weather directory: " +
                                    ec.message();
                return false;
            }
            fs::copy_file(weatherPath, targetDir / filename,
                          fs::copy_options::overwrite_existing, ec);
            if (ec) {
                if (error) *error = "cannot copy weather profile: " + ec.message();
                return false;
            }
            portable.weatherProfile.path = "assets/weather/" + filename;
            portable.weatherProfile.profileId = weather.metadata.id;
        }
        const std::string documentPath =
            (fs::path(directory) / "scene.vkscene").string();
        if (!portable.saveToFile(documentPath, error)) return false;
        if (documentFilePathOut) *documentFilePathOut = documentPath;
        return true;
    } catch (const std::exception& e) {
        if (error) *error = e.what();
        return false;
    }
}
