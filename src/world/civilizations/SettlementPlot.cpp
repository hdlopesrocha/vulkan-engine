#include "src/world/civilizations/SettlementPlot.hpp"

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

geojson::Value polygonJson(const std::vector<glm::dvec2>& polygon) {
    geojson::Value out = jarray();
    for (const glm::dvec2& p : polygon) out.array.push_back(jvec2(p));
    return out;
}

} // namespace

geojson::Value SettlementPlot::toJson() const {
    geojson::Value out;
    out.type = geojson::Value::Type::Object;
    documentJsonSetMember(out, "id", jstr(id));
    documentJsonSetMember(out, "blockId", jstr(blockId));
    documentJsonSetMember(out, "areaId", jstr(areaId));
    documentJsonSetMember(out, "seed", jnum(static_cast<double>(seed)));
    documentJsonSetMember(out, "boundary", polygonJson(boundary));
    documentJsonSetMember(out, "frontageId", jstr(frontageId));
    documentJsonSetMember(out, "roadFeatureId",
                          jnum(static_cast<double>(roadFeatureId)));
    documentJsonSetMember(out, "roadSide", jnum(roadSide));
    documentJsonSetMember(out, "frontArcStartMeters",
                          jnum(frontArcStartMeters));
    documentJsonSetMember(out, "frontArcEndMeters",
                          jnum(frontArcEndMeters));
    documentJsonSetMember(out, "frontageLengthMeters",
                          jnum(frontageLengthMeters));
    documentJsonSetMember(out, "depthMeters", jnum(depthMeters));
    documentJsonSetMember(out, "areaSquareMeters",
                          jnum(areaSquareMeters));
    documentJsonSetMember(out, "frontTangent", jvec2(frontTangent));
    documentJsonSetMember(out, "frontOutward", jvec2(frontOutward));
    documentJsonSetMember(out, "frontSetbackMeters",
                          jnum(frontSetbackMeters));
    documentJsonSetMember(out, "sideSetbackMeters",
                          jnum(sideSetbackMeters));
    documentJsonSetMember(out, "rearSetbackMeters",
                          jnum(rearSetbackMeters));
    documentJsonSetMember(out, "buildableRegion",
                          polygonJson(buildableRegion));
    documentJsonSetMember(out, "buildableAreaSquareMeters",
                          jnum(buildableAreaSquareMeters));
    documentJsonSetMember(out, "terrainSuitability",
                          terrainSuitability.toJson());
    documentJsonSetMember(out, "assignedSiteId", jstr(assignedSiteId));
    geojson::Value diagList = jarray();
    for (const SettlementLayoutDiagnostic& diagnostic : diagnostics)
        diagList.array.push_back(diagnostic.toJson());
    documentJsonSetMember(out, "diagnostics", std::move(diagList));
    return out;
}
