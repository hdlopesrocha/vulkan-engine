#pragma once

#include <string>

#include "src/core/io/GeoJsonValue.hpp"

// Descriptive metadata for one `.vksettings` application settings document.
struct SettingsDocumentMetadata {
    std::string name = "Vulkan Engine Settings";
    std::string description;
    std::string engineVersion = "0.1.0";
    std::string createdUtc;
    geojson::Value extraFields;

    SettingsDocumentMetadata();
    bool validate(std::string* error = nullptr) const;
    geojson::Value toJson() const;
    static bool fromJson(const geojson::Value& node,
                         SettingsDocumentMetadata& out,
                         std::string* error = nullptr);
};
