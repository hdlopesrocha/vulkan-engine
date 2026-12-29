#include "src/world/civilizations/ArchitecturalValidationReport.hpp"
#include "src/world/civilizations/detail/PlanJson.hpp"

bool ArchitecturalValidationReport::valid() const { return errorCount() == 0; }
int ArchitecturalValidationReport::errorCount() const {
    int n = 0; for (const auto& i : issues) if (i.severity == ArchitecturalValidationIssue::Severity::Error) ++n; return n;
}
int ArchitecturalValidationReport::warningCount() const {
    int n = 0; for (const auto& i : issues) if (i.severity == ArchitecturalValidationIssue::Severity::Warning) ++n; return n;
}
void ArchitecturalValidationReport::addError(const std::string& code, const std::string& message, const std::string& subject) {
    issues.push_back({ArchitecturalValidationIssue::Severity::Error, code, message, subject});
}
void ArchitecturalValidationReport::addWarning(const std::string& code, const std::string& message, const std::string& subject) {
    issues.push_back({ArchitecturalValidationIssue::Severity::Warning, code, message, subject});
}
void ArchitecturalValidationReport::addInfo(const std::string& code, const std::string& message, const std::string& subject) {
    issues.push_back({ArchitecturalValidationIssue::Severity::Info, code, message, subject});
}
void ArchitecturalValidationReport::append(const ArchitecturalValidationReport& other) {
    issues.insert(issues.end(), other.issues.begin(), other.issues.end());
}
geojson::Value ArchitecturalValidationReport::toJson() const {
    geojson::Value o = planjson::makeObject();
    planjson::setBool(o, "valid", valid());
    planjson::setInt(o, "errors", errorCount());
    planjson::setInt(o, "warnings", warningCount());
    geojson::Value arr = planjson::makeArray();
    for (const auto& issue : issues) arr.array.push_back(issue.toJson());
    planjson::setMember(o, "issues", std::move(arr));
    return o;
}
