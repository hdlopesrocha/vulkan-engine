#pragma once

#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/civilizations/ArchitecturalValidationIssue.hpp"

struct ArchitecturalValidationReport {
    std::vector<ArchitecturalValidationIssue> issues;

    bool valid() const;
    int errorCount() const;
    int warningCount() const;
    void addError(const std::string& code, const std::string& message,
                  const std::string& subject = {});
    void addWarning(const std::string& code, const std::string& message,
                    const std::string& subject = {});
    void addInfo(const std::string& code, const std::string& message,
                 const std::string& subject = {});
    void append(const ArchitecturalValidationReport& other);
    geojson::Value toJson() const;
};
