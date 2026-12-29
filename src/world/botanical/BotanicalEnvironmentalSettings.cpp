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
                    waterLevelMeters, latitudeDegrees, baseTemperatureC,
                    temperatureGradientX, temperatureGradientZ,
                    elevationLapseCPerKm, seasonalTemperatureAmplitudeC,
                    summerPeakSeason, basePrecipitationMm,
                    seasonalPrecipitationAmplitude, wetSeasonPeak,
                    seasonalMoistureAmplitude, orographicPrecipitation,
                    regionalReliefDistanceMeters, prevailingWindDirectionDeg,
                    windSpeedMps, weatherIntensity, baseHumidity,
                    evaporationStrength, baseSoilMoisture, baseSoilDepth,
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
        waterProximityRangeMeters <= 0.0f || latitudeDegrees < -90.0f ||
        latitudeDegrees > 90.0f || baseHumidity < 0.0f ||
        baseHumidity > 1.0f || evaporationStrength < 0.0f ||
        evaporationStrength > 1.5f || seasonalTemperatureAmplitudeC < 0.0f ||
        seasonalTemperatureAmplitudeC > 30.0f ||
        seasonalPrecipitationAmplitude < 0.0f ||
        seasonalPrecipitationAmplitude > 0.85f ||
        seasonalMoistureAmplitude < 0.0f ||
        seasonalMoistureAmplitude > 0.8f || summerPeakSeason < 0.0f ||
        summerPeakSeason >= 1.0f || wetSeasonPeak < 0.0f ||
        wetSeasonPeak >= 1.0f || regionalReliefDistanceMeters <= 10.0f ||
        static_cast<unsigned char>(baseSoilType) >=
            static_cast<unsigned char>(BotanicalSoilType::Count))
        return fail("environment setting out of range");
    return true;
}

geojson::Value BotanicalEnvironmentalSettings::toJson() const {
    geojson::Value o = jobject();
    documentJsonSetMember(o, "sizeMeters", jnum(sizeMeters));
    documentJsonSetMember(o, "seed", jnum(seed));
    auto f = [&](const char* k, float v) { documentJsonSetMember(o, k, jnum(v)); };
    f("baseElevationMeters", baseElevationMeters);
    f("reliefMeters", reliefMeters);
    f("waterLevelMeters", waterLevelMeters);
    f("latitudeDegrees", latitudeDegrees);
    f("baseTemperatureC", baseTemperatureC);
    f("temperatureGradientX", temperatureGradientX);
    f("temperatureGradientZ", temperatureGradientZ);
    f("elevationLapseCPerKm", elevationLapseCPerKm);
    f("seasonalTemperatureAmplitudeC", seasonalTemperatureAmplitudeC);
    f("summerPeakSeason", summerPeakSeason);
    f("basePrecipitationMm", basePrecipitationMm);
    f("seasonalPrecipitationAmplitude", seasonalPrecipitationAmplitude);
    f("wetSeasonPeak", wetSeasonPeak);
    f("seasonalMoistureAmplitude", seasonalMoistureAmplitude);
    f("orographicPrecipitation", orographicPrecipitation);
    f("regionalReliefDistanceMeters", regionalReliefDistanceMeters);
    f("prevailingWindDirectionDeg", prevailingWindDirectionDeg);
    f("windSpeedMps", windSpeedMps);
    f("weatherIntensity", weatherIntensity);
    f("baseHumidity", baseHumidity);
    f("evaporationStrength", evaporationStrength);
    documentJsonSetMember(o, "baseSoilType",
                          jnum(static_cast<double>(baseSoilType)));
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
    double soilValue = static_cast<double>(baseSoilType);
    if (documentJsonReadNumber(node, "baseSoilType", soilValue)) {
        if (!std::isfinite(soilValue) || soilValue < 0.0 ||
            soilValue >= static_cast<double>(BotanicalSoilType::Count)) {
            if (error) *error = "env settings.baseSoilType must be a valid soil type";
            return false;
        }
        baseSoilType = static_cast<BotanicalSoilType>(soilValue);
    }
    return readF(node, "sizeMeters", sizeMeters, error) &&
           readF(node, "baseElevationMeters", baseElevationMeters, error) &&
           readF(node, "reliefMeters", reliefMeters, error) &&
           readF(node, "waterLevelMeters", waterLevelMeters, error) &&
           readF(node, "latitudeDegrees", latitudeDegrees, error) &&
           readF(node, "baseTemperatureC", baseTemperatureC, error) &&
           readF(node, "temperatureGradientX", temperatureGradientX, error) &&
           readF(node, "temperatureGradientZ", temperatureGradientZ, error) &&
           readF(node, "elevationLapseCPerKm", elevationLapseCPerKm, error) &&
           readF(node, "seasonalTemperatureAmplitudeC",
                 seasonalTemperatureAmplitudeC, error) &&
           readF(node, "summerPeakSeason", summerPeakSeason, error) &&
           readF(node, "basePrecipitationMm", basePrecipitationMm, error) &&
           readF(node, "seasonalPrecipitationAmplitude",
                 seasonalPrecipitationAmplitude, error) &&
           readF(node, "wetSeasonPeak", wetSeasonPeak, error) &&
           readF(node, "seasonalMoistureAmplitude", seasonalMoistureAmplitude,
                 error) &&
           readF(node, "orographicPrecipitation", orographicPrecipitation, error) &&
           readF(node, "regionalReliefDistanceMeters",
                 regionalReliefDistanceMeters, error) &&
           readF(node, "prevailingWindDirectionDeg",
                 prevailingWindDirectionDeg, error) &&
           readF(node, "windSpeedMps", windSpeedMps, error) &&
           readF(node, "weatherIntensity", weatherIntensity, error) &&
           readF(node, "baseHumidity", baseHumidity, error) &&
           readF(node, "evaporationStrength", evaporationStrength, error) &&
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
