#include "src/core/settings/document/SettingsDocumentPaths.hpp"

#include "src/core/io/DocumentJson.hpp"

namespace {
geojson::Value jstr(const std::string& s) {
    geojson::Value v;
    v.type = geojson::Value::Type::String;
    v.string = s;
    return v;
}
} // namespace

SettingsDocumentPaths::SettingsDocumentPaths() {
    extraFields.type = geojson::Value::Type::Object;
}

const std::string& SettingsDocumentPaths::directory(
    SettingsDocumentKind kind) const {
    switch (kind) {
        case SettingsDocumentKind::Weather: return weather;
        case SettingsDocumentKind::Scene: return scenes;
        case SettingsDocumentKind::Animation: return animations;
        case SettingsDocumentKind::Model: return models;
        default: return weather;
    }
}

std::string& SettingsDocumentPaths::directory(SettingsDocumentKind kind) {
    switch (kind) {
        case SettingsDocumentKind::Weather: return weather;
        case SettingsDocumentKind::Scene: return scenes;
        case SettingsDocumentKind::Animation: return animations;
        case SettingsDocumentKind::Model: return models;
        default: return weather;
    }
}

bool SettingsDocumentPaths::validate(std::string* error) const {
    auto check = [&](const char* name, const std::string& value) {
        if (value.empty()) {
            if (error) *error = std::string("settings directories.") + name + " is empty";
            return false;
        }
        if (value.find('\0') != std::string::npos) {
            if (error) *error = std::string("settings directories.") + name + " contains NUL";
            return false;
        }
        return true;
    };
    if (!check("weather", weather) || !check("scenes", scenes) ||
        !check("animations", animations) || !check("models", models)) return false;
    if (animationOutput.empty()) {
        if (error) *error = "settings directories.animationOutput is empty";
        return false;
    }
    return true;
}

geojson::Value SettingsDocumentPaths::toJson() const {
    geojson::Value out;
    out.type = geojson::Value::Type::Object;
    documentJsonSetMember(out, "weather", jstr(weather));
    documentJsonSetMember(out, "scenes", jstr(scenes));
    documentJsonSetMember(out, "animations", jstr(animations));
    documentJsonSetMember(out, "models", jstr(models));
    documentJsonSetMember(out, "animationOutput", jstr(animationOutput));
    if (extraFields.isObject()) {
        static const char* known[] = {"weather", "scenes", "animations", "models", "animationOutput"};
        for (const auto& [key, value] : extraFields.object) {
            bool skip = false;
            for (const char* k : known) if (key == k) { skip = true; break; }
            if (!skip) documentJsonSetMember(out, key, value);
        }
    }
    return out;
}

bool SettingsDocumentPaths::fromJson(const geojson::Value& node,
                                     SettingsDocumentPaths& out,
                                     std::string* error) {
    if (!node.isObject()) {
        if (error) *error = "settings directories must be a JSON object";
        return false;
    }
    SettingsDocumentPaths loaded;
    if (const geojson::Value* v = documentJsonMember(node, "weather")) {
        if (!documentJsonReadString(node, "weather", loaded.weather)) {
            if (error) *error = "settings directories.weather must be a string";
            return false;
        }
        (void)v;
    }
    if (documentJsonMember(node, "scenes")) {
        if (!documentJsonReadString(node, "scenes", loaded.scenes)) {
            if (error) *error = "settings directories.scenes must be a string";
            return false;
        }
    } else if (documentJsonMember(node, "scene")) {
        if (!documentJsonReadString(node, "scene", loaded.scenes)) {
            if (error) *error = "settings directories.scene must be a string";
            return false;
        }
    }
    if (documentJsonMember(node, "animations")) {
        if (!documentJsonReadString(node, "animations", loaded.animations)) {
            if (error) *error = "settings directories.animations must be a string";
            return false;
        }
    } else if (documentJsonMember(node, "animation")) {
        if (!documentJsonReadString(node, "animation", loaded.animations)) {
            if (error) *error = "settings directories.animation must be a string";
            return false;
        }
    }
    if (documentJsonMember(node, "models")) {
        if (!documentJsonReadString(node, "models", loaded.models)) {
            if (error) *error = "settings directories.models must be a string";
            return false;
        }
    }
    if (documentJsonMember(node, "animationOutput")) {
        if (!documentJsonReadString(node, "animationOutput", loaded.animationOutput)) {
            if (error) *error = "settings directories.animationOutput must be a string";
            return false;
        }
    }
    geojson::Value extras;
    extras.type = geojson::Value::Type::Object;
    static const char* known[] = {"weather", "scenes", "animations", "models", "animationOutput", "scene", "animation"};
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
