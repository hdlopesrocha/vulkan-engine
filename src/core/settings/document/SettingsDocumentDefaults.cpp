#include "src/core/settings/document/SettingsDocumentDefaults.hpp"

#include "src/world/scenes/document/SceneJson.hpp"

namespace {
geojson::Value jstr(const std::string& s) {
    geojson::Value v;
    v.type = geojson::Value::Type::String;
    v.string = s;
    return v;
}
} // namespace

SettingsDocumentDefaults::SettingsDocumentDefaults() {
    extraFields.type = geojson::Value::Type::Object;
}

const std::string& SettingsDocumentDefaults::document(
    SettingsDocumentKind kind) const {
    switch (kind) {
        case SettingsDocumentKind::Weather: return weatherProfile;
        case SettingsDocumentKind::Scene: return scene;
        case SettingsDocumentKind::Animation: return animation;
        case SettingsDocumentKind::Model: return model;
        default: return weatherProfile;
    }
}

std::string& SettingsDocumentDefaults::document(SettingsDocumentKind kind) {
    switch (kind) {
        case SettingsDocumentKind::Weather: return weatherProfile;
        case SettingsDocumentKind::Scene: return scene;
        case SettingsDocumentKind::Animation: return animation;
        case SettingsDocumentKind::Model: return model;
        default: return weatherProfile;
    }
}

bool SettingsDocumentDefaults::validate(std::string* error) const {
    auto check = [&](const char* name, const std::string& value) {
        if (value.empty()) {
            if (error) *error = std::string("settings defaults.") + name + " is empty";
            return false;
        }
        return true;
    };
    if (!check("weatherProfile", weatherProfile) || !check("scene", scene) ||
        !check("animation", animation) || !check("model", model)) return false;
    return true;
}

geojson::Value SettingsDocumentDefaults::toJson() const {
    geojson::Value out;
    out.type = geojson::Value::Type::Object;
    sceneJsonSetMember(out, "weatherProfile", jstr(weatherProfile));
    sceneJsonSetMember(out, "scene", jstr(scene));
    sceneJsonSetMember(out, "animation", jstr(animation));
    sceneJsonSetMember(out, "model", jstr(model));
    if (extraFields.isObject()) {
        static const char* known[] = {"weatherProfile", "scene", "animation", "model"};
        for (const auto& [key, value] : extraFields.object) {
            bool skip = false;
            for (const char* k : known) if (key == k) { skip = true; break; }
            if (!skip) sceneJsonSetMember(out, key, value);
        }
    }
    return out;
}

bool SettingsDocumentDefaults::fromJson(const geojson::Value& node,
                                        SettingsDocumentDefaults& out,
                                        std::string* error) {
    if (!node.isObject()) {
        if (error) *error = "settings defaults must be a JSON object";
        return false;
    }
    SettingsDocumentDefaults loaded;
    if (sceneJsonMember(node, "weatherProfile")) {
        if (!sceneJsonReadString(node, "weatherProfile", loaded.weatherProfile)) {
            if (error) *error = "settings defaults.weatherProfile must be a string";
            return false;
        }
    }
    if (sceneJsonMember(node, "scene")) {
        if (!sceneJsonReadString(node, "scene", loaded.scene)) {
            if (error) *error = "settings defaults.scene must be a string";
            return false;
        }
    }
    if (sceneJsonMember(node, "animation")) {
        if (!sceneJsonReadString(node, "animation", loaded.animation)) {
            if (error) *error = "settings defaults.animation must be a string";
            return false;
        }
    }
    if (sceneJsonMember(node, "model")) {
        if (!sceneJsonReadString(node, "model", loaded.model)) {
            if (error) *error = "settings defaults.model must be a string";
            return false;
        }
    }
    geojson::Value extras;
    extras.type = geojson::Value::Type::Object;
    static const char* known[] = {"weatherProfile", "scene", "animation", "model"};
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
