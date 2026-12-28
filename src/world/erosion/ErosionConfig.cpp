#include "src/world/erosion/ErosionConfig.hpp"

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
void readFloatField(const geojson::Value& object, const char* key, float& field) {
    double value = 0.0;
    if (documentJsonReadNumber(object, key, value))
        field = static_cast<float>(value);
}
void readIntField(const geojson::Value& object, const char* key, int& field) {
    double value = 0.0;
    if (documentJsonReadNumber(object, key, value))
        field = static_cast<int>(std::llround(value));
}
void readUintField(const geojson::Value& object, const char* key, std::uint32_t& field) {
    double value = 0.0;
    if (documentJsonReadNumber(object, key, value) && value >= 0.0 &&
        value < 4294967296.0) {
        field = static_cast<std::uint32_t>(std::llround(value));
    }
}
void readBoolField(const geojson::Value& object, const char* key, bool& field) {
    bool value = field;
    if (documentJsonReadBool(object, key, value)) field = value;
}
} // namespace

void ErosionConfig::sanitize() {
    resolutionMeters = clampFinite(resolutionMeters, 64.0f, 8.0f, 512.0f);
    iterations = std::clamp(iterations, 1, 64);
    regionMinX = clampFinite(regionMinX, -4096.0f, -1000000.0f, 1000000.0f);
    regionMaxX = clampFinite(regionMaxX, 4096.0f, -1000000.0f, 1000000.0f);
    regionMinZ = clampFinite(regionMinZ, -4096.0f, -1000000.0f, 1000000.0f);
    regionMaxZ = clampFinite(regionMaxZ, 4096.0f, -1000000.0f, 1000000.0f);
    if (regionMaxX < regionMinX + 1.0f) regionMaxX = regionMinX + 1.0f;
    if (regionMaxZ < regionMinZ + 1.0f) regionMaxZ = regionMinZ + 1.0f;
    erosionIntensity = clampFinite(erosionIntensity, 1.0f, 0.0f, 4.0f);
    simulationScale = clampFinite(simulationScale, 1.0f, 0.05f, 4.0f);
    hydraulicStrength = clampFinite(hydraulicStrength, 1.0f, 0.0f, 4.0f);
    thermalStrength = clampFinite(thermalStrength, 0.6f, 0.0f, 4.0f);
    weatheringStrength = clampFinite(weatheringStrength, 0.5f, 0.0f, 4.0f);
    sedimentTransportCapacity =
        clampFinite(sedimentTransportCapacity, 1.0f, 0.0f, 4.0f);
    depositionStrength = clampFinite(depositionStrength, 0.8f, 0.0f, 2.0f);
    geologicalResistance = clampFinite(geologicalResistance, 0.65f, 0.0f, 1.0f);
    slopeStabilityThreshold =
        clampFinite(slopeStabilityThreshold, 0.85f, 0.05f, 5.0f);
    maxErosionDepthMeters =
        clampFinite(maxErosionDepthMeters, 12.0f, 0.0f, 200.0f);
    maxDepositionHeightMeters =
        clampFinite(maxDepositionHeightMeters, 8.0f, 0.0f, 200.0f);
}

void ErosionConfig::fromJson(const geojson::Value& node) {
    if (!node.isObject()) return;
    readBoolField(node, "enabled", enabled);
    readUintField(node, "seed", seed);
    readFloatField(node, "resolutionMeters", resolutionMeters);
    readIntField(node, "iterations", iterations);
    readBoolField(node, "hydraulicErosion", hydraulicErosion);
    readBoolField(node, "thermalErosion", thermalErosion);
    readBoolField(node, "geologicalWeathering", geologicalWeathering);
    readBoolField(node, "multiScale", multiScale);
    readBoolField(node, "recalculateHydrology", recalculateHydrology);
    readBoolField(node, "regionBoundsEnabled", regionBoundsEnabled);
    readFloatField(node, "regionMinX", regionMinX);
    readFloatField(node, "regionMinZ", regionMinZ);
    readFloatField(node, "regionMaxX", regionMaxX);
    readFloatField(node, "regionMaxZ", regionMaxZ);
    readFloatField(node, "erosionIntensity", erosionIntensity);
    readFloatField(node, "simulationScale", simulationScale);
    readFloatField(node, "hydraulicStrength", hydraulicStrength);
    readFloatField(node, "thermalStrength", thermalStrength);
    readFloatField(node, "weatheringStrength", weatheringStrength);
    readFloatField(node, "sedimentTransportCapacity", sedimentTransportCapacity);
    readFloatField(node, "depositionStrength", depositionStrength);
    readFloatField(node, "geologicalResistance", geologicalResistance);
    readFloatField(node, "slopeStabilityThreshold", slopeStabilityThreshold);
    readFloatField(node, "maxErosionDepthMeters", maxErosionDepthMeters);
    readFloatField(node, "maxDepositionHeightMeters", maxDepositionHeightMeters);
    sanitize();
}

geojson::Value ErosionConfig::toJson() const {
    geojson::Value root;
    root.type = geojson::Value::Type::Object;
    setBool(root, "enabled", enabled);
    setNumber(root, "seed", static_cast<double>(seed));
    setNumber(root, "resolutionMeters", resolutionMeters);
    setNumber(root, "iterations", iterations);
    setBool(root, "hydraulicErosion", hydraulicErosion);
    setBool(root, "thermalErosion", thermalErosion);
    setBool(root, "geologicalWeathering", geologicalWeathering);
    setBool(root, "multiScale", multiScale);
    setBool(root, "recalculateHydrology", recalculateHydrology);
    setBool(root, "regionBoundsEnabled", regionBoundsEnabled);
    setNumber(root, "regionMinX", regionMinX);
    setNumber(root, "regionMinZ", regionMinZ);
    setNumber(root, "regionMaxX", regionMaxX);
    setNumber(root, "regionMaxZ", regionMaxZ);
    setNumber(root, "erosionIntensity", erosionIntensity);
    setNumber(root, "simulationScale", simulationScale);
    setNumber(root, "hydraulicStrength", hydraulicStrength);
    setNumber(root, "thermalStrength", thermalStrength);
    setNumber(root, "weatheringStrength", weatheringStrength);
    setNumber(root, "sedimentTransportCapacity", sedimentTransportCapacity);
    setNumber(root, "depositionStrength", depositionStrength);
    setNumber(root, "geologicalResistance", geologicalResistance);
    setNumber(root, "slopeStabilityThreshold", slopeStabilityThreshold);
    setNumber(root, "maxErosionDepthMeters", maxErosionDepthMeters);
    setNumber(root, "maxDepositionHeightMeters", maxDepositionHeightMeters);
    return root;
}
