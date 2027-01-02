#include "src/world/civilizations/SettlementLayoutResult.hpp"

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

geojson::Value jarray() {
    geojson::Value out;
    out.type = geojson::Value::Type::Array;
    return out;
}

geojson::Value jvec3(const glm::vec3& v) {
    geojson::Value out;
    out.type = geojson::Value::Type::Array;
    out.array.push_back(jnum(v.x));
    out.array.push_back(jnum(v.y));
    out.array.push_back(jnum(v.z));
    return out;
}

geojson::Value jdvec3(const glm::dvec3& v) {
    geojson::Value out;
    out.type = geojson::Value::Type::Array;
    out.array.push_back(jnum(v.x));
    out.array.push_back(jnum(v.y));
    out.array.push_back(jnum(v.z));
    return out;
}

geojson::Value diagnosticList(
    const std::vector<SettlementLayoutDiagnostic>& diagnostics) {
    geojson::Value out = jarray();
    for (const SettlementLayoutDiagnostic& diagnostic : diagnostics)
        out.array.push_back(diagnostic.toJson());
    return out;
}

} // namespace

geojson::Value SettlementLayoutResult::toJson() const {
    geojson::Value out;
    out.type = geojson::Value::Type::Object;
    documentJsonSetMember(out, "success", jbool(success));
    documentJsonSetMember(out, "rootPreflightSucceeded",
                          jbool(rootPreflightSucceeded));
    documentJsonSetMember(out, "areaId", jstr(areaId));
    documentJsonSetMember(out, "area", area.toJson());
    documentJsonSetMember(out, "config", config.toJson());
    geojson::Value fronts = jarray();
    for (const SettlementStreetFront& front : streetFronts)
        fronts.array.push_back(front.toJson());
    documentJsonSetMember(out, "streetFronts", std::move(fronts));
    geojson::Value blockList = jarray();
    for (const SettlementBlock& block : blocks)
        blockList.array.push_back(block.toJson());
    documentJsonSetMember(out, "blocks", std::move(blockList));
    geojson::Value plotList = jarray();
    for (const SettlementPlot& plot : plots)
        plotList.array.push_back(plot.toJson());
    documentJsonSetMember(out, "plots", std::move(plotList));
    geojson::Value siteList = jarray();
    for (const BuildingSite& site : sites)
        siteList.array.push_back(site.toJson());
    documentJsonSetMember(out, "sites", std::move(siteList));

    geojson::Value groups = jarray();
    for (const BuildingRootGroup& group : rootGroups) {
        geojson::Value groupJson;
        groupJson.type = geojson::Value::Type::Object;
        documentJsonSetMember(groupJson, "rootId", jstr(group.rootId));
        documentJsonSetMember(groupJson, "layerId", jstr(group.layerId));
        geojson::Value budget;
        budget.type = geojson::Value::Type::Object;
        documentJsonSetMember(budget, "maxRootLengthMeters",
                              jnum(group.budget.maxRootLengthMeters));
        documentJsonSetMember(
            budget, "maxEstimatedNodes",
            jnum(static_cast<double>(group.budget.maxEstimatedNodes)));
        documentJsonSetMember(
            budget, "maxEstimatedBytes",
            jnum(static_cast<double>(group.budget.maxEstimatedBytes)));
        documentJsonSetMember(groupJson, "budget", std::move(budget));
        geojson::Value placements = jarray();
        for (const BuildingPlacement& placement : group.placements) {
            geojson::Value p;
            p.type = geojson::Value::Type::Object;
            documentJsonSetMember(p, "siteId", jstr(placement.siteId));
            documentJsonSetMember(p, "typologyId",
                                  jstr(placement.typologyId));
            documentJsonSetMember(p, "styleId", jstr(placement.styleId));
            documentJsonSetMember(p, "regionId", jstr(placement.regionId));
            documentJsonSetMember(p, "periodId", jstr(placement.periodId));
            documentJsonSetMember(p, "seed",
                                  jnum(static_cast<double>(placement.seed)));
            documentJsonSetMember(p, "sourceSeed",
                                  jnum(static_cast<double>(
                                      placement.sourceSeed)));
            documentJsonSetMember(
                p, "translation",
                jdvec3(placement.transform.translation));
            documentJsonSetMember(p, "yawRadians",
                                  jnum(placement.transform.yawRadians));
            documentJsonSetMember(p, "targetRootId",
                                  jstr(placement.targetRootId));
            documentJsonSetMember(p, "targetLayerId",
                                  jstr(placement.targetLayerId));
            documentJsonSetMember(
                p, "modelContentHash",
                jnum(static_cast<double>(
                    placement.modelDocument
                        ? placement.modelDocument->contentHash()
                        : 0u)));
            documentJsonSetMember(
                p, "operationCount",
                jnum(static_cast<double>(
                    placement.modelDocument
                        ? placement.modelDocument->operations.size()
                        : 0u)));
            placements.array.push_back(std::move(p));
        }
        documentJsonSetMember(groupJson, "placements",
                              std::move(placements));
        groups.array.push_back(std::move(groupJson));
    }
    documentJsonSetMember(out, "rootGroups", std::move(groups));

    geojson::Value preflight;
    preflight.type = geojson::Value::Type::Object;
    documentJsonSetMember(preflight, "success",
                          jbool(rootPreflight.success));
    documentJsonSetMember(preflight, "preflightSucceeded",
                          jbool(rootPreflight.preflightSucceeded));
    documentJsonSetMember(preflight, "preflightOnly",
                          jbool(rootPreflight.preflightOnly));
    documentJsonSetMember(preflight, "anyTargetMutated",
                          jbool(rootPreflight.anyTargetMutated));
    geojson::Value roots = jarray();
    for (const BuildingRootStampResult& root : rootPreflight.roots) {
        geojson::Value r;
        r.type = geojson::Value::Type::Object;
        documentJsonSetMember(r, "rootId", jstr(root.rootId));
        documentJsonSetMember(r, "layerId", jstr(root.layerId));
        documentJsonSetMember(r, "success", jbool(root.success));
        documentJsonSetMember(r, "preflightSucceeded",
                              jbool(root.preflightSucceeded));
        documentJsonSetMember(r, "rootMin", jvec3(root.rootMin));
        documentJsonSetMember(r, "rootLength", jnum(root.rootLength));
        documentJsonSetMember(r, "aggregateBoundsValid",
                              jbool(root.aggregateBounds.valid));
        documentJsonSetMember(r, "boundsMin",
                              jdvec3(root.aggregateBounds.min));
        documentJsonSetMember(r, "boundsMax",
                              jdvec3(root.aggregateBounds.max));
        geojson::Value estimate;
        estimate.type = geojson::Value::Type::Object;
        documentJsonSetMember(estimate, "minTile",
                              jnum(root.costEstimate.minTile));
        documentJsonSetMember(estimate, "maxDepth",
                              jnum(root.costEstimate.maxDepth));
        documentJsonSetMember(estimate, "modelCount",
                              jnum(root.costEstimate.modelCount));
        documentJsonSetMember(estimate, "totalOperations",
                              jnum(root.costEstimate.totalOperations));
        documentJsonSetMember(
            estimate, "worstCaseNodesUpperBound",
            jnum(static_cast<double>(
                root.costEstimate.worstCaseNodesUpperBound)));
        documentJsonSetMember(
            estimate, "estimatedBytesUpperBound",
            jnum(static_cast<double>(
                root.costEstimate.estimatedBytesUpperBound)));
        documentJsonSetMember(r, "costEstimate", std::move(estimate));
        geojson::Value itemList = jarray();
        for (const BuildingStampItemResult& item : root.items) {
            geojson::Value it;
            it.type = geojson::Value::Type::Object;
            documentJsonSetMember(it, "itemIndex",
                                  jnum(static_cast<double>(item.itemIndex)));
            documentJsonSetMember(it, "siteId", jstr(item.siteId));
            documentJsonSetMember(it, "preflightOk",
                                  jbool(item.preflightOk));
            documentJsonSetMember(it, "stamped", jbool(item.stamped));
            itemList.array.push_back(std::move(it));
        }
        documentJsonSetMember(r, "items", std::move(itemList));
        roots.array.push_back(std::move(r));
    }
    documentJsonSetMember(preflight, "roots", std::move(roots));
    geojson::Value preflightDiags = jarray();
    for (const BuildingDiagnostic& diagnostic : rootPreflight.diagnostics) {
        geojson::Value d;
        d.type = geojson::Value::Type::Object;
        documentJsonSetMember(d, "code", jstr(diagnostic.code));
        documentJsonSetMember(d, "message", jstr(diagnostic.message));
        documentJsonSetMember(d, "subject", jstr(diagnostic.subject));
        documentJsonSetMember(d, "error", jbool(diagnostic.error));
        preflightDiags.array.push_back(std::move(d));
    }
    documentJsonSetMember(preflight, "diagnostics",
                          std::move(preflightDiags));
    documentJsonSetMember(out, "rootPreflight", std::move(preflight));

    documentJsonSetMember(out, "plotCount",
                          jnum(static_cast<double>(plotCount)));
    documentJsonSetMember(out, "siteCount",
                          jnum(static_cast<double>(siteCount)));
    documentJsonSetMember(out, "acceptedSiteCount",
                          jnum(static_cast<double>(acceptedSiteCount)));
    documentJsonSetMember(out, "rejectedSiteCount",
                          jnum(static_cast<double>(rejectedSiteCount)));
    documentJsonSetMember(out, "buildingCount",
                          jnum(static_cast<double>(buildingCount)));
    documentJsonSetMember(out, "unallocatedFrontageMeters",
                          jnum(unallocatedFrontageMeters));
    documentJsonSetMember(out, "unallocatedBlockAreaSquareMeters",
                          jnum(unallocatedBlockAreaSquareMeters));
    documentJsonSetMember(out, "diagnostics",
                          diagnosticList(diagnostics));
    return out;
}

uint64_t SettlementLayoutResult::contentHash() const {
    return documentJsonHash(toJson());
}
