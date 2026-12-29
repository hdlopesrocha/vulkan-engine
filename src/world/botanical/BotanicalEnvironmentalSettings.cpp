#include "src/world/botanical/BotanicalEnvironmentalSettings.hpp"

#include <algorithm>
#include <cmath>
#include <initializer_list>

#include "src/core/io/DocumentJson.hpp"

namespace {
geojson::Value jobject() {
    geojson::Value v;
    v.type = geojson::Value::Type::Object;
    return v;
}
geojson::Value jnum(double n) {
    geojson::Value v;
    v.type = geojson::Value::Type::Number;
    v.number = n;
    return v;
}
bool readF(const geojson::Value& node, const char* key, float& out,
           std::string* error) {
    const geojson::Value* v = documentJsonMember(node, key);
    if (!v) return true;
    if (!documentJsonIsFiniteNumber(*v)) {
        if (error) *error = std::string("env settings.") + key + " must be finite";
        return false;
    }
    out = static_cast<float>(v->number);
    return true;
}
} // namespace

bool BotanicalEnvironmentalSettings::validate(std::string* error) const {
    auto fail = [&](const char* msg) {
        if (error) *error = msg;
        return false;
    };
    for (float v : {sizeMeters, baseElevationMeters, reliefMeters,
                    waterLevelMeters, baseTemperatureC, temperatureGradientX,
                    temperatureGradientZ, elevationLapseCPerKm,
                    basePrecipitationMm, orographicPrecipitation,
                    prevailingWindDirectionDeg, windSpeedMps,
                    weatherIntensity, baseSoilMoisture, baseSoilDepth,
                    baseRockCoverage, moistureDiffusion, riverThreshold,
                    waterProximityRangeMeters, seasonProgress}) {
        if (!std::isfinite(v)) return fail("environment settings non-finite");
    }
    if (sizeMeters <= 10.0f || reliefMeters < 1.0f || basePrecipitationMm < 0.0f ||
        baseSoilDepth <= 0.0f || baseSoilMoisture < 0.0f ||
        baseSoilMoisture > 1.0f || baseRockCoverage < 0.0f ||
        baseRockCoverage > 1.0f || weatherIntensity < 0.0f ||
        weatherIntensity > 1.0f || moistureDiffusion < 0.0f ||
        moistureDiffusion > 1.0f || riverThreshold < 0.0f ||
        riverThreshold > 1.0f || seasonProgress < 0.0f ||
        seasonProgress >= 1.0f || windSpeedMps < 0.0f ||
        waterProximityRangeMeters <= 0.0f)
        return fail("environment setting out of range");
    return true;
}

geojson::Value BotanicalEnvironmentalSettings::toJson() const {
    geojson::Value o = jobject();
    documentJsonSetMember(o, "sizeMeters", jnum(sizeMeters));
    documentJsonSetMember(o, "seed", jnum(seed));
    auto f = [&](const char* k, float v) { documentJsonSetMember(o, k, jnum(v)); };
    f("baseElevationMeters", baseElevationMeters);
    f("reliefMeters", reliefMeters); f("waterLevelMeters", waterLevelMeters);
    f("baseTemperatureC", baseTemperatureC);
    f("temperatureGradientX", temperatureGradientX);
    f("temperatureGradientZ", temperatureGradientZ);
    f("elevationLapseCPerKm", elevationLapseCPerKm);
    f("basePrecipitationMm", basePrecipitationMm);
    f("orographicPrecipitation", orographicPrecipitation);
    f("prevailingWindDirectionDeg", prevailingWindDirectionDeg);
    f("windSpeedMps", windSpeedMps);
    f("weatherIntensity", weatherIntensity);
    f("baseSoilMoisture", baseSoilMoisture);
    f("baseSoilDepth", baseSoilDepth);
    f("baseRockCoverage", baseRockCoverage);
    f("moistureDiffusion", moistureDiffusion);
    f("riverThreshold", riverThreshold);
    f("waterProximityRangeMeters", waterProximityRangeMeters);
    f("seasonProgress", seasonProgress);
    return o;
}

bool BotanicalEnvironmentalSettings::fromJson(const geojson::Value& node,
                                              std::string* error) {
    if (node.type != geojson::Value::Type::Object) {
        if (error) *error = "environment settings must be an object";
        return false;
    }
    double seedValue = seed;
    if (documentJsonReadNumber(node, "seed", seedValue) &&
        std::isfinite(seedValue) && seedValue >= 0.0)
        seed = static_cast<std::uint32_t>(seedValue);
    return readF(node, "sizeMeters", sizeMeters, error) &&
           readF(node, "baseElevationMeters", baseElevationMeters, error) &&
           readF(node, "reliefMeters", reliefMeters, error) &&
           readF(node, "waterLevelMeters", waterLevelMeters, error) &&
           readF(node, "baseTemperatureC", baseTemperatureC, error) &&
           readF(node, "temperatureGradientX", temperatureGradientX, error) &&
           readF(node, "temperatureGradientZ", temperatureGradientZ, error) &&
           readF(node, "elevationLapseCPerKm", elevationLapseCPerKm, error) &&
           readF(node, "basePrecipitationMm", basePrecipitationMm, error) &&
           readF(node, "orographicPrecipitation", orographicPrecipitation, error) &&
           readF(node, "prevailingWindDirectionDeg",
                 prevailingWindDirectionDeg, error) &&
           readF(node, "windSpeedMps", windSpeedMps, error) &&
           readF(node, "weatherIntensity", weatherIntensity, error) &&
           readF(node, "baseSoilMoisture", baseSoilMoisture, error) &&
           readF(node, "baseSoilDepth", baseSoilDepth, error) &&
           readF(node, "baseRockCoverage", baseRockCoverage, error) &&
           readF(node, "moistureDiffusion", moistureDiffusion, error) &&
           readF(node, "riverThreshold", riverThreshold, error) &&
           readF(node, "waterProximityRangeMeters",
                 waterProximityRangeMeters, error) &&
           readF(node, "seasonProgress", seasonProgress, error) &&
           validate(error);
}
