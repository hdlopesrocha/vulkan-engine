#pragma once

#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"

namespace planjson {

inline geojson::Value makeObject() { geojson::Value v; v.type = geojson::Value::Type::Object; return v; }
inline geojson::Value makeArray() { geojson::Value v; v.type = geojson::Value::Type::Array; return v; }
inline void setMember(geojson::Value& o, const std::string& k, geojson::Value v) {
    for (auto& e : o.object) if (e.first == k) { e.second = std::move(v); return; }
    o.object.emplace_back(k, std::move(v));
}
inline void setString(geojson::Value& o, const std::string& k, const std::string& v) { geojson::Value x; x.type = geojson::Value::Type::String; x.string = v; setMember(o, k, std::move(x)); }
inline void setNumber(geojson::Value& o, const std::string& k, double v) { geojson::Value x; x.type = geojson::Value::Type::Number; x.number = v; setMember(o, k, std::move(x)); }
inline void setInt(geojson::Value& o, const std::string& k, int v) { setNumber(o, k, v); }
inline void setBool(geojson::Value& o, const std::string& k, bool v) { geojson::Value x; x.type = geojson::Value::Type::Bool; x.boolean = v; setMember(o, k, std::move(x)); }
inline void setVec3(geojson::Value& o, const std::string& k, const glm::vec3& v) {
    geojson::Value a = makeArray();
    for (int i = 0; i < 3; ++i) { geojson::Value n; n.type = geojson::Value::Type::Number; n.number = v[i]; a.array.push_back(n); }
    setMember(o, k, std::move(a));
}
inline void setStringArray(geojson::Value& o, const std::string& k, const std::vector<std::string>& vs) {
    geojson::Value a = makeArray();
    for (const auto& s : vs) { geojson::Value x; x.type = geojson::Value::Type::String; x.string = s; a.array.push_back(std::move(x)); }
    setMember(o, k, std::move(a));
}
inline bool readString(const geojson::Value& o, const char* k, std::string& out) {
    if (!o.isObject()) return false;
    const geojson::Value* v = o.find(k);
    if (!v || !v->asString()) return false;
    out = *v->asString(); return true;
}
inline bool readBool(const geojson::Value& o, const char* k, bool& out) {
    if (!o.isObject()) return false;
    const geojson::Value* v = o.find(k);
    if (!v || v->type != geojson::Value::Type::Bool) return false;
    out = v->boolean; return true;
}
inline bool readNumber(const geojson::Value& o, const char* k, double& out) {
    if (!o.isObject()) return false;
    const geojson::Value* v = o.find(k);
    if (!v || v->type != geojson::Value::Type::Number) return false;
    out = v->number; return true;
}
inline bool readFloat(const geojson::Value& o, const char* k, float& out) {
    double v = 0.0; if (!readNumber(o, k, v)) return false; out = static_cast<float>(v); return true;
}
inline bool readInt(const geojson::Value& o, const char* k, int& out) {
    double v = 0.0; if (!readNumber(o, k, v)) return false; out = static_cast<int>(v); return true;
}
inline bool readVec3(const geojson::Value& o, const char* k, glm::vec3& out) {
    if (!o.isObject()) return false;
    const geojson::Value* v = o.find(k);
    if (!v || !v->isArray() || v->array.size() != 3) return false;
    for (int i = 0; i < 3; ++i) {
        if (v->array[i].type != geojson::Value::Type::Number) return false;
        out[i] = static_cast<float>(v->array[i].number);
    }
    return true;
}
inline void readStringArray(const geojson::Value& o, const char* k, std::vector<std::string>& out) {
    if (!o.isObject()) return;
    const geojson::Value* v = o.find(k);
    if (!v || !v->isArray()) return;
    out.clear();
    for (const auto& item : v->array) if (const auto* s = item.asString()) out.push_back(*s);
}

}  // namespace planjson
