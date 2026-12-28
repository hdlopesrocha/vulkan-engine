#include "src/world/environment/EnvironmentFieldConfig.hpp"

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

void EnvironmentFieldConfig::sanitize() {
    sampleStepMeters = clampFinite(sampleStepMeters, 16.0f, 1.0f, 128.0f);
    exposedRockNormalY =
        clampFinite(exposedRockNormalY, 0.84f, 0.05f, 0.97f);
    soilNormalY = clampFinite(soilNormalY, 0.94f, 0.06f, 0.999f);
    if (soilNormalY < exposedRockNormalY + 0.01f)
        soilNormalY = std::min(0.999f, exposedRockNormalY + 0.01f);
    maxSoilDepthMeters =
        clampFinite(maxSoilDepthMeters, 2.5f, 0.1f, 10.0f);
    sandBandMeters = clampFinite(sandBandMeters, 8.0f, 0.0f, 256.0f);
    gravelBandMeters = clampFinite(gravelBandMeters, 3.0f, 0.0f, 256.0f);
    alluvialBandMeters =
        clampFinite(alluvialBandMeters, 14.0f, 0.0f, 256.0f);
    curvatureReferencePerMeter =
        clampFinite(curvatureReferencePerMeter, 0.002f, 1.0e-5f, 1.0f);
    beddingDipDegrees =
        clampFinite(beddingDipDegrees, 0.0f, -80.0f, 80.0f);
    float azimuth = finiteOr(beddingAzimuthDegrees, 0.0f);
    azimuth = std::remainder(azimuth, 360.0f);
    if (azimuth < -180.0f) azimuth += 360.0f;
    if (azimuth > 180.0f) azimuth -= 360.0f;
    beddingAzimuthDegrees = azimuth;
    strataThicknessMeters =
        clampFinite(strataThicknessMeters, 24.0f, 2.0f, 256.0f);
    cacheCapacity = std::min<std::uint32_t>(cacheCapacity, 65536u);
    formation.sanitize();
}

void EnvironmentFieldConfig::fromJson(const geojson::Value& node) {
    if (!node.isObject()) return;
    bool flag = enabled;
    if (documentJsonReadBool(node, "enabled", flag)) enabled = flag;
    readUintField(node, "seed", seed);
    readFloatField(node, "sampleStepMeters", sampleStepMeters);
    readFloatField(node, "exposedRockNormalY", exposedRockNormalY);
    readFloatField(node, "soilNormalY", soilNormalY);
    readFloatField(node, "maxSoilDepthMeters", maxSoilDepthMeters);
    readFloatField(node, "sandBandMeters", sandBandMeters);
    readFloatField(node, "gravelBandMeters", gravelBandMeters);
    readFloatField(node, "alluvialBandMeters", alluvialBandMeters);
    readFloatField(node, "curvatureReferencePerMeter",
                   curvatureReferencePerMeter);
    readFloatField(node, "beddingDipDegrees", beddingDipDegrees);
    readFloatField(node, "beddingAzimuthDegrees", beddingAzimuthDegrees);
    readFloatField(node, "strataThicknessMeters", strataThicknessMeters);
    readUintField(node, "cacheCapacity", cacheCapacity);
    if (const geojson::Value* formationNode =
            node.find("geologicalFormation");
        formationNode && formationNode->isObject()) {
        formation.fromJson(*formationNode);
    }
    sanitize();
}

geojson::Value EnvironmentFieldConfig::toJson() const {
    geojson::Value root;
    root.type = geojson::Value::Type::Object;
    setBool(root, "enabled", enabled);
    setNumber(root, "seed", static_cast<double>(seed));
    setNumber(root, "sampleStepMeters", sampleStepMeters);
    setNumber(root, "exposedRockNormalY", exposedRockNormalY);
    setNumber(root, "soilNormalY", soilNormalY);
    setNumber(root, "maxSoilDepthMeters", maxSoilDepthMeters);
    setNumber(root, "sandBandMeters", sandBandMeters);
    setNumber(root, "gravelBandMeters", gravelBandMeters);
    setNumber(root, "alluvialBandMeters", alluvialBandMeters);
    setNumber(root, "curvatureReferencePerMeter", curvatureReferencePerMeter);
    setNumber(root, "beddingDipDegrees", beddingDipDegrees);
    setNumber(root, "beddingAzimuthDegrees", beddingAzimuthDegrees);
    setNumber(root, "strataThicknessMeters", strataThicknessMeters);
    setNumber(root, "cacheCapacity", static_cast<double>(cacheCapacity));
    documentJsonSetMember(root, "geologicalFormation", formation.toJson());
    return root;
}
