#pragma once

#include <string>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/core/settings/document/SettingsDocumentKind.hpp"

// Filesystem directories used by the application for each document type.
// Paths may be relative (resolved against CWD/repository/staged candidates) or
// absolute; each directory can point at any filesystem location.
struct SettingsDocumentPaths {
    std::string weather = "assets/weather";
    std::string scenes = "assets/scenes";
    std::string animations = "assets/animations";
    std::string models = "assets/models";
    std::string animationOutput = "output/animations";
    geojson::Value extraFields;

    SettingsDocumentPaths();
    const std::string& directory(SettingsDocumentKind kind) const;
    std::string& directory(SettingsDocumentKind kind);
    bool validate(std::string* error = nullptr) const;
    geojson::Value toJson() const;
    static bool fromJson(const geojson::Value& node,
                         SettingsDocumentPaths& out,
                         std::string* error = nullptr);
};
