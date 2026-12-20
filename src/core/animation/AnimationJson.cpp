#include "src/core/animation/AnimationJson.hpp"

#include <cmath>
#include <utility>

#include "src/core/io/JsonWriter.hpp"
#include "src/core/io/GeoJsonValue.hpp"

void animationWriteJson(JsonWriter& w, const geojson::Value& value) {
    switch (value.type) {
        case geojson::Value::Type::Null: w.nullValue(); break;
        case geojson::Value::Type::Bool: w.boolean(value.boolean); break;
        case geojson::Value::Type::Number: w.number(value.number); break;
        case geojson::Value::Type::String: w.string(value.string); break;
        case geojson::Value::Type::Array:
            w.beginArray();
            for (const geojson::Value& item : value.array) animationWriteJson(w, item);
            w.endArray();
            break;
        case geojson::Value::Type::Object:
            w.beginObject();
            for (const auto& [key, item] : value.object) {
                w.key(key);
                animationWriteJson(w, item);
            }
            w.endObject();
            break;
    }
}

std::string animationJsonString(const geojson::Value& value) {
    JsonWriter w;
    animationWriteJson(w, value);
    return w.str();
}

const geojson::Value* animationJsonMember(const geojson::Value& object,
                                          const char* key) {
    if (!object.isObject() || !key) return nullptr;
    for (const auto& [name, value] : object.object)
        if (name == key) return &value;
    return nullptr;
}

bool animationJsonIsFiniteNumber(const geojson::Value& value) {
    return value.type == geojson::Value::Type::Number && std::isfinite(value.number);
}

geojson::Value* animationJsonMutableMember(geojson::Value& object,
                                           const char* key) {
    if (!object.isObject() || !key) return nullptr;
    for (auto& [name, value] : object.object)
        if (name == key) return &value;
    return nullptr;
}

void animationJsonSetMember(geojson::Value& object, const std::string& key,
                            geojson::Value value) {
    if (!object.isObject()) {
        object = geojson::Value{};
        object.type = geojson::Value::Type::Object;
    }
    for (auto& [name, existing] : object.object) {
        if (name == key) {
            existing = std::move(value);
            return;
        }
    }
    object.object.emplace_back(key, std::move(value));
}

geojson::Value animationJsonVec3(const glm::vec3& value) {
    geojson::Value out;
    out.type = geojson::Value::Type::Array;
    for (int i = 0; i < 3; ++i) {
        geojson::Value n;
        n.type = geojson::Value::Type::Number;
        n.number = static_cast<double>(value[i]);
        out.array.push_back(std::move(n));
    }
    return out;
}

bool animationJsonReadNumber(const geojson::Value& object, const char* key,
                             double& out) {
    const geojson::Value* v = animationJsonMember(object, key);
    if (!v || !animationJsonIsFiniteNumber(*v)) return false;
    out = v->number;
    return true;
}

bool animationJsonReadString(const geojson::Value& object, const char* key,
                             std::string& out) {
    const geojson::Value* v = animationJsonMember(object, key);
    if (!v || v->type != geojson::Value::Type::String) return false;
    out = v->string;
    return true;
}

bool animationJsonReadBool(const geojson::Value& object, const char* key,
                           bool& out) {
    const geojson::Value* v = animationJsonMember(object, key);
    if (!v || v->type != geojson::Value::Type::Bool) return false;
    out = v->boolean;
    return true;
}

bool animationJsonEqual(const geojson::Value& a, const geojson::Value& b) {
    if (a.type != b.type) return false;
    switch (a.type) {
        case geojson::Value::Type::Null: return true;
        case geojson::Value::Type::Bool: return a.boolean == b.boolean;
        case geojson::Value::Type::Number: return a.number == b.number;
        case geojson::Value::Type::String: return a.string == b.string;
        case geojson::Value::Type::Array: {
            if (a.array.size() != b.array.size()) return false;
            for (size_t i = 0; i < a.array.size(); ++i)
                if (!animationJsonEqual(a.array[i], b.array[i])) return false;
            return true;
        }
        case geojson::Value::Type::Object: {
            if (a.object.size() != b.object.size()) return false;
            for (const auto& [key, value] : a.object) {
                const geojson::Value* other = animationJsonMember(b, key.c_str());
                if (!other || !animationJsonEqual(value, *other)) return false;
            }
            return true;
        }
    }
    return false;
}

geojson::Value animationJsonParseOrNull(const std::string& text) {
    geojson::Value value;
    std::string error;
    if (!geojson::parse(text, value, error)) {
        value = geojson::Value{};
        value.type = geojson::Value::Type::Null;
    }
    return value;
}

uint64_t animationJsonHash(const geojson::Value& value) {
    const std::string text = animationJsonString(value);
    uint64_t h = 1469598103934665603ull;
    for (unsigned char c : text) { h ^= c; h *= 1099511628211ull; }
    return h;
}
