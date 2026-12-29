#pragma once

#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"

// Internal JSON helpers shared by the historical database codecs. Not a
// public API; all public types own their serialization methods.
namespace historyjson {

inline geojson::Value makeObject() {
    geojson::Value v;
    v.type = geojson::Value::Type::Object;
    return v;
}

inline geojson::Value makeArray() {
    geojson::Value v;
    v.type = geojson::Value::Type::Array;
    return v;
}

inline void setMember(geojson::Value& object, const std::string& key,
                      geojson::Value value) {
    for (auto& entry : object.object) {
        if (entry.first == key) {
            entry.second = std::move(value);
            return;
        }
    }
    object.object.emplace_back(key, std::move(value));
}

inline void setString(geojson::Value& object, const std::string& key,
                      const std::string& value) {
    geojson::Value v;
    v.type = geojson::Value::Type::String;
    v.string = value;
    setMember(object, key, std::move(v));
}

inline void setNumber(geojson::Value& object, const std::string& key,
                      double value) {
    geojson::Value v;
    v.type = geojson::Value::Type::Number;
    v.number = value;
    setMember(object, key, std::move(v));
}

inline void setBool(geojson::Value& object, const std::string& key,
                    bool value) {
    geojson::Value v;
    v.type = geojson::Value::Type::Bool;
    v.boolean = value;
    setMember(object, key, std::move(v));
}

inline void setStringArray(geojson::Value& object, const std::string& key,
                           const std::vector<std::string>& values) {
    geojson::Value arr = makeArray();
    for (const std::string& s : values) {
        geojson::Value v;
        v.type = geojson::Value::Type::String;
        v.string = s;
        arr.array.push_back(std::move(v));
    }
    setMember(object, key, std::move(arr));
}

inline bool readString(const geojson::Value& object, const char* key,
                       std::string& out) {
    if (!object.isObject()) return false;
    const geojson::Value* v = object.find(key);
    if (!v || !v->asString()) return false;
    out = *v->asString();
    return true;
}

inline bool readBool(const geojson::Value& object, const char* key,
                     bool& out) {
    if (!object.isObject()) return false;
    const geojson::Value* v = object.find(key);
    if (!v || v->type != geojson::Value::Type::Bool) return false;
    out = v->boolean;
    return true;
}

inline bool readNumber(const geojson::Value& object, const char* key,
                       double& out) {
    if (!object.isObject()) return false;
    const geojson::Value* v = object.find(key);
    if (!v || v->type != geojson::Value::Type::Number) return false;
    out = v->number;
    return true;
}

inline bool readInt(const geojson::Value& object, const char* key, int& out) {
    double value = 0.0;
    if (!readNumber(object, key, value)) return false;
    const long long truncated = static_cast<long long>(value);
    if (static_cast<double>(truncated) != value) return false;
    out = static_cast<int>(value);
    return true;
}

inline bool readFloat(const geojson::Value& object, const char* key,
                      float& out) {
    double value = 0.0;
    if (!readNumber(object, key, value)) return false;
    out = static_cast<float>(value);
    return true;
}

inline void readStringArray(const geojson::Value& object, const char* key,
                            std::vector<std::string>& out) {
    if (!object.isObject()) return;
    const geojson::Value* v = object.find(key);
    if (!v || !v->isArray()) return;
    out.clear();
    for (const geojson::Value& item : v->array) {
        if (const std::string* s = item.asString()) out.push_back(*s);
    }
}

}  // namespace historyjson
