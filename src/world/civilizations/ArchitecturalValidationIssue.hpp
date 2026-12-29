#pragma once

#include <string>

#include "src/core/io/GeoJsonValue.hpp"

struct ArchitecturalValidationIssue {
    enum class Severity { Info, Warning, Error };
    Severity severity = Severity::Error;
    std::string code;
    std::string message;
    std::string subject;

    geojson::Value toJson() const;
};
