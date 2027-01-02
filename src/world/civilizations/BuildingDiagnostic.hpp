#pragma once

#include <string>

#include "src/core/io/GeoJsonValue.hpp"

// Structured generation diagnostic carrying a stable code, requested/actual
// subject and severity without relying on free-form log parsing.
struct BuildingDiagnostic {
    std::string code;
    std::string message;
    std::string subject;
    bool error = false;

    geojson::Value toJson() const;
};
