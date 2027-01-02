#include "src/world/civilizations/SettlementTerrainSuitability.hpp"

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

geojson::Value jarray() {
    geojson::Value out;
    out.type = geojson::Value::Type::Array;
    return out;
}

} // namespace

geojson::Value SettlementTerrainSuitability::toJson() const {
    geojson::Value out;
    out.type = geojson::Value::Type::Object;
    documentJsonSetMember(
        out, "status",
        jstr(settlementBuildabilityStatusName(status)));
    documentJsonSetMember(out, "sampleCount", jnum(sampleCount));
    documentJsonSetMember(out, "minElevationMeters",
                          jnum(minElevationMeters));
    documentJsonSetMember(out, "maxElevationMeters",
                          jnum(maxElevationMeters));
    documentJsonSetMember(out, "elevationRangeMeters",
                          jnum(elevationRangeMeters));
    documentJsonSetMember(out, "maxSlopeRatio", jnum(maxSlopeRatio));
    documentJsonSetMember(out, "meanSlopeRatio", jnum(meanSlopeRatio));
    documentJsonSetMember(out, "maxNormalVariationDegrees",
                          jnum(maxNormalVariationDegrees));
    documentJsonSetMember(out, "maxCurvaturePerMeter",
                          jnum(maxCurvaturePerMeter));
    documentJsonSetMember(out, "maxRidgeScore", jnum(maxRidgeScore));
    documentJsonSetMember(out, "maxValleyScore", jnum(maxValleyScore));
    documentJsonSetMember(out, "meanMoisture", jnum(meanMoisture));
    documentJsonSetMember(out, "maxRockExposure", jnum(maxRockExposure));
    documentJsonSetMember(out, "minSoilDepthMeters",
                          jnum(minSoilDepthMeters));
    documentJsonSetMember(out, "bedrockSampleCount",
                          jnum(bedrockSampleCount));
    documentJsonSetMember(out, "hydrologyAvailable",
                          jbool(hydrologyAvailable));
    documentJsonSetMember(out, "waterCheckFallback",
                          jbool(waterCheckFallback));
    documentJsonSetMember(out, "waterBodyDetected",
                          jbool(waterBodyDetected));
    documentJsonSetMember(out, "floodOrWetlandDetected",
                          jbool(floodOrWetlandDetected));
    documentJsonSetMember(out, "minWaterDistanceMeters",
                          jnum(minWaterDistanceMeters));
    documentJsonSetMember(out, "maxFloodSusceptibility",
                          jnum(maxFloodSusceptibility));
    documentJsonSetMember(out, "maxWetlandSuitability",
                          jnum(maxWetlandSuitability));
    documentJsonSetMember(out, "minElevationAboveWaterMeters",
                          jnum(minElevationAboveWaterMeters));
    documentJsonSetMember(out, "failingConstraint",
                          jstr(failingConstraint));
    geojson::Value list = jarray();
    for (const SettlementLayoutDiagnostic& diagnostic : diagnostics)
        list.array.push_back(diagnostic.toJson());
    documentJsonSetMember(out, "diagnostics", std::move(list));
    return out;
}
