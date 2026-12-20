#include "src/core/animation/AnimationCpuSceneHost.hpp"

#include <algorithm>
#include <cmath>
#include <sstream>

#include <glm/gtc/quaternion.hpp>

#include "src/core/animation/AnimationJson.hpp"

namespace {

geojson::Value object() {
    geojson::Value v;
    v.type = geojson::Value::Type::Object;
    return v;
}
geojson::Value number(double n) {
    geojson::Value v;
    v.type = geojson::Value::Type::Number;
    v.number = n;
    return v;
}
geojson::Value string(const std::string& s) {
    geojson::Value v;
    v.type = geojson::Value::Type::String;
    v.string = s;
    return v;
}
geojson::Value boolean(bool b) {
    geojson::Value v;
    v.type = geojson::Value::Type::Bool;
    v.boolean = b;
    return v;
}
geojson::Value array() {
    geojson::Value v;
    v.type = geojson::Value::Type::Array;
    return v;
}
bool isObject(const geojson::Value* v) { return v && v->isObject(); }
geojson::Value* ensureChildObject(geojson::Value& parent, const std::string& key) {
    if (!parent.isObject()) parent = object();
    geojson::Value* child = animationJsonMutableMember(parent, key.c_str());
    if (!child) {
        geojson::Value fresh = object();
        animationJsonSetMember(parent, key, std::move(fresh));
        child = animationJsonMutableMember(parent, key.c_str());
    }
    if (!child->isObject()) *child = object();
    return child;
}
geojson::Value* ensureChildArray(geojson::Value& parent, const std::string& key) {
    if (!parent.isObject()) parent = object();
    geojson::Value* child = animationJsonMutableMember(parent, key.c_str());
    if (!child) {
        geojson::Value fresh = array();
        animationJsonSetMember(parent, key, std::move(fresh));
        child = animationJsonMutableMember(parent, key.c_str());
    }
    if (!child->isArray()) *child = array();
    return child;
}
void deepMerge(geojson::Value& target, const geojson::Value& patch) {
    if (!patch.isObject()) {
        target = patch;
        return;
    }
    if (!target.isObject()) target = object();
    for (const auto& [key, value] : patch.object) {
        geojson::Value* existing = animationJsonMutableMember(target, key.c_str());
        if (existing && existing->isObject() && value.isObject()) {
            deepMerge(*existing, value);
        } else {
            animationJsonSetMember(target, key, value);
        }
    }
}
bool isMetaKey(const std::string& key) {
    return key == "commandId" || key == "commandType" || key == "time" ||
           key == "frame" || key == "sequence";
}
geojson::Value stripCommandMeta(const geojson::Value& value) {
    if (!value.isObject()) return value;
    geojson::Value out = object();
    for (const auto& [key, child] : value.object) {
        if (isMetaKey(key)) continue;
        animationJsonSetMember(out, key, child);
    }
    return out;
}
bool readVec3(const geojson::Value* v, double out[3]) {
    if (!v || !v->isArray() || v->array.size() < 3) return false;
    for (int i = 0; i < 3; ++i) {
        if (!animationJsonIsFiniteNumber(v->array[static_cast<size_t>(i)])) return false;
        out[i] = v->array[static_cast<size_t>(i)].number;
    }
    return true;
}
bool readVec4(const geojson::Value* v, double out[4]) {
    if (!v || !v->isArray() || v->array.size() < 4) return false;
    for (int i = 0; i < 4; ++i) {
        if (!animationJsonIsFiniteNumber(v->array[static_cast<size_t>(i)])) return false;
        out[i] = v->array[static_cast<size_t>(i)].number;
    }
    return true;
}
geojson::Value vec3(double a, double b, double c) {
    geojson::Value v = array();
    v.array.push_back(number(a));
    v.array.push_back(number(b));
    v.array.push_back(number(c));
    return v;
}
uint64_t fnv(uint64_t h, const std::string& s) {
    for (unsigned char c : s) { h ^= c; h *= 1099511628211ull; }
    return h;
}
std::string asString(const geojson::Value* v) {
    if (!v) return {};
    if (v->type == geojson::Value::Type::String) return v->string;
    if (animationJsonIsFiniteNumber(*v))
        return std::to_string(static_cast<long long>(std::llround(v->number)));
    return {};
}
int normalizePreset(const geojson::Value* v) {
    if (!v) return 1;
    if (v->type == geojson::Value::Type::String) {
        const char* names[] = {"Clear", "PartlyCloudy", "Partly Cloudy", "Overcast",
                               "Rain", "Storm", "Fog", "Snow"};
        const int ids[] = {0, 1, 1, 2, 3, 4, 5, 6};
        for (int i = 0; i < 8; ++i) if (v->string == names[i]) return ids[i];
    }
    if (animationJsonIsFiniteNumber(*v))
        return std::clamp(static_cast<int>(std::llround(v->number)), 0, 6);
    return 1;
}
const char* presetName(int i) {
    static const char* names[] = {"Clear", "PartlyCloudy", "Overcast", "Rain", "Storm", "Fog", "Snow"};
    return names[std::clamp(i, 0, 6)];
}
int normalizeSeason(const geojson::Value* v) {
    if (!v) return 1;
    if (v->type == geojson::Value::Type::String) {
        const char* names[] = {"Spring", "Summer", "Autumn", "Winter"};
        for (int i = 0; i < 4; ++i) if (v->string == names[i]) return i;
    }
    if (animationJsonIsFiniteNumber(*v))
        return std::clamp(static_cast<int>(std::llround(v->number)), 0, 3);
    return 1;
}
const char* seasonName(int i) {
    static const char* names[] = {"Spring", "Summer", "Autumn", "Winter"};
    return names[std::clamp(i, 0, 3)];
}
int normalizeTime(const geojson::Value* v) {
    if (!v) return 3;
    if (v->type == geojson::Value::Type::String) {
        const char* names[] = {"Dawn", "Morning", "Noon", "Afternoon", "Sunset", "Night"};
        for (int i = 0; i < 6; ++i) if (v->string == names[i]) return i;
    }
    if (animationJsonIsFiniteNumber(*v))
        return std::clamp(static_cast<int>(std::llround(v->number)), 0, 5);
    return 3;
}
const char* timeName(int i) {
    static const char* names[] = {"Dawn", "Morning", "Noon", "Afternoon", "Sunset", "Night"};
    return names[std::clamp(i, 0, 5)];
}
bool fail(std::string* error, const std::string& message) {
    if (error) *error = message;
    return false;
}

} // namespace

AnimationCpuSceneHost::AnimationCpuSceneHost() {
    document_ = object();
    animationJsonSetMember(document_, "scene", object());
    animationJsonSetMember(document_, "layers", object());
    animationJsonSetMember(document_, "objects", object());
    animationJsonSetMember(document_, "materials", object());
    animationJsonSetMember(document_, "brushes", object());
    animationJsonSetMember(document_, "brushApplications", array());
    animationJsonSetMember(document_, "environment", object());
    animationJsonSetMember(document_, "camera", object());
    animationJsonSetMember(document_, "renderSettings", object());
    animationJsonSetMember(document_, "properties", object());
    animationJsonSetMember(document_, "simulation", object());
}

bool AnimationCpuSceneHost::hostReset(const AnimationSceneRecipe& recipe,
                                      std::string* error) {
    std::string recipeError;
    if (!recipe.validate(&recipeError)) return fail(error, recipeError);
    document_ = object();
    geojson::Value scene = object();
    animationJsonSetMember(scene, "sceneType", string(recipe.sceneType));
    animationJsonSetMember(scene, "sceneName", string(recipe.sceneName));
    animationJsonSetMember(scene, "worldSize", number(recipe.worldSize));
    animationJsonSetMember(scene, "chunkSize", number(recipe.chunkSize));
    animationJsonSetMember(scene, "seed", string(std::to_string(recipe.seed)));
    animationJsonSetMember(scene, "configuration", stripCommandMeta(recipe.sceneConfiguration));
    animationJsonSetMember(scene, "terrain", stripCommandMeta(recipe.terrainConfiguration));
    animationJsonSetMember(scene, "proceduralSeeds", stripCommandMeta(recipe.proceduralSeeds));
    animationJsonSetMember(document_, "scene", std::move(scene));

    geojson::Value layers = object();
    auto addDefaultLayer = [&](const std::string& id, const std::string& name,
                               const std::string& renderer) {
        geojson::Value layer = object();
        animationJsonSetMember(layer, "layerId", string(id));
        animationJsonSetMember(layer, "name", string(name));
        animationJsonSetMember(layer, "renderer", string(renderer));
        animationJsonSetMember(layer, "enabled", boolean(true));
        animationJsonSetMember(layers, id, std::move(layer));
    };
    addDefaultLayer("0", "Opaque", "Solid");
    addDefaultLayer("1", "Transparent", "Water");
    for (const geojson::Value& declared : recipe.dynamicLayers) {
        if (!declared.isObject()) continue;
        std::string id = asString(animationJsonMember(declared, "layerId"));
        if (id.empty()) id = asString(animationJsonMember(declared, "id"));
        if (id.empty()) id = asString(animationJsonMember(declared, "name"));
        if (id.empty()) id = std::to_string(layers.object.size());
        geojson::Value layer = declared;
        if (!animationJsonMember(layer, "layerId"))
            animationJsonSetMember(layer, "layerId", string(id));
        animationJsonSetMember(layers, id, std::move(layer));
    }
    animationJsonSetMember(document_, "layers", std::move(layers));

    geojson::Value objects = object();
    for (const geojson::Value& objectDecl : recipe.objects) {
        if (!objectDecl.isObject()) continue;
        std::string id = asString(animationJsonMember(objectDecl, "objectId"));
        if (id.empty()) id = asString(animationJsonMember(objectDecl, "id"));
        if (id.empty()) id = asString(animationJsonMember(objectDecl, "name"));
        if (id.empty()) id = "object_" + std::to_string(objects.object.size() + 1);
        geojson::Value copy = objectDecl;
        animationJsonSetMember(copy, "objectId", string(id));
        animationJsonSetMember(objects, id, std::move(copy));
    }
    // Accept objects declared inside sceneConfiguration as a convenience.
    if (const auto* cfg = animationJsonMember(recipe.sceneConfiguration, "objects");
        cfg && cfg->isArray()) {
        for (const geojson::Value& decl : cfg->array) {
            if (!decl.isObject()) continue;
            std::string id = asString(animationJsonMember(decl, "objectId"));
            if (id.empty()) id = asString(animationJsonMember(decl, "id"));
            if (id.empty()) id = "object_" + std::to_string(objects.object.size() + 1);
            geojson::Value copy = decl;
            animationJsonSetMember(copy, "objectId", string(id));
            animationJsonSetMember(objects, id, std::move(copy));
        }
    }
    animationJsonSetMember(document_, "objects", std::move(objects));

    geojson::Value materials = object();
    if (recipe.materials.isObject()) {
        for (const auto& [key, value] : recipe.materials.object)
            animationJsonSetMember(materials, key, value);
    }
    animationJsonSetMember(document_, "materials", std::move(materials));
    animationJsonSetMember(document_, "brushes", object());
    animationJsonSetMember(document_, "brushApplications", array());

    geojson::Value environment = object();
    animationJsonSetMember(environment, "lights", object());
    animationJsonSetMember(environment, "sun", object());
    animationJsonSetMember(environment, "moon", object());
    animationJsonSetMember(environment, "sky", object());
    animationJsonSetMember(environment, "atmosphere", object());
    animationJsonSetMember(environment, "fog", object());
    animationJsonSetMember(environment, "clouds", object());
    animationJsonSetMember(environment, "snow", object());
    animationJsonSetMember(environment, "wind", object());
    animationJsonSetMember(environment, "water", object());
    geojson::Value weather = object();
    animationJsonSetMember(weather, "preset", string("PartlyCloudy"));
    animationJsonSetMember(weather, "season", string("Summer"));
    animationJsonSetMember(weather, "timeOfDay", string("Afternoon"));
    animationJsonSetMember(weather, "enabled", boolean(true));
    animationJsonSetMember(environment, "weather", std::move(weather));
    if (recipe.initialEnvironment.isObject())
        deepMerge(environment, stripCommandMeta(recipe.initialEnvironment));
    // Normalize known weather keys if provided in the initial environment.
    if (geojson::Value* weatherObj = animationJsonMutableMember(environment, "weather");
        weatherObj && weatherObj->isObject()) {
        if (const auto* p = animationJsonMember(*weatherObj, "preset")) {
            const int idx = normalizePreset(p);
            animationJsonSetMember(*weatherObj, "preset", string(presetName(idx)));
        }
        if (const auto* s = animationJsonMember(*weatherObj, "season")) {
            const int idx = normalizeSeason(s);
            animationJsonSetMember(*weatherObj, "season", string(seasonName(idx)));
        }
        if (const auto* t = animationJsonMember(*weatherObj, "timeOfDay")) {
            const int idx = normalizeTime(t);
            animationJsonSetMember(*weatherObj, "timeOfDay", string(timeName(idx)));
        }
    }
    animationJsonSetMember(document_, "environment", std::move(environment));
    animationJsonSetMember(document_, "camera", object());
    animationJsonSetMember(document_, "renderSettings", object());
    animationJsonSetMember(document_, "properties", object());
    animationJsonSetMember(document_, "simulation", object());
    return true;
}

bool AnimationCpuSceneHost::hostConfigureScene(const std::string& domain,
                                               const geojson::Value& parameters,
                                               std::string* error) {
    geojson::Value* scene = ensureChildObject(document_, "scene");
    if (domain == "terrain") {
        animationJsonSetMember(*scene, "terrain", stripCommandMeta(parameters));
        if (const auto* seed = animationJsonMember(parameters, "seed")) {
            if (seed->type == geojson::Value::Type::String)
                animationJsonSetMember(*scene, "seed", *seed);
            else if (animationJsonIsFiniteNumber(*seed))
                animationJsonSetMember(*scene, "seed", string(std::to_string(static_cast<long long>(seed->number))));
        }
        return true;
    }
    geojson::Value payload = stripCommandMeta(parameters);
    if (const auto* props = animationJsonMember(payload, "properties"); props && props->isObject())
        deepMerge(*scene, *props);
    else if (const auto* cfg = animationJsonMember(payload, "sceneConfiguration");
             cfg && cfg->isObject()) {
        geojson::Value* conf = ensureChildObject(*scene, "configuration");
        deepMerge(*conf, *cfg);
    } else {
        deepMerge(*scene, payload);
    }
    return true;
}

bool AnimationCpuSceneHost::hostLayerOperation(const std::string& operation,
                                               const std::string& layerId,
                                               const geojson::Value& parameters,
                                               std::string* error) {
    if (layerId.empty()) return fail(error, "layer id is empty");
    geojson::Value* layers = ensureChildObject(document_, "layers");
    if (operation == "add") {
        if (animationJsonMember(*layers, layerId.c_str()))
            return fail(error, "layer already exists: " + layerId);
        geojson::Value layer = stripCommandMeta(parameters);
        if (!layer.isObject()) layer = object();
        animationJsonSetMember(layer, "layerId", string(layerId));
        if (!animationJsonMember(layer, "name"))
            animationJsonSetMember(layer, "name", string(layerId));
        if (!animationJsonMember(layer, "enabled"))
            animationJsonSetMember(layer, "enabled", boolean(true));
        animationJsonSetMember(*layers, layerId, std::move(layer));
        return true;
    }
    geojson::Value* existing = animationJsonMutableMember(*layers, layerId.c_str());
    if (!existing) return fail(error, "layer not found: " + layerId);
    if (operation == "remove") {
        animationJsonSetMember(*layers, layerId, geojson::Value{});
        // Remove key (set null is equivalent for logical state, but erase key
        // for clean equivalence).
        layers->object.erase(std::remove_if(layers->object.begin(), layers->object.end(),
            [&](const auto& entry) { return entry.first == layerId; }), layers->object.end());
        return true;
    }
    if (operation == "configure") {
        geojson::Value patch = stripCommandMeta(parameters);
        if (patch.isObject()) deepMerge(*existing, patch);
        animationJsonSetMember(*existing, "layerId", string(layerId));
        return true;
    }
    return fail(error, "unknown layer operation: " + operation);
}

bool AnimationCpuSceneHost::hostObjectOperation(const std::string& operation,
                                                const std::string& objectId,
                                                const geojson::Value& parameters,
                                                std::string* error) {
    geojson::Value* objects = ensureChildObject(document_, "objects");
    auto requireId = [&]() { return !objectId.empty(); };
    if (operation == "create") {
        if (!requireId()) return fail(error, "create object requires objectId");
        if (animationJsonMember(*objects, objectId.c_str()))
            return fail(error, "object already exists: " + objectId);
        geojson::Value objectValue = stripCommandMeta(parameters);
        if (!objectValue.isObject()) objectValue = object();
        animationJsonSetMember(objectValue, "objectId", string(objectId));
        animationJsonSetMember(*objects, objectId, std::move(objectValue));
        return true;
    }
    if (operation == "add_vegetation" || operation == "add_water" ||
        operation == "add_road" || operation == "add_procedural_structure") {
        std::string id = objectId;
        if (id.empty()) {
            const std::string prefix = operation == "add_vegetation" ? "vegetation_" :
                operation == "add_water" ? "water_" :
                operation == "add_road" ? "road_" : "structure_";
            int n = 1;
            do { id = prefix + std::to_string(n++); } while (animationJsonMember(*objects, id.c_str()));
        }
        if (animationJsonMember(*objects, id.c_str()))
            return fail(error, "object already exists: " + id);
        geojson::Value objectValue = stripCommandMeta(parameters);
        if (!objectValue.isObject()) objectValue = object();
        animationJsonSetMember(objectValue, "objectId", string(id));
        animationJsonSetMember(objectValue, "kind", string(operation));
        animationJsonSetMember(*objects, id, std::move(objectValue));
        return true;
    }
    if (!requireId()) return fail(error, operation + " requires objectId");
    geojson::Value* existing = animationJsonMutableMember(*objects, objectId.c_str());
    if (!existing) return fail(error, "object not found: " + objectId);
    if (operation == "delete") {
        objects->object.erase(std::remove_if(objects->object.begin(), objects->object.end(),
            [&](const auto& entry) { return entry.first == objectId; }), objects->object.end());
        return true;
    }
    if (operation == "transform") {
        geojson::Value patch = stripCommandMeta(parameters);
        if (patch.isObject()) deepMerge(*existing, patch);
        animationJsonSetMember(*existing, "objectId", string(objectId));
        return true;
    }
    if (operation == "set_material") {
        const auto* mat = animationJsonMember(parameters, "materialId");
        if (!mat) mat = animationJsonMember(parameters, "material");
        if (!mat) return fail(error, "SetObjectMaterial requires materialId");
        animationJsonSetMember(*existing, "materialId", *mat);
        return true;
    }
    if (operation == "set_visibility") {
        const auto* vis = animationJsonMember(parameters, "visible");
        if (!vis) vis = animationJsonMember(parameters, "enabled");
        if (!vis || vis->type != geojson::Value::Type::Bool)
            return fail(error, "SetObjectVisibility requires boolean visible");
        animationJsonSetMember(*existing, "visible", *vis);
        return true;
    }
    return fail(error, "unknown object operation: " + operation);
}

bool AnimationCpuSceneHost::hostMaterialOperation(const std::string& operation,
                                                  const std::string& materialId,
                                                  const geojson::Value& parameters,
                                                  std::string* error) {
    if (materialId.empty()) return fail(error, "material id is empty");
    geojson::Value* materials = ensureChildObject(document_, "materials");
    if (operation != "configure") return fail(error, "unknown material operation: " + operation);
    geojson::Value* existing = animationJsonMutableMember(*materials, materialId.c_str());
    if (!existing) {
        geojson::Value fresh = object();
        animationJsonSetMember(*materials, materialId, std::move(fresh));
        existing = animationJsonMutableMember(*materials, materialId.c_str());
    }
    geojson::Value patch = stripCommandMeta(parameters);
    if (patch.isObject()) deepMerge(*existing, patch);
    animationJsonSetMember(*existing, "materialId", string(materialId));
    return true;
}

bool AnimationCpuSceneHost::hostBrushOperation(const std::string& operation,
                                               const std::string& brushId,
                                               const geojson::Value& parameters,
                                               std::string* error) {
    if (brushId.empty()) return fail(error, "brush id is empty");
    geojson::Value* brushes = ensureChildObject(document_, "brushes");
    if (operation == "create") {
        if (animationJsonMember(*brushes, brushId.c_str()))
            return fail(error, "brush already exists: " + brushId);
        const auto* entry = animationJsonMember(parameters, "entry");
        if (!isObject(entry)) return fail(error, "CreateBrush requires entry object");
        geojson::Value copy = *entry;
        if (!animationJsonMember(copy, "sdfType") || !animationJsonMember(copy, "brushMode"))
            return fail(error, "CreateBrush entry is missing sdfType/brushMode");
        animationJsonSetMember(*brushes, brushId, std::move(copy));
        return true;
    }
    geojson::Value* existing = animationJsonMutableMember(*brushes, brushId.c_str());
    if (!existing) return fail(error, "brush not found: " + brushId);
    if (operation == "edit") {
        const geojson::Value* patch = animationJsonMember(parameters, "entry");
        if (!patch) patch = animationJsonMember(parameters, "changes");
        if (!patch) patch = animationJsonMember(parameters, "patch");
        if (!isObject(patch)) return fail(error, "EditBrush requires entry/changes/patch object");
        deepMerge(*existing, *patch);
        return true;
    }
    if (operation == "move") {
        const geojson::Value* pos = animationJsonMember(parameters, "position");
        if (!pos) pos = animationJsonMember(parameters, "translate");
        double values[3];
        if (readVec3(pos, values)) {
            animationJsonSetMember(*existing, "translate", vec3(values[0], values[1], values[2]));
            return true;
        }
        const geojson::Value* delta = animationJsonMember(parameters, "delta");
        if (!delta) delta = animationJsonMember(parameters, "offset");
        if (!readVec3(delta, values)) return fail(error, "MoveBrush requires valid vec3 position/delta");
        double current[3] = {0, 0, 0};
        readVec3(animationJsonMember(*existing, "translate"), current);
        animationJsonSetMember(*existing, "translate",
            vec3(current[0] + values[0], current[1] + values[1], current[2] + values[2]));
        return true;
    }
    if (operation == "rotate") {
        const geojson::Value* rotation = animationJsonMember(parameters, "rotation");
        if (!rotation) rotation = animationJsonMember(parameters, "rot");
        double q[4];
        if (readVec4(rotation, q)) {
            geojson::Value quat = array();
            for (double v : q) quat.array.push_back(number(v));
            animationJsonSetMember(*existing, "rot", std::move(quat));
            return true;
        }
        double euler[3];
        const geojson::Value* eulerValue = animationJsonMember(parameters, "euler");
        bool any = false;
        double currentYaw = 0, currentPitch = 0, currentRoll = 0;
        animationJsonReadNumber(*existing, "yaw", currentYaw);
        animationJsonReadNumber(*existing, "pitch", currentPitch);
        animationJsonReadNumber(*existing, "roll", currentRoll);
        if (eulerValue && readVec3(eulerValue, euler)) {
            currentYaw = euler[0]; currentPitch = euler[1]; currentRoll = euler[2];
            animationJsonSetMember(*existing, "yaw", number(currentYaw));
            animationJsonSetMember(*existing, "pitch", number(currentPitch));
            animationJsonSetMember(*existing, "roll", number(currentRoll));
            any = true;
        }
        const bool delta = animationJsonMember(parameters, "delta") != nullptr;
        for (const char* key : {"yaw", "pitch", "roll"}) {
            double v = 0;
            if (!animationJsonReadNumber(parameters, key, v)) continue;
            double* dst = std::string(key) == "yaw" ? &currentYaw :
                          std::string(key) == "pitch" ? &currentPitch : &currentRoll;
            *dst = delta ? *dst + v : v;
            animationJsonSetMember(*existing, key, number(*dst));
            any = true;
        }
        if (!any) return fail(error, "RotateBrush requires rotation/euler/yaw/pitch/roll");
        const glm::quat qy = glm::angleAxis(glm::radians(static_cast<float>(currentYaw)), glm::vec3(0, 1, 0));
        const glm::quat qp = glm::angleAxis(glm::radians(static_cast<float>(currentPitch)), glm::vec3(1, 0, 0));
        const glm::quat qr = glm::angleAxis(glm::radians(static_cast<float>(currentRoll)), glm::vec3(0, 0, 1));
        const glm::quat rotationQ = glm::normalize(qy * qp * qr);
        geojson::Value rotOut = array();
        for (float v : {rotationQ.w, rotationQ.x, rotationQ.y, rotationQ.z}) rotOut.array.push_back(number(v));
        animationJsonSetMember(*existing, "rot", std::move(rotOut));
        return true;
    }
    if (operation == "scale") {
        const geojson::Value* scale = animationJsonMember(parameters, "scale");
        double values[3];
        if (readVec3(scale, values)) {
            if (values[0] <= 0 || values[1] <= 0 || values[2] <= 0)
                return fail(error, "ScaleBrush scale must be positive");
            animationJsonSetMember(*existing, "scale", vec3(values[0], values[1], values[2]));
            return true;
        }
        double factor = 1.0;
        if (!animationJsonReadNumber(parameters, "factor", factor) || factor <= 0.0)
            return fail(error, "ScaleBrush requires vec3 scale or positive factor");
        double current[3] = {64, 64, 64};
        readVec3(animationJsonMember(*existing, "scale"), current);
        animationJsonSetMember(*existing, "scale",
            vec3(current[0] * factor, current[1] * factor, current[2] * factor));
        return true;
    }
    if (operation == "set_operation") {
        bool any = false;
        if (const auto* v = animationJsonMember(parameters, "sdfType")) {
            if (!animationJsonIsFiniteNumber(*v)) return fail(error, "sdfType must be numeric");
            const int sdfType = static_cast<int>(std::llround(v->number));
            if (sdfType < 0 || sdfType > 12) return fail(error, "sdfType out of range");
            animationJsonSetMember(*existing, "sdfType", number(sdfType));
            any = true;
        }
        if (const auto* v = animationJsonMember(parameters, "brushMode")) {
            if (!animationJsonIsFiniteNumber(*v)) return fail(error, "brushMode must be numeric");
            const int mode = static_cast<int>(std::llround(v->number));
            if (mode < 0 || mode > 2) return fail(error, "brushMode out of range");
            animationJsonSetMember(*existing, "brushMode", number(mode));
            any = true;
        }
        if (const auto* v = animationJsonMember(parameters, "operation")) {
            std::string op;
            if (v->type == geojson::Value::Type::String) op = v->string;
            int mode = 0;
            if (op == "add" || op == "Add") mode = 0;
            else if (op == "remove" || op == "Remove") mode = 1;
            else if (op == "paint" || op == "Paint") mode = 2;
            else if (animationJsonIsFiniteNumber(*v)) mode = std::clamp(static_cast<int>(v->number), 0, 2);
            else return fail(error, "unknown brush operation: " + op);
            animationJsonSetMember(*existing, "brushMode", number(mode));
            any = true;
        }
        for (const char* key : {"targetLayer", "materialIndex"}) {
            if (const auto* v = animationJsonMember(parameters, key)) {
                if (!animationJsonIsFiniteNumber(*v)) return fail(error, std::string(key) + " must be numeric");
                animationJsonSetMember(*existing, key, number(static_cast<int>(std::llround(v->number))));
                any = true;
            }
        }
        if (!any) return fail(error, "SetBrushOperation has no recognized properties");
        return true;
    }
    if (operation == "set_falloff" || operation == "set_material") {
        static const char* falloffKeys[] = {
            "minSize", "falloff", "useEffect", "effectType", "effectAmplitude",
            "effectFrequency", "effectThreshold", "effectCellSize", "effectBrightness",
            "effectContrast", "useSecondarySdf", "secondarySdfDisplacement",
            "secondarySdfRepeat", "secondarySdfRadius", "secondarySdfHeight",
            "secondarySdfBlend"
        };
        static const char* materialKeys[] = {
            "materialIndex", "textureMixerId", "textureMixerBrush", "textureMixerBlend",
            "opacity", "hsv", "svgPath", "svgTintFromFill", "renderEnabled",
            "useSecondarySdf", "secondarySdfType", "secondarySdfOperation",
            "secondarySdfTargetType", "useInterpolation", "interpolationFactor"
        };
        bool any = false;
        auto copyKeys = [&](const char* const* keys, size_t count) {
            for (size_t i = 0; i < count; ++i) {
                if (const auto* v = animationJsonMember(parameters, keys[i])) {
                    if (v->type == geojson::Value::Type::Null) continue;
                    animationJsonSetMember(*existing, keys[i], *v);
                    any = true;
                }
            }
        };
        if (operation == "set_falloff")
            copyKeys(falloffKeys, sizeof(falloffKeys) / sizeof(falloffKeys[0]));
        else
            copyKeys(materialKeys, sizeof(materialKeys) / sizeof(materialKeys[0]));
        if (!any) return fail(error, "brush property command has no recognized properties");
        return true;
    }
    if (operation == "apply") {
        const auto* entry = animationJsonMember(parameters, "entry");
        if (!isObject(entry)) return fail(error, "ApplyBrush requires complete brush entry snapshot in 'entry'");
        if (!animationJsonMember(*entry, "sdfType") || !animationJsonMember(*entry, "brushMode"))
            return fail(error, "ApplyBrush entry snapshot is incomplete");
        geojson::Value application = object();
        animationJsonSetMember(application, "brushId", string(brushId));
        animationJsonSetMember(application, "entry", *entry);
        const auto* sweep = animationJsonMember(parameters, "sweepStart");
        if (!sweep) sweep = animationJsonMember(*entry, "translate");
        animationJsonSetMember(application, "sweepStart", sweep ? *sweep : vec3(0, 0, 0));
        for (const char* key : {"targetLayer", "operation", "strength", "falloff",
                                "smoothness", "seed", "time", "frame", "sequence",
                                "commandId", "brushId"}) {
            if (std::string(key) == "brushId" || std::string(key) == "targetLayer") continue;
            if (const auto* v = animationJsonMember(parameters, key))
                animationJsonSetMember(application, key, *v);
        }
        if (const auto* target = animationJsonMember(*entry, "targetLayer"))
            animationJsonSetMember(application, "targetLayer", *target);
        if (const auto* op = animationJsonMember(*entry, "brushMode"))
            animationJsonSetMember(application, "operation", *op);
        geojson::Value* apps = ensureChildArray(document_, "brushApplications");
        apps->array.push_back(std::move(application));
        return true;
    }
    if (operation == "remove") {
        brushes->object.erase(std::remove_if(brushes->object.begin(), brushes->object.end(),
            [&](const auto& entry) { return entry.first == brushId; }), brushes->object.end());
        return true;
    }
    return fail(error, "unknown brush operation: " + operation);
}

bool AnimationCpuSceneHost::hostEnvironmentOperation(const std::string& operation,
                                                     const std::string& target,
                                                     const geojson::Value& parameters,
                                                     std::string* error) {
    geojson::Value* environment = ensureChildObject(document_, "environment");
    const geojson::Value payload = stripCommandMeta(parameters);
    auto mergeBlock = [&](const char* block, const geojson::Value* source) {
        geojson::Value* dest = ensureChildObject(*environment, block);
        if (source && source->isObject()) deepMerge(*dest, *source);
        else if (payload.isObject()) deepMerge(*dest, payload);
        else *dest = object();
    };
    if (operation == "configure_light") {
        geojson::Value* lights = ensureChildObject(*environment, "lights");
        geojson::Value* dest = ensureChildObject(*lights, target.empty() ? "default" : target);
        if (payload.isObject()) deepMerge(*dest, payload);
        animationJsonSetMember(*dest, "lightId", string(target.empty() ? "default" : target));
        return true;
    }
    if (operation == "configure_sun") { mergeBlock("sun", nullptr); return true; }
    if (operation == "configure_moon") { mergeBlock("moon", nullptr); return true; }
    if (operation == "configure_sky") { mergeBlock("sky", nullptr); return true; }
    if (operation == "configure_atmosphere") { mergeBlock("atmosphere", nullptr); return true; }
    if (operation == "configure_fog") { mergeBlock("fog", nullptr); return true; }
    if (operation == "configure_snow") { mergeBlock("snow", nullptr); return true; }
    if (operation == "configure_clouds") { mergeBlock("clouds", nullptr); return true; }
    if (operation == "configure_water") { mergeBlock("water", nullptr); return true; }
    if (operation == "configure_wind") { mergeBlock("wind", nullptr); return true; }
    if (operation == "configure_weather") {
        geojson::Value* weather = ensureChildObject(*environment, "weather");
        if (payload.isObject()) deepMerge(*weather, payload);
        return true;
    }
    geojson::Value* weather = ensureChildObject(*environment, "weather");
    if (operation == "set_weather_preset") {
        const geojson::Value* v = animationJsonMember(parameters, "preset");
        if (!v) v = animationJsonMember(parameters, "value");
        if (!v) return fail(error, "SetWeatherPreset requires preset");
        const int idx = normalizePreset(v);
        animationJsonSetMember(*weather, "preset", string(presetName(idx)));
        animationJsonSetMember(*weather, "presetIndex", number(idx));
        return true;
    }
    if (operation == "set_weather_enabled") {
        const geojson::Value* v = animationJsonMember(parameters, "enabled");
        if (!v) v = animationJsonMember(parameters, "value");
        if (!v || v->type != geojson::Value::Type::Bool)
            return fail(error, "SetWeatherEnabled requires bool enabled");
        animationJsonSetMember(*weather, "enabled", *v);
        return true;
    }
    if (operation == "set_time_of_day") {
        const geojson::Value* v = animationJsonMember(parameters, "timeOfDay");
        if (!v) v = animationJsonMember(parameters, "value");
        if (!v) return fail(error, "SetTimeOfDay requires timeOfDay");
        const int idx = normalizeTime(v);
        animationJsonSetMember(*weather, "timeOfDay", string(timeName(idx)));
        animationJsonSetMember(*weather, "timeOfDayIndex", number(idx));
        return true;
    }
    if (operation == "set_season") {
        const geojson::Value* v = animationJsonMember(parameters, "season");
        if (!v) v = animationJsonMember(parameters, "value");
        if (!v) return fail(error, "SetSeason requires season");
        const int idx = normalizeSeason(v);
        animationJsonSetMember(*weather, "season", string(seasonName(idx)));
        animationJsonSetMember(*weather, "seasonIndex", number(idx));
        return true;
    }
    return fail(error, "unknown environment operation: " + operation);
}

bool AnimationCpuSceneHost::hostCameraOperation(const std::string& operation,
                                                const geojson::Value& parameters,
                                                std::string* error) {
    if (operation != "set_pose") return fail(error, "unknown camera operation: " + operation);
    double pos[3];
    if (!readVec3(animationJsonMember(parameters, "position"), pos))
        return fail(error, "SetCameraPose requires vec3 position");
    double quat[4] = {1, 0, 0, 0};
    const auto* orientation = animationJsonMember(parameters, "orientation");
    if (!orientation) orientation = animationJsonMember(parameters, "rotation");
    if (orientation && !readVec4(orientation, quat))
        return fail(error, "SetCameraPose orientation must be vec4 [w,x,y,z]");
    geojson::Value* camera = ensureChildObject(document_, "camera");
    geojson::Value payload = stripCommandMeta(parameters);
    if (payload.isObject()) deepMerge(*camera, payload);
    animationJsonSetMember(*camera, "position", vec3(pos[0], pos[1], pos[2]));
    geojson::Value q = array();
    for (double v : quat) q.array.push_back(number(v));
    animationJsonSetMember(*camera, "orientation", std::move(q));
    return true;
}

bool AnimationCpuSceneHost::hostRenderOperation(const std::string& operation,
                                                const geojson::Value& parameters,
                                                std::string* error) {
    if (operation != "configure_render")
        return fail(error, "unknown render operation: " + operation);
    geojson::Value* settings = ensureChildObject(document_, "renderSettings");
    geojson::Value payload = stripCommandMeta(parameters);
    if (!payload.isObject()) return fail(error, "ConfigureRenderSettings parameters must be object");
    deepMerge(*settings, payload);
    return true;
}

bool AnimationCpuSceneHost::hostPropertyOperation(const std::string& operation,
                                                  const std::string& target,
                                                  const geojson::Value& parameters,
                                                  std::string* error) {
    if (operation != "set") return fail(error, "unknown property operation: " + operation);
    if (target.empty()) return fail(error, "SetProperty target is empty");
    geojson::Value* properties = ensureChildObject(document_, "properties");
    const auto* value = animationJsonMember(parameters, "value");
    if (!value) value = animationJsonMember(parameters, "parameters");
    if (!value) return fail(error, "SetProperty requires value/parameters");
    animationJsonSetMember(*properties, target, *value);
    return true;
}

bool AnimationCpuSceneHost::hostApplySimulation(const geojson::Value& simulationState,
                                                const AnimationSimulationConfig& config,
                                                std::string* error) {
    (void)config;
    if (!simulationState.isObject())
        return fail(error, "simulation state must be an object");
    animationJsonSetMember(document_, "simulation", simulationState);
    return true;
}

bool AnimationCpuSceneHost::hostReadBrush(const std::string& brushId,
                                          geojson::Value& entryOut) const {
    return readBrushEntry(brushId, entryOut);
}

uint64_t AnimationCpuSceneHost::hostLogicalStateHash() const {
    return fnv(1469598103934665603ull, animationJsonString(document_));
}

bool AnimationCpuSceneHost::equals(const AnimationCpuSceneHost& other) const {
    return animationJsonEqual(document_, other.document_);
}

bool AnimationCpuSceneHost::hasBrush(const std::string& brushId) const {
    const auto* brushes = animationJsonMember(document_, "brushes");
    return brushes && brushes->isObject() &&
           animationJsonMember(*brushes, brushId.c_str()) != nullptr;
}

bool AnimationCpuSceneHost::hasLayer(const std::string& layerId) const {
    const auto* layers = animationJsonMember(document_, "layers");
    return layers && layers->isObject() && animationJsonMember(*layers, layerId.c_str()) != nullptr;
}

bool AnimationCpuSceneHost::hasObject(const std::string& objectId) const {
    const auto* objects = animationJsonMember(document_, "objects");
    return objects && objects->isObject() &&
           animationJsonMember(*objects, objectId.c_str()) != nullptr;
}

bool AnimationCpuSceneHost::readBrushEntry(const std::string& brushId,
                                           geojson::Value& out) const {
    const auto* brushes = animationJsonMember(document_, "brushes");
    if (!brushes || !brushes->isObject()) return false;
    const auto* entry = animationJsonMember(*brushes, brushId.c_str());
    if (!entry || !entry->isObject()) return false;
    out = *entry;
    return true;
}

size_t AnimationCpuSceneHost::brushApplicationCount() const {
    const auto* apps = animationJsonMember(document_, "brushApplications");
    return (apps && apps->isArray()) ? apps->array.size() : 0;
}

const geojson::Value* AnimationCpuSceneHost::brushApplication(size_t index) const {
    const auto* apps = animationJsonMember(document_, "brushApplications");
    if (!apps || !apps->isArray() || index >= apps->array.size()) return nullptr;
    return &apps->array[index];
}

std::string AnimationCpuSceneHost::serializeState() const {
    return animationJsonString(document_);
}
