#include "src/world/botanical/BotanicalEnvironmentalRegionSummary.hpp"

#include <cmath>

#include "src/core/io/DocumentJson.hpp"
#include "src/world/botanical/BotanicalClimateWeights.hpp"

namespace {
geojson::Value jnum(double n) {
    geojson::Value v;
    v.type = geojson::Value::Type::Number;
    v.number = n;
    return v;
}
float readFloat(const geojson::Value& node, const char* key, float fallback) {
    double value = fallback;
    if (documentJsonReadNumber(node, key, value) && std::isfinite(value))
        return static_cast<float>(value);
    return fallback;
}
} // namespace

geojson::Value BotanicalEnvironmentalRegionSummary::toJson() const {
    geojson::Value o;
    o.type = geojson::Value::Type::Object;
    auto set = [&](const char* key, double value) {
        documentJsonSetMember(o, key, jnum(value));
    };
    geojson::Value formatValue;
    formatValue.type = geojson::Value::Type::String;
    formatValue.string = "vulkan-botanical-region-summary-v1";
    documentJsonSetMember(o, "format", formatValue);
    auto flag = [&]() {
        geojson::Value v;
        v.type = geojson::Value::Type::Bool;
        v.boolean = valid;
        return v;
    };
    documentJsonSetMember(o, "valid", flag());
    set("minX", minX);
    set("minZ", minZ);
    set("maxX", maxX);
    set("maxZ", maxZ);
    set("seasonProgress", seasonProgress);
    set("sampleCount", sampleCount);
    set("dominantWatershedId", dominantWatershedId);
    set("meanElevationMeters", meanElevationMeters);
    set("meanTemperatureC", meanTemperatureC);
    set("meanPrecipitationMmPerYear", meanPrecipitationMmPerYear);
    set("meanHumidity", meanHumidity);
    set("meanSoilMoisture", meanSoilMoisture);
    set("meanRunoff", meanRunoff);
    set("meanFlowAccumulation", meanFlowAccumulation);
    set("meanVegetationSuitability", meanVegetationSuitability);
    set("maxDroughtStress", maxDroughtStress);
    set("maxFloodStress", maxFloodStress);
    set("dominantClimate", static_cast<double>(dominantClimate));
    set("dominantSoil", static_cast<double>(dominantSoil));
    return o;
}

bool BotanicalEnvironmentalRegionSummary::fromJson(const geojson::Value& node,
                                                   std::string* error) {
    if (node.type != geojson::Value::Type::Object) {
        if (error) *error = "region summary must be an object";
        return false;
    }
    const geojson::Value* format = documentJsonMember(node, "format");
    if (format) {
        if (format->type != geojson::Value::Type::String ||
            format->string != "vulkan-botanical-region-summary-v1") {
            if (error) *error = "unsupported region summary format";
            return false;
        }
    }
    if (const geojson::Value* v = documentJsonMember(node, "valid")) {
        if (v->type != geojson::Value::Type::Bool) {
            if (error) *error = "region summary.valid must be boolean";
            return false;
        }
        valid = v->boolean;
    }
    minX = readFloat(node, "minX", minX);
    minZ = readFloat(node, "minZ", minZ);
    maxX = readFloat(node, "maxX", maxX);
    maxZ = readFloat(node, "maxZ", maxZ);
    seasonProgress = readFloat(node, "seasonProgress", seasonProgress);
    meanElevationMeters = readFloat(node, "meanElevationMeters", meanElevationMeters);
    meanTemperatureC = readFloat(node, "meanTemperatureC", meanTemperatureC);
    meanPrecipitationMmPerYear =
        readFloat(node, "meanPrecipitationMmPerYear", meanPrecipitationMmPerYear);
    meanHumidity = readFloat(node, "meanHumidity", meanHumidity);
    meanSoilMoisture = readFloat(node, "meanSoilMoisture", meanSoilMoisture);
    meanRunoff = readFloat(node, "meanRunoff", meanRunoff);
    meanFlowAccumulation =
        readFloat(node, "meanFlowAccumulation", meanFlowAccumulation);
    meanVegetationSuitability =
        readFloat(node, "meanVegetationSuitability", meanVegetationSuitability);
    maxDroughtStress = readFloat(node, "maxDroughtStress", maxDroughtStress);
    maxFloodStress = readFloat(node, "maxFloodStress", maxFloodStress);
    double v = static_cast<double>(dominantClimate);
    if (documentJsonReadNumber(node, "dominantClimate", v) &&
        v >= 0.0 && v < static_cast<double>(BotanicalClimateZone::Count))
        dominantClimate = static_cast<BotanicalClimateZone>(v);
    v = static_cast<double>(dominantSoil);
    if (documentJsonReadNumber(node, "dominantSoil", v) &&
        v >= 0.0 && v < static_cast<double>(BotanicalSoilType::Count))
        dominantSoil = static_cast<BotanicalSoilType>(v);
    double count = sampleCount;
    if (documentJsonReadNumber(node, "sampleCount", count) && count >= 0.0)
        sampleCount = static_cast<std::uint32_t>(count);
    double watershed = dominantWatershedId;
    if (documentJsonReadNumber(node, "dominantWatershedId", watershed) &&
        watershed >= 0.0)
        dominantWatershedId = static_cast<std::uint32_t>(watershed);
    if (!std::isfinite(minX) || !std::isfinite(minZ) ||
        !std::isfinite(maxX) || !std::isfinite(maxZ) || maxX < minX ||
        maxZ < minZ || seasonProgress < 0.0f || seasonProgress >= 1.0f) {
        if (error) *error = "region summary bounds invalid";
        return false;
    }
    return true;
}
