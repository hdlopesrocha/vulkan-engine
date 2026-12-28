#include "src/world/climate/ClimateConfig.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "src/core/io/DocumentJson.hpp"

namespace {
float finiteOr(float value, float fallback) {
    return std::isfinite(value) ? value : fallback;
}

float clampFinite(float value, float fallback, float lo, float hi) {
    return std::clamp(finiteOr(value, fallback), lo, hi);
}

void setNumber(geojson::Value& object, const char* key, double value) {
    geojson::Value number;
    number.type = geojson::Value::Type::Number;
    number.number = value;
    documentJsonSetMember(object, key, std::move(number));
}

void setBool(geojson::Value& object, const char* key, bool value) {
    geojson::Value flag;
    flag.type = geojson::Value::Type::Bool;
    flag.boolean = value;
    documentJsonSetMember(object, key, std::move(flag));
}

void setString(geojson::Value& object, const char* key, const char* value) {
    geojson::Value text;
    text.type = geojson::Value::Type::String;
    text.string = value;
    documentJsonSetMember(object, key, std::move(text));
}

void readFloatField(const geojson::Value& object, const char* key,
                    float& field) {
    double value = 0.0;
    if (documentJsonReadNumber(object, key, value))
        field = static_cast<float>(value);
}

void readUintField(const geojson::Value& object, const char* key,
                   std::uint32_t& field) {
    double value = 0.0;
    if (documentJsonReadNumber(object, key, value) && value >= 0.0 &&
        value < 4294967296.0) {
        field = static_cast<std::uint32_t>(std::llround(value));
    }
}

float normalizeDegrees(float deg) {
    float out = std::fmod(deg, 360.0f);
    if (out < 0.0f) out += 360.0f;
    return out;
}
} // namespace

float ClimateConfig::seasonPosition() const {
    const int index = std::clamp(static_cast<int>(season), 0,
                                 kClimateSeasonCount - 1);
    return wrapClimateSeasonPosition(static_cast<float>(index) +
                                     std::clamp(seasonTransition, 0.0f, 1.0f));
}

void ClimateConfig::sanitize() {
    const int presetIndex = static_cast<int>(preset);
    if (presetIndex < 0 || presetIndex >= kClimatePresetCount)
        preset = ClimatePreset::Temperate;
    resolutionMeters = clampFinite(resolutionMeters, 64.0f, 8.0f, 512.0f);
    latitudeDegrees =
        clampFinite(latitudeDegrees, 45.0f, -90.0f, 90.0f);
    baseTemperatureC =
        clampFinite(baseTemperatureC, 12.0f, -80.0f, 80.0f);
    seasonalTemperatureAmplitudeC =
        clampFinite(seasonalTemperatureAmplitudeC, 10.0f, 0.0f, 45.0f);
    temperatureOffsetC =
        clampFinite(temperatureOffsetC, 0.0f, -30.0f, 30.0f);
    lapseRateCPerKm =
        clampFinite(lapseRateCPerKm, 6.5f, 0.0f, 20.0f);
    precipitationMmPerYear =
        clampFinite(precipitationMmPerYear, 950.0f, 0.0f, 10000.0f);
    precipitationIntensity =
        clampFinite(precipitationIntensity, 1.0f, 0.0f, 4.0f);
    orographicStrength =
        clampFinite(orographicStrength, 1.0f, 0.0f, 3.0f);
    rainShadowStrength =
        clampFinite(rainShadowStrength, 0.75f, 0.0f, 2.0f);
    elevationPrecipitationGain =
        clampFinite(elevationPrecipitationGain, 0.25f, -0.5f, 2.0f);
    regionalMoisture =
        clampFinite(regionalMoisture, 0.58f, 0.0f, 1.0f);
    humidityBaseline =
        clampFinite(humidityBaseline, 0.65f, 0.0f, 1.0f);
    seasonalPrecipitationAmplitude =
        clampFinite(seasonalPrecipitationAmplitude, 0.20f, 0.0f, 0.9f);
    prevailingWindDirectionDeg =
        normalizeDegrees(clampFinite(prevailingWindDirectionDeg, 250.0f,
                                     -100000.0f, 100000.0f));
    windIntensity = clampFinite(windIntensity, 6.0f, 0.0f, 60.0f);
    gustStrength = clampFinite(gustStrength, 0.35f, 0.0f, 2.0f);
    windShelterStrength =
        clampFinite(windShelterStrength, 0.65f, 0.0f, 1.0f);
    cloudCoverage = clampFinite(cloudCoverage, 0.45f, 0.0f, 1.0f);
    solarExposureStrength =
        clampFinite(solarExposureStrength, 0.60f, 0.0f, 1.5f);
    waterMoistureInfluence =
        clampFinite(waterMoistureInfluence, 0.35f, 0.0f, 1.0f);
    snowAccumulation =
        clampFinite(snowAccumulation, 1.0f, 0.0f, 3.0f);
    snowMelt = clampFinite(snowMelt, 1.0f, 0.0f, 4.0f);
    snowlineOffsetMeters =
        clampFinite(snowlineOffsetMeters, 0.0f, -4000.0f, 4000.0f);
    hydrologyInfluence =
        clampFinite(hydrologyInfluence, 0.65f, 0.0f, 1.0f);
    const int seasonIndex = static_cast<int>(season);
    if (seasonIndex < 0 || seasonIndex >= kClimateSeasonCount)
        season = ClimateSeason::Summer;
    seasonTransition = clampFinite(seasonTransition, 0.0f, 0.0f, 1.0f);
    const int weatherIndex = static_cast<int>(weatherState);
    if (weatherIndex < 0 || weatherIndex >= kClimateWeatherStateCount)
        weatherState = ClimateWeatherState::Clear;
    weatherTransitionSeconds =
        clampFinite(weatherTransitionSeconds, 2.5f, 0.0f, 60.0f);
}

void ClimateConfig::fromJson(const geojson::Value& node) {
    if (!node.isObject()) return;
    bool flag = enabled;
    if (documentJsonReadBool(node, "enabled", flag)) enabled = flag;
    readUintField(node, "seed", seed);
    std::string name;
    if (documentJsonReadString(node, "preset", name))
        preset = climatePresetFromName(name.c_str());
    readFloatField(node, "resolutionMeters", resolutionMeters);
    readFloatField(node, "latitudeDegrees", latitudeDegrees);
    readFloatField(node, "baseTemperatureC", baseTemperatureC);
    readFloatField(node, "seasonalTemperatureAmplitudeC",
                   seasonalTemperatureAmplitudeC);
    readFloatField(node, "temperatureOffsetC", temperatureOffsetC);
    readFloatField(node, "lapseRateCPerKm", lapseRateCPerKm);
    readFloatField(node, "precipitationMmPerYear", precipitationMmPerYear);
    readFloatField(node, "precipitationIntensity", precipitationIntensity);
    readFloatField(node, "orographicStrength", orographicStrength);
    readFloatField(node, "rainShadowStrength", rainShadowStrength);
    readFloatField(node, "elevationPrecipitationGain",
                   elevationPrecipitationGain);
    readFloatField(node, "regionalMoisture", regionalMoisture);
    readFloatField(node, "humidityBaseline", humidityBaseline);
    readFloatField(node, "seasonalPrecipitationAmplitude",
                   seasonalPrecipitationAmplitude);
    readFloatField(node, "prevailingWindDirectionDeg",
                   prevailingWindDirectionDeg);
    readFloatField(node, "windIntensity", windIntensity);
    readFloatField(node, "gustStrength", gustStrength);
    readFloatField(node, "windShelterStrength", windShelterStrength);
    readFloatField(node, "cloudCoverage", cloudCoverage);
    readFloatField(node, "solarExposureStrength", solarExposureStrength);
    readFloatField(node, "waterMoistureInfluence", waterMoistureInfluence);
    readFloatField(node, "snowAccumulation", snowAccumulation);
    readFloatField(node, "snowMelt", snowMelt);
    readFloatField(node, "snowlineOffsetMeters", snowlineOffsetMeters);
    readFloatField(node, "hydrologyInfluence", hydrologyInfluence);
    if (documentJsonReadString(node, "season", name))
        season = climateSeasonFromName(name.c_str());
    readFloatField(node, "seasonTransition", seasonTransition);
    if (documentJsonReadString(node, "weatherState", name))
        weatherState = climateWeatherStateFromName(name.c_str());
    readFloatField(node, "weatherTransitionSeconds", weatherTransitionSeconds);
    sanitize();
}

geojson::Value ClimateConfig::toJson() const {
    geojson::Value root;
    root.type = geojson::Value::Type::Object;
    setBool(root, "enabled", enabled);
    setNumber(root, "seed", static_cast<double>(seed));
    setString(root, "preset", climatePresetName(preset));
    setNumber(root, "resolutionMeters", resolutionMeters);
    setNumber(root, "latitudeDegrees", latitudeDegrees);
    setNumber(root, "baseTemperatureC", baseTemperatureC);
    setNumber(root, "seasonalTemperatureAmplitudeC",
              seasonalTemperatureAmplitudeC);
    setNumber(root, "temperatureOffsetC", temperatureOffsetC);
    setNumber(root, "lapseRateCPerKm", lapseRateCPerKm);
    setNumber(root, "precipitationMmPerYear", precipitationMmPerYear);
    setNumber(root, "precipitationIntensity", precipitationIntensity);
    setNumber(root, "orographicStrength", orographicStrength);
    setNumber(root, "rainShadowStrength", rainShadowStrength);
    setNumber(root, "elevationPrecipitationGain",
              elevationPrecipitationGain);
    setNumber(root, "regionalMoisture", regionalMoisture);
    setNumber(root, "humidityBaseline", humidityBaseline);
    setNumber(root, "seasonalPrecipitationAmplitude",
              seasonalPrecipitationAmplitude);
    setNumber(root, "prevailingWindDirectionDeg", prevailingWindDirectionDeg);
    setNumber(root, "windIntensity", windIntensity);
    setNumber(root, "gustStrength", gustStrength);
    setNumber(root, "windShelterStrength", windShelterStrength);
    setNumber(root, "cloudCoverage", cloudCoverage);
    setNumber(root, "solarExposureStrength", solarExposureStrength);
    setNumber(root, "waterMoistureInfluence", waterMoistureInfluence);
    setNumber(root, "snowAccumulation", snowAccumulation);
    setNumber(root, "snowMelt", snowMelt);
    setNumber(root, "snowlineOffsetMeters", snowlineOffsetMeters);
    setNumber(root, "hydrologyInfluence", hydrologyInfluence);
    setString(root, "season", climateSeasonName(season));
    setNumber(root, "seasonTransition", seasonTransition);
    setString(root, "weatherState", climateWeatherStateName(weatherState));
    setNumber(root, "weatherTransitionSeconds", weatherTransitionSeconds);
    return root;
}
