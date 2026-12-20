#include "src/core/animation/AnimationSceneRecipe.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <set>

#include "src/core/animation/AnimationJson.hpp"
#include "src/core/io/JsonWriter.hpp"

namespace {
void normalizeObject(geojson::Value& value) {
    if (!value.isObject()) {
        value = geojson::Value{};
        value.type = geojson::Value::Type::Object;
    }
}
uint64_t fnv(uint64_t h, const void* data, size_t n) {
    const auto* p = static_cast<const unsigned char*>(data);
    for (size_t i = 0; i < n; ++i) { h ^= p[i]; h *= 1099511628211ull; }
    return h;
}
uint64_t fnvStr(uint64_t h, const std::string& s) {
    h = fnv(h, s.data(), s.size());
    const unsigned char sep = 0xffu;
    return fnv(h, &sep, 1u);
}
uint64_t fnvVal(uint64_t h, const geojson::Value& v) {
    return fnvStr(h, animationJsonString(v));
}
std::string lowerCopy(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}
bool forbiddenLookup(const geojson::Value& v, const std::set<std::string>& keys,
                     std::string& found) {
    if (v.isObject()) {
        for (const auto& [name, child] : v.object) {
            const std::string lower = lowerCopy(name);
            if (keys.count(lower)) { found = name; return true; }
            if (forbiddenLookup(child, keys, found)) return true;
        }
    } else if (v.isArray()) {
        for (const geojson::Value& child : v.array)
            if (forbiddenLookup(child, keys, found)) return true;
    }
    return false;
}
const std::set<std::string>& forbiddenKeys() {
    static const std::set<std::string> forbidden = {
        "octree", "octrees", "octreenodes", "octree_nodes", "octree_state",
        "octreebytes", "octree_bytes", "octreefile", "nodes", "children",
        "childblocks", "child_blocks", "childblock", "topology", "sdftopology",
        "sdf_topology", "sdfnodes", "sdf_nodes", "node_array", "nodearray",
        "nodecount", "node_count", "gpucache", "gpu_cache", "vulkanbuffer",
        "vulkan_buffer", "buffers", "gpu_buffers", "gpubuffers", "gbuffer",
        "sdf", "sdfarray", "sdf_array", "sdfdata", "sdf_data", "sdfnodes",
        "octree_data", "octreedata", "octree_payload", "octreepayload",
        "allocations", "cachedgeometry", "cached_geometry", "geometrycache",
        "geometry_cache", "meshcache", "mesh_cache", "savedoctree"
    };
    return forbidden;
}
} // namespace

AnimationSceneRecipe::AnimationSceneRecipe() {
    normalizeObject(sceneConfiguration);
    normalizeObject(terrainConfiguration);
    normalizeObject(initialEnvironment);
    normalizeObject(proceduralSeeds);
    normalizeObject(materials);
    normalizeObject(dependencyVersions);
}

bool AnimationSceneRecipe::containsForbiddenState(std::string* foundKey) const {
    std::string found;
    const geojson::Value* blocks[] = {
        &sceneConfiguration, &terrainConfiguration, &initialEnvironment,
        &proceduralSeeds, &materials, &dependencyVersions
    };
    for (const geojson::Value* block : blocks) {
        if (forbiddenLookup(*block, forbiddenKeys(), found)) {
            if (foundKey) *foundKey = found;
            return true;
        }
    }
    for (const geojson::Value& layer : dynamicLayers) {
        if (forbiddenLookup(layer, forbiddenKeys(), found)) {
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
    for (const AnimationAsset& asset : assets.assets) {
        std::string assetError;
        if (!asset.validateBasic(&assetError)) {
            if (foundKey) *foundKey = assetError;
            return true;
        }
    }
    return false;
}

bool AnimationSceneRecipe::validate(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (sceneType.empty()) return fail("scene recipe type is empty");
    if (sceneName.empty()) return fail("scene recipe name is empty");
    if (!std::isfinite(worldSize) || worldSize <= 0.0f || worldSize > 1.0e7f)
        return fail("scene recipe worldSize invalid");
    if (!std::isfinite(chunkSize) || chunkSize <= 0.0f || chunkSize > worldSize)
        return fail("scene recipe chunkSize invalid");
    const geojson::Value* blocks[] = {
        &sceneConfiguration, &terrainConfiguration, &initialEnvironment,
        &proceduralSeeds, &materials, &dependencyVersions
    };
    for (const geojson::Value* block : blocks) {
        if (!block->isObject()) return fail("scene recipe blocks must be JSON objects");
    }
    for (const geojson::Value& layer : dynamicLayers) {
        if (!layer.isObject()) return fail("scene recipe dynamicLayers entries must be objects");
    }
    for (const geojson::Value& object : objects) {
        if (!object.isObject()) return fail("scene recipe objects entries must be objects");
    }
    for (const std::string& feature : requiredFeatures) {
        if (feature.empty()) return fail("scene recipe required feature id is empty");
    }
    std::string found;
    if (containsForbiddenState(&found))
        return fail("scene recipe contains forbidden generated scene state: " + found);
    std::string assetError;
    if (!assets.validateEntries(&assetError)) return fail(assetError);
    return true;
}

uint64_t AnimationSceneRecipe::contentHash() const {
    uint64_t h = 1469598103934665603ull;
    h = fnvStr(h, sceneType);
    h = fnvStr(h, sceneName);
    h = fnv(h, &worldSize, sizeof(worldSize));
    h = fnv(h, &chunkSize, sizeof(chunkSize));
    h = fnv(h, &seed, sizeof(seed));
    for (const geojson::Value* block : {&sceneConfiguration, &terrainConfiguration,
                                        &initialEnvironment, &proceduralSeeds,
                                        &materials, &dependencyVersions})
        h = fnvVal(h, *block);
    for (const geojson::Value& layer : dynamicLayers) h = fnvVal(h, layer);
    for (const geojson::Value& object : objects) h = fnvVal(h, object);
    for (const std::string& feature : requiredFeatures) h = fnvStr(h, feature);
    const uint64_t assetHash = assets.contentHash();
    h = fnv(h, &assetHash, sizeof(assetHash));
    return h;
}

void AnimationSceneRecipe::writeJson(JsonWriter& w) const {
    w.beginObject();
    w.key("sceneType"); w.string(sceneType);
    w.key("sceneName"); w.string(sceneName);
    w.key("worldSize"); w.number(worldSize);
    w.key("chunkSize"); w.number(chunkSize);
    w.key("seed"); w.string(std::to_string(seed));
    w.key("sceneConfiguration"); animationWriteJson(w, sceneConfiguration);
    w.key("terrainConfiguration"); animationWriteJson(w, terrainConfiguration);
    w.key("initialEnvironment"); animationWriteJson(w, initialEnvironment);
    w.key("proceduralSeeds"); animationWriteJson(w, proceduralSeeds);
    w.key("materials"); animationWriteJson(w, materials);
    w.key("dynamicLayers");
    w.beginArray();
    for (const geojson::Value& layer : dynamicLayers) animationWriteJson(w, layer);
    w.endArray();
    w.key("objects");
    w.beginArray();
    for (const geojson::Value& object : objects) animationWriteJson(w, object);
    w.endArray();
    w.key("assets"); assets.writeJson(w);
    w.key("requiredFeatures");
    w.beginArray();
    for (const std::string& feature : requiredFeatures) w.string(feature);
    w.endArray();
    w.key("dependencyVersions"); animationWriteJson(w, dependencyVersions);
    w.endObject();
}

bool AnimationSceneRecipe::readJson(const geojson::Value& node,
                                    AnimationSceneRecipe& out, std::string* error) {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (!node.isObject()) return fail("sceneRecipe must be an object");
    AnimationSceneRecipe r;
    animationJsonReadString(node, "sceneType", r.sceneType);
    animationJsonReadString(node, "sceneName", r.sceneName);
    double number = 0.0;
    if (animationJsonReadNumber(node, "worldSize", number)) {
        if (number <= 0.0) return fail("sceneRecipe worldSize must be positive");
        r.worldSize = static_cast<float>(number);
    }
    if (animationJsonReadNumber(node, "chunkSize", number)) {
        if (number <= 0.0) return fail("sceneRecipe chunkSize must be positive");
        r.chunkSize = static_cast<float>(number);
    }
    if (const auto* v = animationJsonMember(node, "seed")) {
        if (v->type == geojson::Value::Type::String) {
            try { r.seed = std::stoull(v->string); }
            catch (...) { return fail("sceneRecipe seed invalid"); }
        } else if (animationJsonIsFiniteNumber(*v) && v->number >= 0.0) {
            r.seed = static_cast<uint64_t>(v->number);
        } else return fail("sceneRecipe seed invalid");
    }
    auto readBlock = [&](const char* key, geojson::Value& dst) {
        if (const auto* v = animationJsonMember(node, key)) {
            if (!v->isObject()) return false;
            dst = *v;
        }
        return true;
    };
    if (!readBlock("sceneConfiguration", r.sceneConfiguration) ||
        !readBlock("terrainConfiguration", r.terrainConfiguration) ||
        !readBlock("initialEnvironment", r.initialEnvironment) ||
        !readBlock("proceduralSeeds", r.proceduralSeeds) ||
        !readBlock("materials", r.materials) ||
        !readBlock("dependencyVersions", r.dependencyVersions))
        return fail("sceneRecipe blocks must be JSON objects");
    auto readObjectArray = [&](const char* key, std::vector<geojson::Value>& dst) {
        const auto* v = animationJsonMember(node, key);
        if (!v) return true;
        if (!v->isArray()) return false;
        for (const geojson::Value& item : v->array) {
            if (!item.isObject()) return false;
            dst.push_back(item);
        }
        return true;
    };
    if (!readObjectArray("dynamicLayers", r.dynamicLayers) ||
        !readObjectArray("objects", r.objects))
        return fail("sceneRecipe dynamicLayers/objects must be arrays of objects");
    if (const auto* assets = animationJsonMember(node, "assets")) {
        if (!AnimationAssetManifest::readJson(*assets, r.assets, error)) return false;
    }
    if (const auto* features = animationJsonMember(node, "requiredFeatures")) {
        if (features->isArray()) {
            for (const geojson::Value& item : features->array) {
                if (item.type == geojson::Value::Type::String)
                    r.requiredFeatures.push_back(item.string);
            }
        } else if (features->isObject()) {
            // Accept an object of feature => bool/requirement from early v2
            // drafts, converting deterministically.
            for (const auto& [name, value] : features->object) {
                if (value.type == geojson::Value::Type::Bool && !value.boolean) continue;
                r.requiredFeatures.push_back(name);
            }
        } else return fail("sceneRecipe requiredFeatures must be an array");
    }
    if (!r.validate(error)) return false;
    out = std::move(r);
    return true;
}
