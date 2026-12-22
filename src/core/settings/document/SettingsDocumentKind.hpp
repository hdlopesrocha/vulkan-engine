#pragma once

#include <string>

// Document families addressed by `.vksettings` path configuration. Every
// consumer asks this module for the configured directory/extension rather than
// hardcoding a path or filename literal.
enum class SettingsDocumentKind {
    Weather = 0,
    Scene,
    Animation,
    Model,
    Count
};

constexpr int kSettingsDocumentKindCount =
    static_cast<int>(SettingsDocumentKind::Count);

const char* settingsDocumentKindKey(SettingsDocumentKind kind);
const char* settingsDocumentKindExtension(SettingsDocumentKind kind);
const char* settingsDocumentKindDefaultDirectory(SettingsDocumentKind kind);
bool settingsDocumentKindFromKey(const std::string& key,
                                 SettingsDocumentKind& out);
