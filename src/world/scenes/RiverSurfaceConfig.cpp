#include "src/world/scenes/RiverSurfaceConfig.hpp"

#include <algorithm>
#include <cmath>

#include "src/core/io/DocumentJson.hpp"
#include "src/geometry/brushes/brush/RiverPaintBrush.hpp"

namespace {

void clampConfig(RiverSurfaceConfig &config) {
    config.width = std::clamp(config.width, RiverSurfaceConfig::kMinPaintedWidth,
                              RiverSurfaceConfig::kMaxPaintedWidth);
    config.tile = std::clamp(config.tile, RiverSurfaceConfig::kMinTile,
                             RiverSurfaceConfig::kMaxTile);
    config.flowSpeed = std::clamp(config.flowSpeed, 0.0f,
                                  RiverSurfaceConfig::kMaxFlowSpeed);
    config.foam = std::clamp(config.foam, 0.0f, RiverSurfaceConfig::kMaxFoam);
    config.wetness = std::clamp(config.wetness, 0.0f,
                                RiverSurfaceConfig::kMaxWetness);
    config.waterColor = glm::clamp(config.waterColor, glm::vec3(0.0f),
                                   glm::vec3(1.0f));
}

geojson::Value boolValue(bool value) {
    geojson::Value out;
    out.type = geojson::Value::Type::Bool;
    out.boolean = value;
    return out;
}

geojson::Value numberValue(double value) {
    geojson::Value out;
    out.type = geojson::Value::Type::Number;
    out.number = value;
    return out;
}

}  // namespace

RiverSurfaceConfig RiverSurfaceConfig::fromSceneValue(
    const geojson::Value *riverPaint) {
    RiverSurfaceConfig config;
    if (riverPaint == nullptr || !riverPaint->isObject()) return config;
    bool enabled = config.enabled;
    if (documentJsonReadBool(*riverPaint, "enabled", enabled))
        config.enabled = enabled;
    double number = 0.0;
    if (documentJsonReadNumber(*riverPaint, "width", number))
        config.width = static_cast<float>(number);
    if (documentJsonReadNumber(*riverPaint, "flowSpeed", number))
        config.flowSpeed = static_cast<float>(number);
    glm::vec3 color = config.waterColor;
    if (documentJsonReadVec3(
            documentJsonMember(*riverPaint, "waterColor"), color))
        config.waterColor = color;
    if (documentJsonReadNumber(*riverPaint, "foam", number))
        config.foam = static_cast<float>(number);
    if (documentJsonReadNumber(*riverPaint, "wetness", number))
        config.wetness = static_cast<float>(number);
    if (documentJsonReadNumber(*riverPaint, "tile", number))
        config.tile = static_cast<float>(number);
    clampConfig(config);
    return config;
}

geojson::Value RiverSurfaceConfig::toSceneValue() const {
    geojson::Value object;
    object.type = geojson::Value::Type::Object;
    documentJsonSetMember(object, "enabled", boolValue(enabled));
    documentJsonSetMember(object, "width", numberValue(width));
    documentJsonSetMember(object, "flowSpeed", numberValue(flowSpeed));
    documentJsonSetMember(object, "waterColor", documentJsonVec3(waterColor));
    documentJsonSetMember(object, "foam", numberValue(foam));
    documentJsonSetMember(object, "wetness", numberValue(wetness));
    documentJsonSetMember(object, "tile", numberValue(tile));
    return object;
}

glm::vec3 RiverSurfaceConfig::markerHsv() {
    return RiverPaintBrush::markerHsv();
}

bool RiverSurfaceConfig::isMarkerHsv(const glm::vec3 &hsv) {
    return RiverPaintBrush::isMarkerHsv(hsv);
}

float RiverSurfaceConfig::markerMask(const glm::vec3 &hsv) {
    return RiverPaintBrush::markerMask(hsv);
}

glm::vec2 RiverSurfaceConfig::downhillDirection(
    const glm::vec3 &geometricNormal, const glm::vec2 &fallback) {
    const glm::vec2 horizontal(geometricNormal.x, geometricNormal.z);
    const float lengthSquared = glm::dot(horizontal, horizontal);
    if (std::isfinite(lengthSquared) &&
        lengthSquared > kSlopeEdgeThreshold * kSlopeEdgeThreshold) {
        return horizontal / std::sqrt(lengthSquared);
    }
    const float fallbackSquared = glm::dot(fallback, fallback);
    if (std::isfinite(fallbackSquared) && fallbackSquared > 1.0e-12f)
        return fallback / std::sqrt(fallbackSquared);
    return glm::vec2(0.0f, 1.0f);
}

float RiverSurfaceConfig::slopeSteepness(
    const glm::vec3 &geometricNormal) {
    const float horizontal =
        std::sqrt(geometricNormal.x * geometricNormal.x +
                  geometricNormal.z * geometricNormal.z);
    const float vertical = std::max(std::fabs(geometricNormal.y), 1.0e-3f);
    const float slope = horizontal / vertical;
    if (!std::isfinite(slope)) return 0.0f;
    return std::clamp(slope, 0.0f, kMaxSlopeSteepness);
}

float RiverSurfaceConfig::flowSpeedScale(float slopeSteepness) {
    const float t = std::clamp(
        (slopeSteepness - kFlowSlopeSmoothStart) /
            (kFlowSlopeSmoothEnd - kFlowSlopeSmoothStart),
        0.0f, 1.0f);
    const float smooth = t * t * (3.0f - 2.0f * t);
    return kFlowSpeedMinFactor +
           (kFlowSpeedMaxFactor - kFlowSpeedMinFactor) * smooth;
}

float RiverSurfaceConfig::flowSpeedForSlope(float baseFlowSpeed,
                                            float slopeSteepness) {
    return std::max(baseFlowSpeed, 0.0f) * flowSpeedScale(slopeSteepness);
}
