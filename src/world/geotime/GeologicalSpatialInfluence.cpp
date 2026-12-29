#include "src/world/geotime/GeologicalSpatialInfluence.hpp"

#include <algorithm>
#include <cmath>

#include "src/core/io/DocumentJson.hpp"

namespace {
constexpr float kDegToRad = 3.14159265358979323846f / 180.0f;

float finiteOr(float value, float fallback) {
    return std::isfinite(value) ? value : fallback;
}

float smoothFalloff(float t, float softness) {
    t = std::clamp(t, 0.0f, 1.0f);
    const float s = std::clamp(softness, 0.0f, 0.95f);
    const float edge = 1.0f - s;
    if (t <= edge) return 1.0f;
    if (s <= 1.0e-5f) return t >= 1.0f ? 0.0f : 1.0f;
    const float u = std::clamp((t - edge) / s, 0.0f, 1.0f);
    const float smooth = u * u * (3.0f - 2.0f * u);
    return 1.0f - smooth;
}

void setNumberValue(geojson::Value& obj, const char* key, double value) {
    geojson::Value node;
    node.type = geojson::Value::Type::Number;
    node.number = value;
    documentJsonSetMember(obj, key, std::move(node));
}
} // namespace

void GeologicalSpatialInfluence::sanitize() {
    const int s = static_cast<int>(shape);
    if (s >= static_cast<int>(GeologicalInfluenceShape::Count)) {
        shape = GeologicalInfluenceShape::WholeMap;
    }
    centerX = finiteOr(centerX, 0.0f);
    centerZ = finiteOr(centerZ, 0.0f);
    radiusX = std::clamp(finiteOr(radiusX, 2048.0f), 1.0f, 65536.0f);
    radiusZ = std::clamp(finiteOr(radiusZ, 2048.0f), 1.0f, 65536.0f);
    for (float* value : {&centerX, &centerZ})
        *value = std::clamp(*value, -65536.0f, 65536.0f);
    orientationDegrees =
        std::isfinite(orientationDegrees)
            ? std::remainder(orientationDegrees, 360.0f)
            : 0.0f;
    edgeSoftness = std::clamp(finiteOr(edgeSoftness, 0.35f), 0.0f, 0.95f);
}

float GeologicalSpatialInfluence::weightAt(float x, float z,
                                           const BoundingBox& bounds) const {
    if (!std::isfinite(x) || !std::isfinite(z)) return 0.0f;
    const glm::vec3 mn = bounds.getMin();
    const glm::vec3 mx = bounds.getMax();
    if (x < mn.x || x > mx.x || z < mn.z || z > mx.z) return 0.0f;
    switch (shape) {
        case GeologicalInfluenceShape::WholeMap: return 1.0f;
        case GeologicalInfluenceShape::Circle: {
            const float dx = x - centerX;
            const float dz = z - centerZ;
            const float r = std::sqrt(dx * dx + dz * dz) /
                            std::max(radiusX, 1.0f);
            return smoothFalloff(r, edgeSoftness);
        }
        case GeologicalInfluenceShape::Ellipse: {
            const float dx = x - centerX;
            const float dz = z - centerZ;
            const float r = std::sqrt(dx * dx / std::max(radiusX * radiusX,
                                                          1.0f) +
                                      dz * dz / std::max(radiusZ * radiusZ,
                                                          1.0f));
            return smoothFalloff(r, edgeSoftness);
        }
        case GeologicalInfluenceShape::Band: {
            const float angle = orientationDegrees * kDegToRad;
            const float ax = std::cos(angle);
            const float az = std::sin(angle);
            const float dx = x - centerX;
            const float dz = z - centerZ;
            const float along = dx * ax + dz * az;
            const float across = -dx * az + dz * ax;
            const float length = std::max(radiusZ, 1.0f);
            const float halfWidth = std::max(radiusX, 1.0f);
            const float alongRatio = std::abs(along) / length;
            const float acrossRatio = std::abs(across) / halfWidth;
            const float r = std::max(alongRatio, acrossRatio);
            return smoothFalloff(r, edgeSoftness);
        }
        case GeologicalInfluenceShape::Count:
        default:
            return 0.0f;
    }
}

geojson::Value GeologicalSpatialInfluence::toJson() const {
    geojson::Value root;
    root.type = geojson::Value::Type::Object;
    geojson::Value shapeNode;
    shapeNode.type = geojson::Value::Type::String;
    shapeNode.string = geologicalInfluenceShapeKey(shape);
    documentJsonSetMember(root, "shape", std::move(shapeNode));
    setNumberValue(root, "centerX", centerX);
    setNumberValue(root, "centerZ", centerZ);
    setNumberValue(root, "radiusX", radiusX);
    setNumberValue(root, "radiusZ", radiusZ);
    setNumberValue(root, "orientationDegrees", orientationDegrees);
    setNumberValue(root, "edgeSoftness", edgeSoftness);
    return root;
}

void GeologicalSpatialInfluence::fromJson(const geojson::Value& node) {
    if (!node.isObject()) return;
    std::string shapeKey;
    if (documentJsonReadString(node, "shape", shapeKey))
        shape = geologicalInfluenceShapeFromKey(shapeKey.c_str());
    double number = 0.0;
    if (documentJsonReadNumber(node, "centerX", number))
        centerX = static_cast<float>(number);
    if (documentJsonReadNumber(node, "centerZ", number))
        centerZ = static_cast<float>(number);
    if (documentJsonReadNumber(node, "radiusX", number))
        radiusX = static_cast<float>(number);
    if (documentJsonReadNumber(node, "radiusZ", number))
        radiusZ = static_cast<float>(number);
    if (documentJsonReadNumber(node, "orientationDegrees", number))
        orientationDegrees = static_cast<float>(number);
    if (documentJsonReadNumber(node, "edgeSoftness", number))
        edgeSoftness = static_cast<float>(number);
    sanitize();
}
