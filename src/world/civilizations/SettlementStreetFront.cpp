#include "src/world/civilizations/SettlementStreetFront.hpp"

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

} // namespace

geojson::Value SettlementStreetFront::toJson() const {
    geojson::Value out;
    out.type = geojson::Value::Type::Object;
    documentJsonSetMember(out, "id", jstr(id));
    documentJsonSetMember(out, "roadFeatureIndex",
                          jnum(static_cast<double>(roadFeatureIndex)));
    documentJsonSetMember(out, "roadFeatureId",
                          jnum(static_cast<double>(roadFeatureId)));
    documentJsonSetMember(out, "roadType",
                          jstr(linearFeatureTypeName(roadType)));
    documentJsonSetMember(out, "side", jnum(side));
    documentJsonSetMember(out, "startArcMeters", jnum(startArcMeters));
    documentJsonSetMember(out, "endArcMeters", jnum(endArcMeters));
    documentJsonSetMember(out, "availableFrontageLengthMeters",
                          jnum(availableFrontageLengthMeters));
    documentJsonSetMember(out, "startPoint", jvec2(startPoint));
    documentJsonSetMember(out, "endPoint", jvec2(endPoint));
    documentJsonSetMember(out, "tangent", jvec2(tangent));
    documentJsonSetMember(out, "outward", jvec2(outward));
    documentJsonSetMember(out, "roadWidthMeters", jnum(roadWidthMeters));
    documentJsonSetMember(out, "shoulderWidthMeters",
                          jnum(shoulderWidthMeters));
    documentJsonSetMember(out, "roadClearanceMeters",
                          jnum(roadClearanceMeters));
    geojson::Value samples = jarray();
    for (std::size_t i = 0; i < sampleArcMeters.size(); ++i) {
        geojson::Value entry;
        entry.type = geojson::Value::Type::Object;
        documentJsonSetMember(entry, "arcMeters",
                              jnum(sampleArcMeters[i]));
        if (i < sampleFrontPoints.size())
            documentJsonSetMember(entry, "point",
                                  jvec2(sampleFrontPoints[i]));
        if (i < sampleTangents.size())
            documentJsonSetMember(entry, "tangent",
                                  jvec2(sampleTangents[i]));
        if (i < sampleOutwards.size())
            documentJsonSetMember(entry, "outward",
                                  jvec2(sampleOutwards[i]));
        if (i < sampleWidths.size())
            documentJsonSetMember(entry, "width",
                                  jnum(sampleWidths[i]));
        if (i < sampleShoulders.size())
            documentJsonSetMember(entry, "shoulder",
                                  jnum(sampleShoulders[i]));
        if (i < sampleClearances.size())
            documentJsonSetMember(entry, "clearance",
                                  jnum(sampleClearances[i]));
        samples.array.push_back(std::move(entry));
    }
    documentJsonSetMember(out, "samples", std::move(samples));
    geojson::Value diagList = jarray();
    for (const SettlementLayoutDiagnostic& diagnostic : diagnostics)
        diagList.array.push_back(diagnostic.toJson());
    documentJsonSetMember(out, "diagnostics", std::move(diagList));
    return out;
}
