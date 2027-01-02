#include "src/world/civilizations/BuildingSite.hpp"

#include "src/core/io/DocumentJson.hpp"
#include "src/world/landmarks/document/ModelDocument.hpp"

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

geojson::Value jvec3(const glm::dvec3& v) {
    geojson::Value out;
    out.type = geojson::Value::Type::Array;
    out.array.push_back(jnum(v.x));
    out.array.push_back(jnum(v.y));
    out.array.push_back(jnum(v.z));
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

geojson::Value BuildingSite::toJson() const {
    geojson::Value out;
    out.type = geojson::Value::Type::Object;
    documentJsonSetMember(out, "id", jstr(id));
    documentJsonSetMember(out, "plotId", jstr(plotId));
    documentJsonSetMember(out, "blockId", jstr(blockId));
    documentJsonSetMember(out, "areaId", jstr(areaId));
    geojson::Value requested;
    requested.type = geojson::Value::Type::Object;
    documentJsonSetMember(requested, "typologyId", jstr(request.typologyId));
    documentJsonSetMember(requested, "styleId", jstr(request.styleId));
    documentJsonSetMember(requested, "regionId", jstr(request.regionId));
    documentJsonSetMember(requested, "periodId", jstr(request.periodId));
    documentJsonSetMember(requested, "cultureIds",
                          stringArray(request.cultureIds));
    documentJsonSetMember(requested, "year", jnum(request.year));
    documentJsonSetMember(requested, "seed",
                          jnum(static_cast<double>(request.seed)));
    documentJsonSetMember(requested, "detailLevel",
                          jnum(request.detailLevel));
    documentJsonSetMember(out, "request", std::move(requested));
    geojson::Value transformJson;
    transformJson.type = geojson::Value::Type::Object;
    documentJsonSetMember(transformJson, "translation",
                          jvec3(transform.translation));
    documentJsonSetMember(transformJson, "yawRadians",
                          jnum(transform.yawRadians));
    documentJsonSetMember(transformJson, "pitchRadians",
                          jnum(transform.pitchRadians));
    documentJsonSetMember(transformJson, "rollRadians",
                          jnum(transform.rollRadians));
    documentJsonSetMember(transformJson, "scale", jvec3(transform.scale));
    documentJsonSetMember(transformJson, "affineSpecified",
                          jbool(transform.affineSpecified));
    documentJsonSetMember(out, "transform", std::move(transformJson));
    documentJsonSetMember(out, "footprintCenter",
                          jvec2(footprintCenter));
    geojson::Value polygon = jarray();
    for (const glm::dvec2& p : footprintPolygon)
        polygon.array.push_back(jvec2(p));
    documentJsonSetMember(out, "footprintPolygon", std::move(polygon));
    geojson::Value bounds;
    bounds.type = geojson::Value::Type::Object;
    documentJsonSetMember(bounds, "valid", jbool(footprintBounds.valid));
    documentJsonSetMember(bounds, "min", jvec3(footprintBounds.min));
    documentJsonSetMember(bounds, "max", jvec3(footprintBounds.max));
    documentJsonSetMember(out, "footprintBounds", std::move(bounds));
    documentJsonSetMember(out, "frontageId", jstr(frontageId));
    documentJsonSetMember(out, "roadFeatureId",
                          jnum(static_cast<double>(roadFeatureId)));
    documentJsonSetMember(out, "roadSide", jnum(roadSide));
    documentJsonSetMember(out, "frontArcStartMeters",
                          jnum(frontArcStartMeters));
    documentJsonSetMember(out, "frontArcEndMeters",
                          jnum(frontArcEndMeters));
    documentJsonSetMember(out, "frontTangent", jvec2(frontTangent));
    documentJsonSetMember(out, "frontOutward", jvec2(frontOutward));
    documentJsonSetMember(out, "terrainSuitability",
                          terrainSuitability.toJson());
    documentJsonSetMember(out, "frontSetbackMeters",
                          jnum(frontSetbackMeters));
    documentJsonSetMember(out, "sideSetbackMeters",
                          jnum(sideSetbackMeters));
    documentJsonSetMember(out, "rearSetbackMeters",
                          jnum(rearSetbackMeters));
    documentJsonSetMember(out, "roadShoulderClearanceMeters",
                          jnum(roadShoulderClearanceMeters));
    documentJsonSetMember(out, "minBuildingSeparationMeters",
                          jnum(minBuildingSeparationMeters));
    documentJsonSetMember(out, "requestedFootprintWidthMeters",
                          jnum(requestedFootprintWidthMeters));
    documentJsonSetMember(out, "requestedFootprintDepthMeters",
                          jnum(requestedFootprintDepthMeters));
    documentJsonSetMember(out, "hasPlacement", jbool(hasPlacement));
    geojson::Value generationJson;
    generationJson.type = geojson::Value::Type::Object;
    documentJsonSetMember(
        generationJson, "status",
        jstr(buildingGenerationStatusName(generation.status)));
    documentJsonSetMember(
        generationJson, "capabilityState",
        jstr(buildingCapabilityStateName(generation.capabilityState)));
    documentJsonSetMember(generationJson, "requestedTypologyId",
                          jstr(generation.requestedTypologyId));
    documentJsonSetMember(generationJson, "resolvedTypologyId",
                          jstr(generation.resolvedTypologyId));
    documentJsonSetMember(generationJson, "resolvedStyleId",
                          jstr(generation.resolvedStyleId));
    documentJsonSetMember(generationJson, "resolvedRegionId",
                          jstr(generation.resolvedRegionId));
    documentJsonSetMember(generationJson, "resolvedPeriodId",
                          jstr(generation.resolvedPeriodId));
    documentJsonSetMember(generationJson, "programId",
                          jstr(generation.programId));
    documentJsonSetMember(generationJson, "generatorId",
                          jstr(generation.generatorId));
    documentJsonSetMember(generationJson, "seed",
                          jnum(static_cast<double>(generation.seed)));
    documentJsonSetMember(
        generationJson, "planContentHash",
        jnum(static_cast<double>(generation.plan.contentHash())));
    documentJsonSetMember(
        generationJson, "primitiveCount",
        jnum(static_cast<double>(generation.plan.primitives.size())));
    documentJsonSetMember(
        generationJson, "planWarningCount",
        jnum(static_cast<double>(generation.plan.warnings.size())));
    documentJsonSetMember(
        generationJson, "validationErrorCount",
        jnum(static_cast<double>(generation.validation.errorCount())));
    documentJsonSetMember(
        generationJson, "validationWarningCount",
        jnum(static_cast<double>(generation.validation.warningCount())));
    documentJsonSetMember(generationJson, "warnings",
                          stringArray(generation.warnings));
    geojson::Value genDiags = jarray();
    for (const BuildingDiagnostic& diagnostic : generation.diagnostics)
        genDiags.array.push_back(diagnostic.toJson());
    documentJsonSetMember(generationJson, "diagnostics",
                          std::move(genDiags));
    documentJsonSetMember(out, "generation", std::move(generationJson));
    if (hasPlacement) {
        geojson::Value placementJson;
        placementJson.type = geojson::Value::Type::Object;
        documentJsonSetMember(placementJson, "siteId",
                              jstr(placement.siteId));
        documentJsonSetMember(placementJson, "typologyId",
                              jstr(placement.typologyId));
        documentJsonSetMember(placementJson, "seed",
                              jnum(static_cast<double>(placement.seed)));
        documentJsonSetMember(placementJson, "sourceSeed",
                              jnum(static_cast<double>(placement.sourceSeed)));
        documentJsonSetMember(placementJson, "sourceProgramId",
                              jstr(placement.sourceProgramId));
        documentJsonSetMember(placementJson, "sourceGeneratorId",
                              jstr(placement.sourceGeneratorId));
        documentJsonSetMember(placementJson, "styleId",
                              jstr(placement.styleId));
        documentJsonSetMember(placementJson, "regionId",
                              jstr(placement.regionId));
        documentJsonSetMember(placementJson, "periodId",
                              jstr(placement.periodId));
        documentJsonSetMember(placementJson, "provenance",
                              stringArray(placement.provenance));
        documentJsonSetMember(placementJson, "targetRootId",
                              jstr(placement.targetRootId));
        documentJsonSetMember(placementJson, "targetLayerId",
                              jstr(placement.targetLayerId));
        documentJsonSetMember(
            placementJson, "modelContentHash",
            jnum(static_cast<double>(
                placement.modelDocument
                    ? placement.modelDocument->contentHash()
                    : 0u)));
        documentJsonSetMember(
            placementJson, "operationCount",
            jnum(static_cast<double>(
                placement.modelDocument
                    ? placement.modelDocument->operations.size()
                    : 0u)));
        documentJsonSetMember(out, "placement", std::move(placementJson));
    }
    geojson::Value diagList = jarray();
    for (const SettlementLayoutDiagnostic& diagnostic : diagnostics)
        diagList.array.push_back(diagnostic.toJson());
    documentJsonSetMember(out, "diagnostics", std::move(diagList));
    return out;
}
