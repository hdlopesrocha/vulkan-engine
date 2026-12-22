#include "src/core/io/DocumentJson.hpp"

#include <cmath>
#include <utility>

#include "src/core/io/JsonWriter.hpp"

void documentJsonWrite(JsonWriter& w, const geojson::Value& value) {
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
            for (const geojson::Value& item : value.array) documentJsonWrite(w, item);
            w.endArray();
            break;
        case geojson::Value::Type::Object:
            w.beginObject();
            for (const auto& [key, item] : value.object) {
                w.key(key);
                documentJsonWrite(w, item);
            }
            w.endObject();
            break;
    }
}

std::string documentJsonString(const geojson::Value& value) {
    JsonWriter w;
    documentJsonWrite(w, value);
    return w.str();
}

const geojson::Value* documentJsonMember(const geojson::Value& object,
                                      const char* key) {
    if (!object.isObject() || !key) return nullptr;
    for (const auto& [name, value] : object.object) {
        if (name == key) return &value;
    }
    return nullptr;
}

geojson::Value* documentJsonMutableMember(geojson::Value& object, const char* key) {
    if (!object.isObject() || !key) return nullptr;
    for (auto& [name, value] : object.object) {
        if (name == key) return &value;
    }
    return nullptr;
}

void documentJsonSetMember(geojson::Value& object, const std::string& key,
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

geojson::Value documentJsonVec3(const glm::vec3& value) {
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

geojson::Value documentJsonVec4(const glm::vec4& value) {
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

bool documentJsonReadNumber(const geojson::Value& object, const char* key,
                         double& out) {
    const geojson::Value* value = documentJsonMember(object, key);
    if (!value || !documentJsonIsFiniteNumber(*value)) return false;
    out = value->number;
    return true;
}

bool documentJsonReadString(const geojson::Value& object, const char* key,
                         std::string& out) {
    const geojson::Value* value = documentJsonMember(object, key);
    if (!value || value->type != geojson::Value::Type::String) return false;
    out = value->string;
    return true;
}

bool documentJsonReadBool(const geojson::Value& object, const char* key, bool& out) {
    const geojson::Value* value = documentJsonMember(object, key);
    if (!value || value->type != geojson::Value::Type::Bool) return false;
    out = value->boolean;
    return true;
}

bool documentJsonReadVec3(const geojson::Value* node, glm::vec3& out) {
    if (!node || !node->isArray() || node->array.size() < 3) return false;
    glm::vec3 result{0.0f};
    for (size_t i = 0; i < 3; ++i) {
        if (!documentJsonIsFiniteNumber(node->array[i])) return false;
        result[static_cast<glm::length_t>(i)] =
            static_cast<float>(node->array[i].number);
    }
    out = result;
    return true;
}

bool documentJsonEqual(const geojson::Value& a, const geojson::Value& b) {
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
                if (!documentJsonEqual(a.array[i], b.array[i])) return false;
            }
            return true;
        case geojson::Value::Type::Object:
            if (a.object.size() != b.object.size()) return false;
            for (const auto& [key, value] : a.object) {
                const geojson::Value* other = documentJsonMember(b, key.c_str());
                if (!other || !documentJsonEqual(value, *other)) return false;
            }
            return true;
    }
    return false;
}

geojson::Value documentJsonParseOrNull(const std::string& text) {
    geojson::Value value;
    std::string error;
    if (!geojson::parse(text, value, error)) {
        value = geojson::Value{};
        value.type = geojson::Value::Type::Null;
    }
    return value;
}

uint64_t documentJsonHash(const geojson::Value& value) {
    const std::string text = documentJsonString(value);
    uint64_t hash = 1469598103934665603ull;
    for (unsigned char c : text) {
        hash ^= c;
        hash *= 1099511628211ull;
    }
    return hash;
}

bool documentJsonIsFiniteNumber(const geojson::Value& value) {
    return value.type == geojson::Value::Type::Number &&
           std::isfinite(value.number);
}
