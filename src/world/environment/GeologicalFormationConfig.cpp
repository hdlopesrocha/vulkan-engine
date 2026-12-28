#include "src/world/environment/GeologicalFormationConfig.hpp"

#include <algorithm>
#include <cmath>
#include <string>

#include "src/core/io/DocumentJson.hpp"

namespace {

float finiteOr(float value, float fallback) {
    return std::isfinite(value) ? value : fallback;
}

float clampFinite(float value, float fallback, float lo, float hi) {
    return std::clamp(finiteOr(value, fallback), lo, hi);
}

void readFloatField(const geojson::Value& object, const char* key,
                    float& field) {
    double value = 0.0;
    if (documentJsonReadNumber(object, key, value))
        field = static_cast<float>(value);
}

void readIntField(const geojson::Value& object, const char* key, int& field) {
    double value = 0.0;
    if (documentJsonReadNumber(object, key, value))
        field = static_cast<int>(std::llround(value));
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

} // namespace

void GeologicalFormationConfig::sanitize() {
    intensity = clampFinite(intensity, 1.0f, 0.0f, 2.0f);
    regionalStructureScaleMeters = clampFinite(
        regionalStructureScaleMeters, 4096.0f, 512.0f, 16384.0f);
    mountainFormationStrength = clampFinite(
        mountainFormationStrength, 1.0f, 0.0f, 2.0f);
    ridgeDefinition = clampFinite(ridgeDefinition, 0.65f, 0.0f, 1.0f);
    valleyFormationStrength = clampFinite(
        valleyFormationStrength, 0.85f, 0.0f, 2.0f);
    geologicalLayerInfluence = clampFinite(
        geologicalLayerInfluence, 0.7f, 0.0f, 1.0f);
    fineDetailIntensity = clampFinite(
        fineDetailIntensity, 0.4f, 0.0f, 1.0f);
    refinementLevel = std::clamp(refinementLevel, 1, 4);
    lodDetailLimit = std::clamp(lodDetailLimit, 1, 4);
    horizontalDisplacementMeters = clampFinite(
        horizontalDisplacementMeters, 32.0f, 0.0f, 128.0f);
}

int GeologicalFormationConfig::effectiveRefinementLevel() const {
    if (!enabled) return 0;
    return std::clamp(std::min(refinementLevel, lodDetailLimit), 1, 4);
}

void GeologicalFormationConfig::fromJson(const geojson::Value& node) {
    if (!node.isObject()) return;
    bool flag = enabled;
    if (documentJsonReadBool(node, "enabled", flag)) enabled = flag;
    readFloatField(node, "intensity", intensity);
    readFloatField(node, "regionalStructureScaleMeters",
                   regionalStructureScaleMeters);
    readFloatField(node, "mountainFormationStrength",
                   mountainFormationStrength);
    readFloatField(node, "ridgeDefinition", ridgeDefinition);
    readFloatField(node, "valleyFormationStrength", valleyFormationStrength);
    readFloatField(node, "geologicalLayerInfluence",
                   geologicalLayerInfluence);
    readFloatField(node, "fineDetailIntensity", fineDetailIntensity);
    readIntField(node, "refinementLevel", refinementLevel);
    readIntField(node, "lodDetailLimit", lodDetailLimit);
    readFloatField(node, "horizontalDisplacementMeters",
                   horizontalDisplacementMeters);
    sanitize();
}

geojson::Value GeologicalFormationConfig::toJson() const {
    geojson::Value root;
    root.type = geojson::Value::Type::Object;
    setBool(root, "enabled", enabled);
    setNumber(root, "intensity", intensity);
    setNumber(root, "regionalStructureScaleMeters",
              regionalStructureScaleMeters);
    setNumber(root, "mountainFormationStrength", mountainFormationStrength);
    setNumber(root, "ridgeDefinition", ridgeDefinition);
    setNumber(root, "valleyFormationStrength", valleyFormationStrength);
    setNumber(root, "geologicalLayerInfluence", geologicalLayerInfluence);
    setNumber(root, "fineDetailIntensity", fineDetailIntensity);
    setNumber(root, "refinementLevel", refinementLevel);
    setNumber(root, "lodDetailLimit", lodDetailLimit);
    setNumber(root, "horizontalDisplacementMeters",
              horizontalDisplacementMeters);
    return root;
}
