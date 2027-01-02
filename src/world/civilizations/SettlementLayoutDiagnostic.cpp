#include "src/world/civilizations/SettlementLayoutDiagnostic.hpp"

#include "src/core/io/DocumentJson.hpp"

namespace {

geojson::Value jstr(const std::string& value) {
    geojson::Value out;
    out.type = geojson::Value::Type::String;
    out.string = value;
    return out;
}

} // namespace

SettlementLayoutDiagnostic SettlementLayoutDiagnostic::error(
    const std::string& code, const std::string& subject,
    const std::string& message) {
    SettlementLayoutDiagnostic out;
    out.severity = Severity::Error;
    out.code = code;
    out.subject = subject;
    out.message = message;
    return out;
}

SettlementLayoutDiagnostic SettlementLayoutDiagnostic::warning(
    const std::string& code, const std::string& subject,
    const std::string& message) {
    SettlementLayoutDiagnostic out;
    out.severity = Severity::Warning;
    out.code = code;
    out.subject = subject;
    out.message = message;
    return out;
}

SettlementLayoutDiagnostic SettlementLayoutDiagnostic::info(
    const std::string& code, const std::string& subject,
    const std::string& message) {
    SettlementLayoutDiagnostic out;
    out.severity = Severity::Info;
    out.code = code;
    out.subject = subject;
    out.message = message;
    return out;
}

geojson::Value SettlementLayoutDiagnostic::toJson() const {
    geojson::Value out;
    out.type = geojson::Value::Type::Object;
    documentJsonSetMember(out, "severity",
                          jstr(severity == Severity::Error
                                   ? "error"
                                   : (severity == Severity::Warning ? "warning"
                                                                    : "info")));
    documentJsonSetMember(out, "code", jstr(code));
    documentJsonSetMember(out, "subject", jstr(subject));
    documentJsonSetMember(out, "message", jstr(message));
    return out;
}
