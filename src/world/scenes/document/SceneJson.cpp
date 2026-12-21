#include "src/world/scenes/document/SceneJson.hpp"

#include <cmath>
#include <utility>

#include "src/core/io/JsonWriter.hpp"

void sceneJsonWrite(JsonWriter& w, const geojson::Value& value) {
    switch (value.type) {
        case geojson::Value::Type::Null:
            w.nullValue();
            break;
        case geojson::Value::Type::Bool:
            w.boolean(value.boolean);
            break;
        case geojson::Value::Type::Number:
            w.number(value.number);
            break;
        case geojson::Value::Type::String:
            w.string(value.string);
            break;
        case geojson::Value::Type::Array:
            w.beginArray();
            for (const geojson::Value& item : value.array) sceneJsonWrite(w, item);
            w.endArray();
            break;
        case geojson::Value::Type::Object:
            w.beginObject();
            for (const auto& [key, item] : value.object) {
                w.key(key);
                sceneJsonWrite(w, item);
            }
            w.endObject();
            break;
    }
}

std::string sceneJsonString(const geojson::Value& value) {
    JsonWriter w;
    sceneJsonWrite(w, value);
    return w.str();
}

const geojson::Value* sceneJsonMember(const geojson::Value& object,
                                      const char* key) {
    if (!object.isObject() || !key) return nullptr;
    for (const auto& [name, value] : object.object) {
        if (name == key) return &value;
    }
    return nullptr;
}

geojson::Value* sceneJsonMutableMember(geojson::Value& object, const char* key) {
    if (!object.isObject() || !key) return nullptr;
    for (auto& [name, value] : object.object) {
        if (name == key) return &value;
    }
    return nullptr;
}

void sceneJsonSetMember(geojson::Value& object, const std::string& key,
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

geojson::Value sceneJsonVec3(const glm::vec3& value) {
    geojson::Value out;
    out.type = geojson::Value::Type::Array;
    for (int i = 0; i < 3; ++i) {
        geojson::Value component;
        component.type = geojson::Value::Type::Number;
        component.number = static_cast<double>(value[i]);
        out.array.push_back(std::move(component));
    }
    return out;
}

geojson::Value sceneJsonVec4(const glm::vec4& value) {
    geojson::Value out;
    out.type = geojson::Value::Type::Array;
    for (int i = 0; i < 4; ++i) {
        geojson::Value component;
        component.type = geojson::Value::Type::Number;
        component.number = static_cast<double>(value[i]);
        out.array.push_back(std::move(component));
    }
    return out;
}

bool sceneJsonReadNumber(const geojson::Value& object, const char* key,
                         double& out) {
    const geojson::Value* value = sceneJsonMember(object, key);
    if (!value || !sceneJsonIsFiniteNumber(*value)) return false;
    out = value->number;
    return true;
}

bool sceneJsonReadString(const geojson::Value& object, const char* key,
                         std::string& out) {
    const geojson::Value* value = sceneJsonMember(object, key);
    if (!value || value->type != geojson::Value::Type::String) return false;
    out = value->string;
    return true;
}

bool sceneJsonReadBool(const geojson::Value& object, const char* key, bool& out) {
    const geojson::Value* value = sceneJsonMember(object, key);
    if (!value || value->type != geojson::Value::Type::Bool) return false;
    out = value->boolean;
    return true;
}

bool sceneJsonReadVec3(const geojson::Value* node, glm::vec3& out) {
    if (!node || !node->isArray() || node->array.size() < 3) return false;
    glm::vec3 result{0.0f};
    for (size_t i = 0; i < 3; ++i) {
        if (!sceneJsonIsFiniteNumber(node->array[i])) return false;
        result[static_cast<glm::length_t>(i)] =
            static_cast<float>(node->array[i].number);
    }
    out = result;
    return true;
}

bool sceneJsonEqual(const geojson::Value& a, const geojson::Value& b) {
    if (a.type != b.type) return false;
    switch (a.type) {
        case geojson::Value::Type::Null:
            return true;
        case geojson::Value::Type::Bool:
            return a.boolean == b.boolean;
        case geojson::Value::Type::Number:
            return a.number == b.number;
        case geojson::Value::Type::String:
            return a.string == b.string;
        case geojson::Value::Type::Array:
            if (a.array.size() != b.array.size()) return false;
            for (size_t i = 0; i < a.array.size(); ++i) {
                if (!sceneJsonEqual(a.array[i], b.array[i])) return false;
            }
            return true;
        case geojson::Value::Type::Object:
            if (a.object.size() != b.object.size()) return false;
            for (const auto& [key, value] : a.object) {
                const geojson::Value* other = sceneJsonMember(b, key.c_str());
                if (!other || !sceneJsonEqual(value, *other)) return false;
            }
            return true;
    }
    return false;
}

geojson::Value sceneJsonParseOrNull(const std::string& text) {
    geojson::Value value;
    std::string error;
    if (!geojson::parse(text, value, error)) {
        value = geojson::Value{};
        value.type = geojson::Value::Type::Null;
    }
    return value;
}

uint64_t sceneJsonHash(const geojson::Value& value) {
    const std::string text = sceneJsonString(value);
    uint64_t hash = 1469598103934665603ull;
    for (unsigned char c : text) {
        hash ^= c;
        hash *= 1099511628211ull;
    }
    return hash;
}

bool sceneJsonIsFiniteNumber(const geojson::Value& value) {
    return value.type == geojson::Value::Type::Number &&
           std::isfinite(value.number);
}
