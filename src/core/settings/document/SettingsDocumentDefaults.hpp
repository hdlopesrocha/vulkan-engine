#pragma once

#include <string>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/core/settings/document/SettingsDocumentKind.hpp"

// Default document references for each type. Values are either bare IDs/stems
// resolved inside the configured directory (for example "mediterranean") or
// explicit relative/absolute paths.
struct SettingsDocumentDefaults {
    std::string weatherProfile = "mediterranean";
    std::string scene = "main";
    std::string animation = "football_stadium_spring_flyby";
    std::string model = "cristo-rei";
    geojson::Value extraFields;

    SettingsDocumentDefaults();
    const std::string& document(SettingsDocumentKind kind) const;
    std::string& document(SettingsDocumentKind kind);
    bool validate(std::string* error = nullptr) const;
    geojson::Value toJson() const;
    static bool fromJson(const geojson::Value& node,
                         SettingsDocumentDefaults& out,
                         std::string* error = nullptr);
};
