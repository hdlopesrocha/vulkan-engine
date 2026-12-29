#pragma once

#include <string>
#include <vector>

#include "src/core/clothing/OutfitValidationIssue.hpp"

// Aggregated outfit validation diagnostics.
class OutfitValidationReport {
public:
    std::vector<OutfitValidationIssue> issues;

    void add(const OutfitValidationIssue& issue) { issues.push_back(issue); }
    void addError(const std::string& code, const std::string& message,
                  const std::string& garmentA = {},
                  const std::string& garmentB = {},
                  const std::string& region = {});
    void addWarning(const std::string& code, const std::string& message,
                    OutfitCompatibilityStatus status,
                    const std::string& garmentA = {},
                    const std::string& garmentB = {},
                    const std::string& region = {});
    size_t errorCount() const;
    size_t warningCount() const;
    bool hasErrors() const { return errorCount() > 0u; }
    bool valid() const { return !hasErrors(); }
    std::string summary() const;
};
