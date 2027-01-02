#pragma once

#include <string>

#include "src/core/io/GeoJsonValue.hpp"

// Structured planner diagnostic. `code` is stable and machine-readable,
// `subject` identifies the failing area/block/plot/site/front/config item and
// `message` is human-readable. Errors reject the affected item/plan; warnings
// keep it usable with explicit caveats.
struct SettlementLayoutDiagnostic {
    enum class Severity : unsigned char { Info = 0, Warning, Error };

    Severity severity = Severity::Error;
    std::string code;
    std::string subject;
    std::string message;

    bool isError() const { return severity == Severity::Error; }
    bool isWarning() const { return severity == Severity::Warning; }

    static SettlementLayoutDiagnostic error(const std::string& code,
                                            const std::string& subject,
                                            const std::string& message);
    static SettlementLayoutDiagnostic warning(const std::string& code,
                                              const std::string& subject,
                                              const std::string& message);
    static SettlementLayoutDiagnostic info(const std::string& code,
                                           const std::string& subject,
                                           const std::string& message);

    geojson::Value toJson() const;
};
