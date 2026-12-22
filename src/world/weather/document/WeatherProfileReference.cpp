#include "src/world/weather/document/WeatherProfileReference.hpp"

#include <filesystem>

#include "src/core/settings/document/SettingsDocument.hpp"
#include "src/core/settings/document/SettingsDocumentKind.hpp"
#include "src/core/io/DocumentJson.hpp"

namespace {
geojson::Value jstr(const std::string& s) {
    geojson::Value out; out.type = geojson::Value::Type::String; out.string = s; return out;
}
geojson::Value jbool(bool v) {
    geojson::Value out; out.type = geojson::Value::Type::Bool; out.boolean = v; return out;
}
} // namespace

std::string defaultWeatherProfileId() {
    const SettingsDocument settings = SettingsDocument::loadActive();
    std::filesystem::path name(settings.defaults.weatherProfile);
    if (name.extension() == settingsDocumentKindExtension(
                              SettingsDocumentKind::Weather))
        return name.stem().string();
    return settings.defaults.weatherProfile;
}

std::string defaultWeatherProfilePath() {
    const SettingsDocument settings = SettingsDocument::loadActive();
    return settings.sceneRelativeWeatherPath();
}

WeatherProfileReference WeatherProfileReference::mediterraneanDefault() {
    WeatherProfileReference ref;
    ref.path = defaultWeatherProfilePath();
    ref.profileId = defaultWeatherProfileId();
    ref.enabled = true;
    ref.autoAdvance = true;
    return ref;
}

bool WeatherProfileReference::validate(std::string* error) const {
    if (!enabled) return true;
    if (path.empty()) {
        if (error) *error = "weatherProfile.path is empty";
        return false;
    }
    if (profileId.empty()) {
        if (error) *error = "weatherProfile.profileId is empty";
        return false;
    }
    return true;
}

geojson::Value WeatherProfileReference::toJson() const {
    geojson::Value out; out.type = geojson::Value::Type::Object;
    documentJsonSetMember(out, "path", jstr(path));
    documentJsonSetMember(out, "profileId", jstr(profileId));
    documentJsonSetMember(out, "enabled", jbool(enabled));
    documentJsonSetMember(out, "autoAdvance", jbool(autoAdvance));
    return out;
}

bool WeatherProfileReference::fromJson(const geojson::Value& node,
                                       WeatherProfileReference& out,
                                       std::string* error) {
    if (!node.isObject()) {
        if (error) *error = "weatherProfile must be a JSON object";
        return false;
    }
    WeatherProfileReference loaded = mediterraneanDefault();
    documentJsonReadString(node, "path", loaded.path);
    documentJsonReadString(node, "profileId", loaded.profileId);
    bool hasProfileId = documentJsonMember(node, "profileId") != nullptr;
    documentJsonReadBool(node, "enabled", loaded.enabled);
    documentJsonReadBool(node, "autoAdvance", loaded.autoAdvance);
    if (!hasProfileId && !loaded.path.empty()) {
        try {
            loaded.profileId =
                std::filesystem::path(loaded.path).stem().string();
        } catch (...) {
            // Non-fatal: path is still usable; validation keeps profileId.
        }
    }
    std::string validationError;
    if (!loaded.validate(&validationError)) {
        if (error) *error = validationError;
        return false;
    }
    out = loaded;
    return true;
}
