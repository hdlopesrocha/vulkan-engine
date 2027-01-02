#include "src/world/civilizations/SettlementBlock.hpp"

#include "src/core/io/DocumentJson.hpp"

namespace {

geojson::Value jstr(const std::string& value) {
    geojson::Value out;
    out.type = geojson::Value::Type::String;
    out.string = value;
    return out;
}

geojson::Value jnum(double value) {
    geojson::Value out;
    out.type = geojson::Value::Type::Number;
    out.number = value;
    return out;
}

geojson::Value jbool(bool value) {
    geojson::Value out;
    out.type = geojson::Value::Type::Bool;
    out.boolean = value;
    return out;
}

geojson::Value jvec2(const glm::dvec2& v) {
    geojson::Value out;
    out.type = geojson::Value::Type::Array;
    out.array.push_back(jnum(v.x));
    out.array.push_back(jnum(v.y));
    return out;
}

geojson::Value jarray() {
    geojson::Value out;
    out.type = geojson::Value::Type::Array;
    return out;
}

geojson::Value stringArray(const std::vector<std::string>& values) {
    geojson::Value out = jarray();
    for (const std::string& value : values) out.array.push_back(jstr(value));
    return out;
}

} // namespace

geojson::Value SettlementBlock::toJson() const {
    geojson::Value out;
    out.type = geojson::Value::Type::Object;
    documentJsonSetMember(out, "id", jstr(id));
    documentJsonSetMember(out, "areaId", jstr(areaId));
    geojson::Value polygon = jarray();
    for (const glm::dvec2& p : boundary)
        polygon.array.push_back(jvec2(p));
    documentJsonSetMember(out, "boundary", std::move(polygon));
    documentJsonSetMember(out, "openEnded", jbool(openEnded));
    documentJsonSetMember(out, "seed", jnum(static_cast<double>(seed)));
    documentJsonSetMember(out, "plotIds", stringArray(plotIds));
    documentJsonSetMember(out, "streetFrontRefs",
                          stringArray(streetFrontRefs));
    documentJsonSetMember(out, "boundsMin", jvec2(boundsMin));
    documentJsonSetMember(out, "boundsMax", jvec2(boundsMax));
    documentJsonSetMember(out, "areaSquareMeters",
                          jnum(areaSquareMeters));
    documentJsonSetMember(out, "unallocatedFrontageMeters",
                          jnum(unallocatedFrontageMeters));
    documentJsonSetMember(out, "unallocatedAreaSquareMeters",
                          jnum(unallocatedAreaSquareMeters));
    geojson::Value diagList = jarray();
    for (const SettlementLayoutDiagnostic& diagnostic : diagnostics)
        diagList.array.push_back(diagnostic.toJson());
    documentJsonSetMember(out, "diagnostics", std::move(diagList));
    return out;
}
