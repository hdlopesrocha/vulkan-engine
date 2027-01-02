#include "src/world/civilizations/BuildingGenerationResult.hpp"

#include <algorithm>

#include "src/core/io/DocumentJson.hpp"

bool BuildingGenerationResult::hasWarnings() const {
    return !warnings.empty() || !diagnostics.empty() || validation.warningCount() > 0;
}

void BuildingGenerationResult::addWarning(const std::string& message) {
    if (message.empty()) return;
    if (std::find(warnings.begin(), warnings.end(), message) == warnings.end())
        warnings.push_back(message);
}

void BuildingGenerationResult::addDiagnostic(const std::string& code,
                                             const std::string& message,
                                             const std::string& subject,
                                             bool error) {
    BuildingDiagnostic d;
    d.code = code;
    d.message = message;
    d.subject = subject;
    d.error = error;
    diagnostics.push_back(std::move(d));
}

geojson::Value BuildingGenerationResult::toJson() const {
    geojson::Value o;
    o.type = geojson::Value::Type::Object;
    auto str = [](const std::string& s) {
        geojson::Value v; v.type = geojson::Value::Type::String; v.string = s; return v;
    };
    auto num = [](double n) {
        geojson::Value v; v.type = geojson::Value::Type::Number; v.number = n; return v;
    };
    documentJsonSetMember(o, "status", str(buildingGenerationStatusName(status)));
    documentJsonSetMember(o, "requestedTypologyId", str(requestedTypologyId));
    documentJsonSetMember(o, "requestedStyleId", str(requestedStyleId));
    documentJsonSetMember(o, "requestedRegionId", str(requestedRegionId));
    documentJsonSetMember(o, "requestedPeriodId", str(requestedPeriodId));
    documentJsonSetMember(o, "requestedYear", num(static_cast<double>(requestedYear)));
    documentJsonSetMember(o, "seed", num(static_cast<double>(seed)));
    documentJsonSetMember(o, "programId", str(programId));
    documentJsonSetMember(o, "generatorId", str(generatorId));
    documentJsonSetMember(o, "capabilityState",
                          str(buildingCapabilityStateName(capabilityState)));
    documentJsonSetMember(o, "resolvedTypologyId", str(resolvedTypologyId));
    documentJsonSetMember(o, "resolvedStyleId", str(resolvedStyleId));
    documentJsonSetMember(o, "resolvedRegionId", str(resolvedRegionId));
    documentJsonSetMember(o, "resolvedPeriodId", str(resolvedPeriodId));
    documentJsonSetMember(o, "resolvedYear", num(static_cast<double>(resolvedYear)));
    documentJsonSetMember(o, "validation", validation.toJson());
    geojson::Value warns; warns.type = geojson::Value::Type::Array;
    for (const auto& w : warnings) warns.array.push_back(str(w));
    documentJsonSetMember(o, "warnings", std::move(warns));
    geojson::Value diags; diags.type = geojson::Value::Type::Array;
    for (const auto& d : diagnostics) diags.array.push_back(d.toJson());
    documentJsonSetMember(o, "diagnostics", std::move(diags));
    if (!plan.primitives.empty()) documentJsonSetMember(o, "plan", plan.toJson());
    return o;
}
