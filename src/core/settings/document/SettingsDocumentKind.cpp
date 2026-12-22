#include "src/core/settings/document/SettingsDocumentKind.hpp"

const char* settingsDocumentKindKey(SettingsDocumentKind kind) {
    switch (kind) {
        case SettingsDocumentKind::Weather: return "weather";
        case SettingsDocumentKind::Scene: return "scene";
        case SettingsDocumentKind::Animation: return "animation";
        case SettingsDocumentKind::Model: return "model";
        default: return "unknown";
    }
}

const char* settingsDocumentKindExtension(SettingsDocumentKind kind) {
    switch (kind) {
        case SettingsDocumentKind::Weather: return ".vkweather";
        case SettingsDocumentKind::Scene: return ".vkscene";
        case SettingsDocumentKind::Animation: return ".vkanim";
        case SettingsDocumentKind::Model: return ".vkmodel";
        default: return "";
    }
}

const char* settingsDocumentKindDefaultDirectory(SettingsDocumentKind kind) {
    switch (kind) {
        case SettingsDocumentKind::Weather: return "assets/weather";
        case SettingsDocumentKind::Scene: return "assets/scenes";
        case SettingsDocumentKind::Animation: return "assets/animations";
        case SettingsDocumentKind::Model: return "assets/models";
        default: return "assets";
    }
}

bool settingsDocumentKindFromKey(const std::string& key,
                                 SettingsDocumentKind& out) {
    if (key == "weather") { out = SettingsDocumentKind::Weather; return true; }
    if (key == "scene" || key == "scenes") { out = SettingsDocumentKind::Scene; return true; }
    if (key == "animation" || key == "animations") { out = SettingsDocumentKind::Animation; return true; }
    if (key == "model" || key == "models") { out = SettingsDocumentKind::Model; return true; }
    return false;
}
