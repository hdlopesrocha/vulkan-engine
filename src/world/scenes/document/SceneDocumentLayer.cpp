#include "src/world/scenes/document/SceneDocumentLayer.hpp"

#include <charconv>
#include <cmath>
#include <limits>

#include "src/core/io/JsonWriter.hpp"
#include "src/core/io/DocumentJson.hpp"

bool SceneDocumentLayer::validate(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (name.empty()) return fail("dynamic layer name is empty");
    if (id < -1) return fail("dynamic layer id must be >= -1");
    if (id >= 0 && id <= 2) {
        return fail("dynamic layer id 0..2 is reserved for the default layers");
    }
    if (renderer != "solid" && renderer != "water" && renderer != "video") {
        return fail("dynamic layer renderer must be solid, water or video");
    }
    return true;
}

void SceneDocumentLayer::writeJson(JsonWriter& w) const {
    w.beginObject();
    if (id >= 0) {
        w.key("id");
        w.integer(id);
    }
    w.key("name");
    w.string(name);
    w.key("renderer");
    w.string(renderer);
    if (!role.empty()) {
        w.key("role");
        w.string(role);
    }
    w.key("enabled");
    w.boolean(enabled);
    if (global) {
        w.key("global");
        w.boolean(true);
    }
    if (extraFields.isObject()) {
        for (const auto& [key, value] : extraFields.object) {
            if (key == "id" || key == "name" || key == "renderer" ||
                key == "role" || key == "enabled" || key == "global") {
                continue;
            }
            w.key(key);
            documentJsonWrite(w, value);
        }
    }
    w.endObject();
}

bool SceneDocumentLayer::readJson(const geojson::Value& node,
                                  SceneDocumentLayer& out,
                                  std::string* error) {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (!node.isObject()) return fail("dynamic layer entry must be an object");
    SceneDocumentLayer layer;
    if (!documentJsonReadString(node, "name", layer.name)) {
        return fail("dynamic layer entry requires string name");
    }
    if (const geojson::Value* id = documentJsonMember(node, "id")) {
        if (documentJsonIsFiniteNumber(*id)) {
            if (std::floor(id->number) != id->number ||
                id->number < -1.0 ||
                id->number > static_cast<double>(std::numeric_limits<int>::max())) {
                return fail("dynamic layer id invalid");
            }
            layer.id = static_cast<int>(id->number);
        } else if (id->type == geojson::Value::Type::String) {
            const char* begin = id->string.data();
            const char* end = begin + id->string.size();
            int parsed = 0;
            const auto result = std::from_chars(begin, end, parsed);
            if (result.ec != std::errc() || result.ptr != end) {
                return fail("dynamic layer id invalid");
            }
            layer.id = parsed;
        } else {
            return fail("dynamic layer id must be an integer or string");
        }
    }
    if (const geojson::Value* renderer = documentJsonMember(node, "renderer")) {
        if (renderer->type != geojson::Value::Type::String ||
            (renderer->string != "solid" && renderer->string != "water" &&
             renderer->string != "video")) {
            return fail("dynamic layer renderer must be solid, water or video");
        }
        layer.renderer = renderer->string;
    }
    if (const geojson::Value* role = documentJsonMember(node, "role")) {
        if (role->type != geojson::Value::Type::String)
            return fail("dynamic layer role must be a string");
        layer.role = role->string;
    }
    auto readStrictBool = [&](const char* key, bool& target) {
        const geojson::Value* value = documentJsonMember(node, key);
        if (!value) return true;
        if (value->type != geojson::Value::Type::Bool) {
            return fail(std::string("dynamic layer ") + key +
                        " must be a boolean");
        }
        target = value->boolean;
        return true;
    };
    if (!readStrictBool("enabled", layer.enabled) ||
        !readStrictBool("global", layer.global)) {
        return false;
    }
    geojson::Value extra;
    extra.type = geojson::Value::Type::Object;
    for (const auto& [key, value] : node.object) {
        if (key == "id" || key == "name" || key == "renderer" ||
            key == "role" || key == "enabled" || key == "global") {
            continue;
        }
        documentJsonSetMember(extra, key, value);
    }
    layer.extraFields = std::move(extra);
    if (!layer.validate(error)) return false;
    out = std::move(layer);
    return true;
}
