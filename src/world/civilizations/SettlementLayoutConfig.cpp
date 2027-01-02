#include "src/world/civilizations/SettlementLayoutConfig.hpp"

#include <cmath>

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

bool finiteRange(double value, double lo, double hi) {
    return std::isfinite(value) && value >= lo && value <= hi;
}

} // namespace

bool SettlementLayoutConfig::validate(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (static_cast<unsigned>(strategy) >=
        static_cast<unsigned>(SettlementLayoutStrategy::Count))
        return fail("invalid settlement layout strategy");
    if (!finiteRange(frontageSampleStepMeters, 0.25, 100.0) ||
        !finiteRange(plotBoundarySampleStepMeters, 0.1, 20.0) ||
        !finiteRange(boundaryToleranceMeters, 0.0, 2.0))
        return fail("invalid frontage/plot sampling or boundary tolerance");
    if (!finiteRange(roadShoulderClearanceMeters, 0.0, 50.0) ||
        !finiteRange(frontageSetbackMeters, 0.0, 50.0) ||
        !finiteRange(sideSetbackMeters, 0.0, 50.0) ||
        !finiteRange(rearSetbackMeters, 0.0, 50.0) ||
        !finiteRange(minBuildingSeparationMeters, 0.0, 100.0))
        return fail("invalid road clearance or setback");
    if (!finiteRange(minPlotFrontageMeters, 1.0, 200.0) ||
        !finiteRange(targetPlotFrontageMeters, minPlotFrontageMeters,
                     minPlotFrontageMeters * 10.0 + 200.0) ||
        !finiteRange(maxPlotFrontageMeters, targetPlotFrontageMeters,
                     1000.0))
        return fail("invalid plot frontage range");
    if (!finiteRange(plotFrontageIrregularity, 0.0, 0.45) ||
        !finiteRange(plotDepthIrregularity, 0.0, 0.45))
        return fail("invalid plot irregularity fraction");
    if (!finiteRange(minPlotDepthMeters, 1.0, 200.0) ||
        !finiteRange(targetPlotDepthMeters, minPlotDepthMeters,
                     minPlotDepthMeters * 10.0 + 200.0) ||
        !finiteRange(maxPlotDepthMeters, targetPlotDepthMeters, 1000.0))
        return fail("invalid plot depth range");
    if (!finiteRange(minPlotAreaSquareMeters, 1.0, 100000.0) ||
        !finiteRange(minBuildableAreaSquareMeters, 0.5, 100000.0) ||
        !finiteRange(blockDepthMeters, minPlotDepthMeters, 1000.0))
        return fail("invalid plot/block area or depth");
    if (frontageSetbackMeters + rearSetbackMeters >=
        minPlotDepthMeters)
        return fail("front + rear setbacks leave no buildable depth");
    if (sideSetbackMeters * 2.0 >= minPlotFrontageMeters)
        return fail("side setbacks leave no buildable frontage");
    if (!finiteRange(maxPlotSlopeRatio, 0.0, 10.0) ||
        !finiteRange(maxBuildingSlopeRatio, 0.0, 10.0) ||
        !finiteRange(maxPlotElevationRangeMeters, 0.0, 1000.0) ||
        !finiteRange(maxFootprintElevationRangeMeters, 0.0, 1000.0) ||
        !finiteRange(maxNormalVariationDegrees, 0.0, 180.0) ||
        !finiteRange(maxRockExposure, 0.0, 1.0) ||
        !finiteRange(minSoilDepthMeters, 0.0, 100.0) ||
        !finiteRange(minWaterDistanceMeters, 0.0, 10000.0) ||
        !finiteRange(maxFloodSusceptibility, 0.0, 1.0) ||
        !finiteRange(maxWetlandSuitability, 0.0, 1.0) ||
        !finiteRange(minElevationAboveWaterMeters, 0.0, 1000.0))
        return fail("invalid terrain buildability threshold");
    if (defaultDetailLevel < -1 || defaultDetailLevel > 32)
        return fail("invalid default detail level");
    if (!finiteRange(rootGroupCellSizeMeters, 4.0, 4096.0))
        return fail("invalid root group cell size");
    if (rootLayerPrefix.empty()) return fail("root layer prefix is empty");
    for (const std::string& layer : rootLayerIds) {
        if (layer.empty()) return fail("root layer id is empty");
    }
    if (typologyDistribution.empty())
        return fail("typology distribution is empty (no implicit house fallback)");
    for (const SettlementTypologyChoice& choice : typologyDistribution) {
        if (choice.typologyId.empty() || choice.styleId.empty() ||
            choice.regionId.empty())
            return fail("typology distribution entry requires typologyId, "
                        "styleId and regionId");
        if (choice.weight <= 0)
            return fail("typology distribution weight must be positive");
        if (choice.detailLevel < -1 || choice.detailLevel > 32)
            return fail("invalid typology distribution detail level");
    }
    return true;
}

geojson::Value SettlementLayoutConfig::toJson() const {
    geojson::Value out;
    out.type = geojson::Value::Type::Object;
    documentJsonSetMember(out, "strategy",
                          jstr(settlementLayoutStrategyName(strategy)));
    documentJsonSetMember(out, "frontageSampleStepMeters",
                          jnum(frontageSampleStepMeters));
    documentJsonSetMember(out, "plotBoundarySampleStepMeters",
                          jnum(plotBoundarySampleStepMeters));
    documentJsonSetMember(out, "boundaryToleranceMeters",
                          jnum(boundaryToleranceMeters));
    documentJsonSetMember(out, "roadShoulderClearanceMeters",
                          jnum(roadShoulderClearanceMeters));
    documentJsonSetMember(out, "rejectFootprintInRoadInfluence",
                          jbool(rejectFootprintInRoadInfluence));
    documentJsonSetMember(out, "frontageSetbackMeters",
                          jnum(frontageSetbackMeters));
    documentJsonSetMember(out, "sideSetbackMeters",
                          jnum(sideSetbackMeters));
    documentJsonSetMember(out, "rearSetbackMeters",
                          jnum(rearSetbackMeters));
    documentJsonSetMember(out, "minBuildingSeparationMeters",
                          jnum(minBuildingSeparationMeters));
    documentJsonSetMember(out, "minPlotFrontageMeters",
                          jnum(minPlotFrontageMeters));
    documentJsonSetMember(out, "targetPlotFrontageMeters",
                          jnum(targetPlotFrontageMeters));
    documentJsonSetMember(out, "maxPlotFrontageMeters",
                          jnum(maxPlotFrontageMeters));
    documentJsonSetMember(out, "plotFrontageIrregularity",
                          jnum(plotFrontageIrregularity));
    documentJsonSetMember(out, "minPlotDepthMeters",
                          jnum(minPlotDepthMeters));
    documentJsonSetMember(out, "targetPlotDepthMeters",
                          jnum(targetPlotDepthMeters));
    documentJsonSetMember(out, "maxPlotDepthMeters",
                          jnum(maxPlotDepthMeters));
    documentJsonSetMember(out, "plotDepthIrregularity",
                          jnum(plotDepthIrregularity));
    documentJsonSetMember(out, "minPlotAreaSquareMeters",
                          jnum(minPlotAreaSquareMeters));
    documentJsonSetMember(out, "minBuildableAreaSquareMeters",
                          jnum(minBuildableAreaSquareMeters));
    documentJsonSetMember(out, "blockDepthMeters",
                          jnum(blockDepthMeters));
    documentJsonSetMember(out, "maxPlotSlopeRatio",
                          jnum(maxPlotSlopeRatio));
    documentJsonSetMember(out, "maxBuildingSlopeRatio",
                          jnum(maxBuildingSlopeRatio));
    documentJsonSetMember(out, "maxPlotElevationRangeMeters",
                          jnum(maxPlotElevationRangeMeters));
    documentJsonSetMember(out, "maxFootprintElevationRangeMeters",
                          jnum(maxFootprintElevationRangeMeters));
    documentJsonSetMember(out, "maxNormalVariationDegrees",
                          jnum(maxNormalVariationDegrees));
    documentJsonSetMember(out, "maxRockExposure",
                          jnum(maxRockExposure));
    documentJsonSetMember(out, "minSoilDepthMeters",
                          jnum(minSoilDepthMeters));
    documentJsonSetMember(out, "forbidBedrockSoil",
                          jbool(forbidBedrockSoil));
    documentJsonSetMember(out, "rejectWaterBodies",
                          jbool(rejectWaterBodies));
    documentJsonSetMember(out, "minWaterDistanceMeters",
                          jnum(minWaterDistanceMeters));
    documentJsonSetMember(out, "maxFloodSusceptibility",
                          jnum(maxFloodSusceptibility));
    documentJsonSetMember(out, "maxWetlandSuitability",
                          jnum(maxWetlandSuitability));
    documentJsonSetMember(out, "minElevationAboveWaterMeters",
                          jnum(minElevationAboveWaterMeters));
    documentJsonSetMember(out, "requireHydrologyForWaterChecks",
                          jbool(requireHydrologyForWaterChecks));
    documentJsonSetMember(out, "defaultDetailLevel",
                          jnum(defaultDetailLevel));
    documentJsonSetMember(out, "rootGroupCellSizeMeters",
                          jnum(rootGroupCellSizeMeters));
    documentJsonSetMember(out, "rootLayerPrefix", jstr(rootLayerPrefix));
    geojson::Value layers = jarray();
    for (const std::string& layer : rootLayerIds)
        layers.array.push_back(jstr(layer));
    documentJsonSetMember(out, "rootLayerIds", std::move(layers));
    geojson::Value choices = jarray();
    for (const SettlementTypologyChoice& choice : typologyDistribution)
        choices.array.push_back(choice.toJson());
    documentJsonSetMember(out, "typologyDistribution", std::move(choices));
    return out;
}

bool SettlementLayoutConfig::fromJson(const geojson::Value& value) {
    if (!value.isObject()) return false;
    std::string name;
    if (documentJsonReadString(value, "strategy", name))
        strategy = settlementLayoutStrategyFromName(name);
    auto readD = [&](const char* key, double& target) {
        double number = 0.0;
        if (documentJsonReadNumber(value, key, number)) target = number;
    };
    auto readB = [&](const char* key, bool& target) {
        bool flag = target;
        if (documentJsonReadBool(value, key, flag)) target = flag;
    };
    auto readI = [&](const char* key, int& target) {
        double number = 0.0;
        if (documentJsonReadNumber(value, key, number))
            target = static_cast<int>(std::llround(number));
    };
    readD("frontageSampleStepMeters", frontageSampleStepMeters);
    readD("plotBoundarySampleStepMeters", plotBoundarySampleStepMeters);
    readD("boundaryToleranceMeters", boundaryToleranceMeters);
    readD("roadShoulderClearanceMeters", roadShoulderClearanceMeters);
    readB("rejectFootprintInRoadInfluence", rejectFootprintInRoadInfluence);
    readD("frontageSetbackMeters", frontageSetbackMeters);
    readD("sideSetbackMeters", sideSetbackMeters);
    readD("rearSetbackMeters", rearSetbackMeters);
    readD("minBuildingSeparationMeters", minBuildingSeparationMeters);
    readD("minPlotFrontageMeters", minPlotFrontageMeters);
    readD("targetPlotFrontageMeters", targetPlotFrontageMeters);
    readD("maxPlotFrontageMeters", maxPlotFrontageMeters);
    readD("plotFrontageIrregularity", plotFrontageIrregularity);
    readD("minPlotDepthMeters", minPlotDepthMeters);
    readD("targetPlotDepthMeters", targetPlotDepthMeters);
    readD("maxPlotDepthMeters", maxPlotDepthMeters);
    readD("plotDepthIrregularity", plotDepthIrregularity);
    readD("minPlotAreaSquareMeters", minPlotAreaSquareMeters);
    readD("minBuildableAreaSquareMeters", minBuildableAreaSquareMeters);
    readD("blockDepthMeters", blockDepthMeters);
    readD("maxPlotSlopeRatio", maxPlotSlopeRatio);
    readD("maxBuildingSlopeRatio", maxBuildingSlopeRatio);
    readD("maxPlotElevationRangeMeters", maxPlotElevationRangeMeters);
    readD("maxFootprintElevationRangeMeters",
          maxFootprintElevationRangeMeters);
    readD("maxNormalVariationDegrees", maxNormalVariationDegrees);
    readD("maxRockExposure", maxRockExposure);
    readD("minSoilDepthMeters", minSoilDepthMeters);
    readB("forbidBedrockSoil", forbidBedrockSoil);
    readB("rejectWaterBodies", rejectWaterBodies);
    readD("minWaterDistanceMeters", minWaterDistanceMeters);
    readD("maxFloodSusceptibility", maxFloodSusceptibility);
    readD("maxWetlandSuitability", maxWetlandSuitability);
    readD("minElevationAboveWaterMeters", minElevationAboveWaterMeters);
    readB("requireHydrologyForWaterChecks",
          requireHydrologyForWaterChecks);
    readI("defaultDetailLevel", defaultDetailLevel);
    readD("rootGroupCellSizeMeters", rootGroupCellSizeMeters);
    documentJsonReadString(value, "rootLayerPrefix", rootLayerPrefix);
    if (const geojson::Value* layers = documentJsonMember(value, "rootLayerIds");
        layers && layers->isArray()) {
        rootLayerIds.clear();
        for (const geojson::Value& entry : layers->array) {
            if (entry.type == geojson::Value::Type::String)
                rootLayerIds.push_back(entry.string);
        }
    }
    if (const geojson::Value* choices =
            documentJsonMember(value, "typologyDistribution");
        choices && choices->isArray()) {
        typologyDistribution.clear();
        for (const geojson::Value& entry : choices->array) {
            SettlementTypologyChoice choice;
            if (!choice.fromJson(entry)) return false;
            typologyDistribution.push_back(std::move(choice));
        }
    }
    return true;
}
