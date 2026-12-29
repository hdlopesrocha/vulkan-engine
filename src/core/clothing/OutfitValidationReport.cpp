#include "src/core/clothing/OutfitValidationReport.hpp"

#include <sstream>

void OutfitValidationReport::addError(const std::string& code,
                                      const std::string& message,
                                      const std::string& garmentA,
                                      const std::string& garmentB,
                                      const std::string& region) {
    OutfitValidationIssue issue;
    issue.error = true;
    issue.status = OutfitCompatibilityStatus::Incompatible;
    issue.code = code;
    issue.message = message;
    issue.garmentA = garmentA;
    issue.garmentB = garmentB;
    issue.region = region;
    issues.push_back(std::move(issue));
}

void OutfitValidationReport::addWarning(const std::string& code,
                                        const std::string& message,
                                        OutfitCompatibilityStatus status,
                                        const std::string& garmentA,
                                        const std::string& garmentB,
                                        const std::string& region) {
    OutfitValidationIssue issue;
    issue.error = false;
    issue.status = status;
    issue.code = code;
    issue.message = message;
    issue.garmentA = garmentA;
    issue.garmentB = garmentB;
    issue.region = region;
    issues.push_back(std::move(issue));
}

size_t OutfitValidationReport::errorCount() const {
    size_t count = 0;
    for (const OutfitValidationIssue& issue : issues)
        if (issue.error) ++count;
    return count;
}

size_t OutfitValidationReport::warningCount() const {
    size_t count = 0;
    for (const OutfitValidationIssue& issue : issues)
        if (!issue.error) ++count;
    return count;
}

std::string OutfitValidationReport::summary() const {
    std::ostringstream out;
    out << errorCount() << " error(s), " << warningCount() << " warning(s)";
    for (const OutfitValidationIssue& issue : issues) {
        out << "\n[" << (issue.error ? "error" : "warning") << "] "
            << issue.code << ": " << issue.message;
        if (!issue.garmentA.empty()) out << " (" << issue.garmentA;
        if (!issue.garmentB.empty()) out << " / " << issue.garmentB;
        if (!issue.garmentA.empty()) out << ")";
        if (!issue.region.empty()) out << " region=" << issue.region;
    }
    return out.str();
}
