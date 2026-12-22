#include "src/core/settings/document/SettingsDocumentMetadata.hpp"

#include "src/world/scenes/document/SceneJson.hpp"

namespace {
geojson::Value jstr(const std::string& s) {
    geojson::Value v;
    v.type = geojson::Value::Type::String;
    v.string = s;
    return v;
}
} // namespace

SettingsDocumentMetadata::SettingsDocumentMetadata() {
    extraFields.type = geojson::Value::Type::Object;
}

bool SettingsDocumentMetadata::validate(std::string* error) const {
    if (name.empty()) {
        if (error) *error = "settings metadata.name is empty";
        return false;
    }
    return true;
}

geojson::Value SettingsDocumentMetadata::toJson() const {
    geojson::Value out;
    out.type = geojson::Value::Type::Object;
    sceneJsonSetMember(out, "name", jstr(name));
    if (!description.empty()) sceneJsonSetMember(out, "description", jstr(description));
    sceneJsonSetMember(out, "engineVersion", jstr(engineVersion));
    if (!createdUtc.empty()) sceneJsonSetMember(out, "createdUtc", jstr(createdUtc));
    if (extraFields.isObject()) {
        static const char* known[] = {"name", "description", "engineVersion", "createdUtc"};
        for (const auto& [key, value] : extraFields.object) {
            bool skip = false;
            for (const char* k : known) if (key == k) { skip = true; break; }
            if (!skip) sceneJsonSetMember(out, key, value);
        }
    }
    return out;
}

bool SettingsDocumentMetadata::fromJson(const geojson::Value& node,
                                        SettingsDocumentMetadata& out,
                                        std::string* error) {
    if (!node.isObject()) {
        if (error) *error = "settings metadata must be a JSON object";
        return false;
    }
    SettingsDocumentMetadata loaded;
    sceneJsonReadString(node, "name", loaded.name);
    sceneJsonReadString(node, "description", loaded.description);
    sceneJsonReadString(node, "engineVersion", loaded.engineVersion);
    sceneJsonReadString(node, "createdUtc", loaded.createdUtc);
    geojson::Value extras;
    extras.type = geojson::Value::Type::Object;
    static const char* known[] = {"name", "description", "engineVersion", "createdUtc"};
    for (const auto& [key, value] : node.object) {
        bool skip = false;
        for (const char* k : known) if (key == k) { skip = true; break; }
        if (!skip) sceneJsonSetMember(extras, key, value);
    }
    loaded.extraFields = std::move(extras);
    std::string validationError;
    if (!loaded.validate(&validationError)) {
        if (error) *error = validationError;
        return false;
    }
    out = std::move(loaded);
    return true;
}
