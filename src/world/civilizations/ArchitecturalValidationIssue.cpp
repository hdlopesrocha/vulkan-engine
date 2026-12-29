#include "src/world/civilizations/ArchitecturalValidationIssue.hpp"
#include "src/world/civilizations/detail/PlanJson.hpp"

geojson::Value ArchitecturalValidationIssue::toJson() const {
    geojson::Value o = planjson::makeObject();
    planjson::setString(o, "severity", severity == Severity::Error ? "error" :
                                           severity == Severity::Warning ? "warning" : "info");
    planjson::setString(o, "code", code);
    planjson::setString(o, "message", message);
    if (!subject.empty()) planjson::setString(o, "subject", subject);
    return o;
}
