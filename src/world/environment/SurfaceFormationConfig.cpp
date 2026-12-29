#include "src/world/environment/SurfaceFormationConfig.hpp"

#include <algorithm>
#include <cmath>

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

void readFloat(const geojson::Value& node, const char* key, float& field) {
    double value = 0.0;
    if (documentJsonReadNumber(node, key, value))
        field = static_cast<float>(value);
}

} // namespace

void SurfaceFormationConfig::sanitize() {
    resolutionMeters =
        clampFinite(resolutionMeters, 128.0f, 8.0f, 512.0f);
    geologyInfluence = clampFinite(geologyInfluence, 0.70f, 0.0f, 1.0f);
    erosionInfluence = clampFinite(erosionInfluence, 0.65f, 0.0f, 1.0f);
    hydrologyInfluence = clampFinite(hydrologyInfluence, 0.65f, 0.0f, 1.0f);
    climateInfluence = clampFinite(climateInfluence, 0.45f, 0.0f, 1.0f);
    organicMatterRate = clampFinite(organicMatterRate, 0.50f, 0.0f, 2.0f);
    alluvialDepositionStrength =
        clampFinite(alluvialDepositionStrength, 1.0f, 0.0f, 3.0f);
    rockExposureStrength =
        clampFinite(rockExposureStrength, 1.0f, 0.0f, 3.0f);
    soilDepthScale = clampFinite(soilDepthScale, 1.0f, 0.0f, 3.0f);
    for (float& c : materialTint)
        c = clampFinite(c, 0.5f, 0.0f, 1.5f);
}

void SurfaceFormationConfig::fromJson(const geojson::Value& node) {
    if (!node.isObject()) return;
    bool flag = enabled;
    if (documentJsonReadBool(node, "enabled", flag)) enabled = flag;
    readFloat(node, "resolutionMeters", resolutionMeters);
    readFloat(node, "geologyInfluence", geologyInfluence);
    readFloat(node, "erosionInfluence", erosionInfluence);
    readFloat(node, "hydrologyInfluence", hydrologyInfluence);
    readFloat(node, "climateInfluence", climateInfluence);
    readFloat(node, "organicMatterRate", organicMatterRate);
    readFloat(node, "alluvialDepositionStrength", alluvialDepositionStrength);
    readFloat(node, "rockExposureStrength", rockExposureStrength);
    readFloat(node, "soilDepthScale", soilDepthScale);
    if (const geojson::Value* tint = node.find("materialTint");
        tint && tint->isArray() && tint->array.size() >= 3) {
        for (int i = 0; i < 3; ++i) {
            if (tint->array[static_cast<std::size_t>(i)].type ==
                geojson::Value::Type::Number) {
                materialTint[static_cast<std::size_t>(i)] =
                    static_cast<float>(
                        tint->array[static_cast<std::size_t>(i)].number);
            }
        }
    }
    sanitize();
}

geojson::Value SurfaceFormationConfig::toJson() const {
    geojson::Value root;
    root.type = geojson::Value::Type::Object;
    setBool(root, "enabled", enabled);
    setNumber(root, "resolutionMeters", resolutionMeters);
    setNumber(root, "geologyInfluence", geologyInfluence);
    setNumber(root, "erosionInfluence", erosionInfluence);
    setNumber(root, "hydrologyInfluence", hydrologyInfluence);
    setNumber(root, "climateInfluence", climateInfluence);
    setNumber(root, "organicMatterRate", organicMatterRate);
    setNumber(root, "alluvialDepositionStrength", alluvialDepositionStrength);
    setNumber(root, "rockExposureStrength", rockExposureStrength);
    setNumber(root, "soilDepthScale", soilDepthScale);
    geojson::Value tint;
    tint.type = geojson::Value::Type::Array;
    for (float c : materialTint) {
        geojson::Value value;
        value.type = geojson::Value::Type::Number;
        value.number = c;
        tint.array.push_back(std::move(value));
    }
    documentJsonSetMember(root, "materialTint", std::move(tint));
    return root;
}
