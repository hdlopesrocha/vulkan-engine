#include "src/world/civilizations/BuildingDiagnostic.hpp"

#include "src/core/io/DocumentJson.hpp"

geojson::Value BuildingDiagnostic::toJson() const {
    geojson::Value o;
    o.type = geojson::Value::Type::Object;
    documentJsonSetMember(o, "code", [&] {
        geojson::Value v; v.type = geojson::Value::Type::String; v.string = code; return v;
    }());
    documentJsonSetMember(o, "message", [&] {
        geojson::Value v; v.type = geojson::Value::Type::String; v.string = message; return v;
    }());
    if (!subject.empty()) {
        documentJsonSetMember(o, "subject", [&] {
            geojson::Value v; v.type = geojson::Value::Type::String; v.string = subject; return v;
        }());
    }
    geojson::Value err;
    err.type = geojson::Value::Type::Bool;
    err.boolean = error;
    documentJsonSetMember(o, "error", std::move(err));
    return o;
}
