#include "src/world/vegetation/VegetationDensityConfig.hpp"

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

} // namespace

void VegetationDensityConfig::sanitize() {
    globalDensity = clampFinite(globalDensity, 1.0f, 0.0f, 2.0f);
    forestDensity = clampFinite(forestDensity, 1.0f, 0.0f, 2.0f);
    grassDensity = clampFinite(grassDensity, 1.0f, 0.0f, 2.0f);
    clustering = clampFinite(clustering, 0.55f, 0.0f, 1.0f);
    forestPatchScaleMeters =
        clampFinite(forestPatchScaleMeters, 256.0f, 16.0f, 20000.0f);
    environmentalInfluence =
        clampFinite(environmentalInfluence, 1.0f, 0.0f, 1.0f);
    geologicalInfluence =
        clampFinite(geologicalInfluence, 1.0f, 0.0f, 1.0f);
    slopeInfluence = clampFinite(slopeInfluence, 1.0f, 0.0f, 1.0f);
    moistureInfluence = clampFinite(moistureInfluence, 1.0f, 0.0f, 1.0f);
    elevationInfluence = clampFinite(elevationInfluence, 1.0f, 0.0f, 1.0f);
    minimumSpacingMeters =
        clampFinite(minimumSpacingMeters, 0.0f, 0.0f, 500.0f);
    lodDistanceMeters =
        clampFinite(lodDistanceMeters, 512.0f, 0.0f, 10000.0f);
}

void VegetationDensityConfig::fromJson(const geojson::Value& node) {
    if (!node.isObject()) return;
    bool flag = enabled;
    if (documentJsonReadBool(node, "enabled", flag)) enabled = flag;
    readUintField(node, "seed", seed);
    readFloatField(node, "globalDensity", globalDensity);
    readFloatField(node, "forestDensity", forestDensity);
    readFloatField(node, "grassDensity", grassDensity);
    readFloatField(node, "clustering", clustering);
    readFloatField(node, "forestPatchScaleMeters", forestPatchScaleMeters);
    readFloatField(node, "environmentalInfluence", environmentalInfluence);
    readFloatField(node, "geologicalInfluence", geologicalInfluence);
    readFloatField(node, "slopeInfluence", slopeInfluence);
    readFloatField(node, "moistureInfluence", moistureInfluence);
    readFloatField(node, "elevationInfluence", elevationInfluence);
    readFloatField(node, "minimumSpacingMeters", minimumSpacingMeters);
    readFloatField(node, "lodDistanceMeters", lodDistanceMeters);
    readUintField(node, "enabledProfileMask", enabledProfileMask);
    sanitize();
}

geojson::Value VegetationDensityConfig::toJson() const {
    geojson::Value root;
    root.type = geojson::Value::Type::Object;
    setBool(root, "enabled", enabled);
    setNumber(root, "seed", static_cast<double>(seed));
    setNumber(root, "globalDensity", globalDensity);
    setNumber(root, "forestDensity", forestDensity);
    setNumber(root, "grassDensity", grassDensity);
    setNumber(root, "clustering", clustering);
    setNumber(root, "forestPatchScaleMeters", forestPatchScaleMeters);
    setNumber(root, "environmentalInfluence", environmentalInfluence);
    setNumber(root, "geologicalInfluence", geologicalInfluence);
    setNumber(root, "slopeInfluence", slopeInfluence);
    setNumber(root, "moistureInfluence", moistureInfluence);
    setNumber(root, "elevationInfluence", elevationInfluence);
    setNumber(root, "minimumSpacingMeters", minimumSpacingMeters);
    setNumber(root, "lodDistanceMeters", lodDistanceMeters);
    setNumber(root, "enabledProfileMask",
              static_cast<double>(enabledProfileMask));
    return root;
}
