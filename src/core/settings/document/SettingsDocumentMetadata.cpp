#include "src/core/settings/document/SettingsDocumentMetadata.hpp"

#include "src/core/io/DocumentJson.hpp"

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
    documentJsonSetMember(out, "name", jstr(name));
    if (!description.empty()) documentJsonSetMember(out, "description", jstr(description));
    documentJsonSetMember(out, "engineVersion", jstr(engineVersion));
    if (!createdUtc.empty()) documentJsonSetMember(out, "createdUtc", jstr(createdUtc));
    if (extraFields.isObject()) {
        static const char* known[] = {"name", "description", "engineVersion", "createdUtc"};
        for (const auto& [key, value] : extraFields.object) {
            bool skip = false;
            for (const char* k : known) if (key == k) { skip = true; break; }
            if (!skip) documentJsonSetMember(out, key, value);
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
    documentJsonReadString(node, "name", loaded.name);
    documentJsonReadString(node, "description", loaded.description);
    documentJsonReadString(node, "engineVersion", loaded.engineVersion);
    documentJsonReadString(node, "createdUtc", loaded.createdUtc);
    geojson::Value extras;
    extras.type = geojson::Value::Type::Object;
    static const char* known[] = {"name", "description", "engineVersion", "createdUtc"};
    for (const auto& [key, value] : node.object) {
        bool skip = false;
        for (const char* k : known) if (key == k) { skip = true; break; }
        if (!skip) documentJsonSetMember(extras, key, value);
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
