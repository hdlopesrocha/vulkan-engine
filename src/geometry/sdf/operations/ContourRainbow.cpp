#include "src/geometry/sdf/operations/ContourRainbow.hpp"

#include <algorithm>
#include <cmath>

#include <glm/gtc/constants.hpp>

namespace {

float wrapHue(float hue) {
    float value = std::fmod(hue, 360.0f);
    if (value < 0.0f) value += 360.0f;
    return value;
}

float wrapUnit(float value) {
    float wrapped = std::fmod(value, 1.0f);
    if (wrapped < 0.0f) wrapped += 1.0f;
    return wrapped;
}

} // namespace

float ContourRainbow::contourLength(const ContourRainbowConfig& config) {
    const float radius =
        std::clamp(config.cornerRadius, 0.0f,
                   std::min(config.halfExtents.x, config.halfExtents.y));
    const float ax = std::max(config.halfExtents.x - radius, 0.0f);
    const float az = std::max(config.halfExtents.y - radius, 0.0f);
    return 4.0f * (ax + az) + 2.0f * glm::pi<float>() * radius;
}

float ContourRainbow::normalizedPosition(const ContourRainbowConfig& config,
                                         const glm::vec2& worldXZ) {
    const float radius =
        std::clamp(config.cornerRadius, 0.0f,
                   std::min(config.halfExtents.x, config.halfExtents.y));
    const float ax = std::max(config.halfExtents.x - radius, 0.0f);
    const float az = std::max(config.halfExtents.y - radius, 0.0f);
    const float T = 2.0f * ax;
    const float S = 2.0f * az;
    const float A = 0.5f * glm::pi<float>() * radius;
    const float total = 2.0f * T + 2.0f * S + 4.0f * A;
    if (!(total > 1.0e-5f)) return 0.0f;

    const float x = worldXZ.x - config.center.x;
    const float z = worldXZ.y - config.center.y;
    float s = 0.0f;
    constexpr float kEps = 1.0e-6f;

    if (x >= ax && z >= az) {
        const float angle = std::atan2(z - az, x - ax); // [0, pi/2]
        const float t = std::clamp(
            1.0f - angle / std::max(0.5f * glm::pi<float>(), kEps), 0.0f, 1.0f);
        s = T + t * A;
    } else if (x > ax && z > -az && z < az) {
        s = T + A + std::clamp(az - z, 0.0f, S);
    } else if (x >= ax && z <= -az) {
        const float angle = std::atan2(z + az, x - ax); // [-pi/2, 0]
        const float t = std::clamp(
            -angle / std::max(0.5f * glm::pi<float>(), kEps), 0.0f, 1.0f);
        s = T + A + S + t * A;
    } else if (x >= -ax && x <= ax && z <= -az) {
        s = T + 2.0f * A + S + std::clamp(ax - x, 0.0f, T);
    } else if (x <= -ax && z <= -az) {
        float angle = std::atan2(z + az, x + ax); // [-pi, -pi/2]
        // atan2(+0, negative) returns +pi for the exact left-end corner
        // boundary point; fold it to -pi so the bottom-left arc joins the
        // left straight side continuously.
        if (angle > 0.0f) angle -= 2.0f * glm::pi<float>();
        const float t = std::clamp(
            (-0.5f * glm::pi<float>() - angle) /
                std::max(0.5f * glm::pi<float>(), kEps),
            0.0f, 1.0f);
        s = 2.0f * T + 2.0f * A + S + t * A;
    } else if (x < -ax && z > -az && z < az) {
        s = 2.0f * T + 3.0f * A + S + std::clamp(z + az, 0.0f, S);
    } else if (x <= -ax && z >= az) {
        const float angle = std::atan2(z - az, x + ax); // [pi/2, pi]
        const float t =
            std::clamp((glm::pi<float>() - angle) /
                           std::max(0.5f * glm::pi<float>(), kEps),
                       0.0f, 1.0f);
        s = 2.0f * T + 3.0f * A + 2.0f * S + t * A;
    } else {
        // Top straight side, including interior points projected in +Z.
        s = std::clamp(x + ax, 0.0f, T);
    }
    return wrapUnit(s / total);
}

float ContourRainbow::hueDegrees(const ContourRainbowConfig& config,
                                 const glm::vec2& worldXZ) {
    return wrapHue(config.hueOffsetDegrees +
                   360.0f * normalizedPosition(config, worldXZ));
}

glm::vec2 ContourRainbow::snappedContourPoint(
    const ContourRainbowConfig& config, const glm::vec3& worldPosition) {
    if (!config.quantizeToLattice) {
        return glm::vec2(worldPosition.x, worldPosition.z);
    }
    const glm::quat rotation =
        glm::length(config.latticeRotation) > 1.0e-8f
            ? glm::normalize(config.latticeRotation)
            : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    const glm::vec3 scale =
        glm::max(glm::abs(config.latticeScale), glm::vec3(1.0e-5f));
    const glm::vec3 local =
        glm::inverse(rotation) * (worldPosition - config.latticeTranslate) /
        scale;
    glm::ivec3 cell(0);
    for (int axis = 0; axis < 3; ++axis) {
        const int count = std::max(config.latticeCounts[axis], 1);
        const float spacing = std::max(config.latticeSpacing[axis], 1.0e-5f);
        const float index =
            (local[axis] - config.latticeOrigin[axis]) / spacing;
        cell[axis] =
            std::clamp(static_cast<int>(std::lround(index)), 0, count - 1);
    }
    const glm::vec3 cellLocal =
        config.latticeOrigin +
        glm::vec3(static_cast<float>(cell.x) * config.latticeSpacing.x,
                  static_cast<float>(cell.y) * config.latticeSpacing.y,
                  static_cast<float>(cell.z) * config.latticeSpacing.z);
    const glm::vec3 world =
        config.latticeTranslate + rotation * (scale * cellLocal);
    return glm::vec2(world.x, world.z);
}

glm::vec3 ContourRainbow::brushHsvTint(const ContourRainbowConfig& config,
                                       const glm::vec3& worldPosition) {
    const glm::vec2 point = snappedContourPoint(config, worldPosition);
    const float targetHue = hueDegrees(config, point);
    return glm::vec3(wrapHue(targetHue - config.sourceBaseHueDegrees),
                     std::max(config.brushSaturation, 0.0f),
                     std::max(config.brushValue, 0.0f));
}

glm::vec3 ContourRainbow::hsvToRgb(float hueDegrees, float saturation,
                                   float value) {
    const float h = wrapHue(hueDegrees) / 60.0f;
    const float s = std::clamp(saturation, 0.0f, 1.0f);
    const float v = std::clamp(value, 0.0f, 1.0f);
    const float c = v * s;
    const float x = c * (1.0f - std::fabs(std::fmod(h, 2.0f) - 1.0f));
    const float m = v - c;
    glm::vec3 rgb(0.0f);
    if (h < 1.0f) rgb = glm::vec3(c, x, 0.0f);
    else if (h < 2.0f) rgb = glm::vec3(x, c, 0.0f);
    else if (h < 3.0f) rgb = glm::vec3(0.0f, c, x);
    else if (h < 4.0f) rgb = glm::vec3(0.0f, x, c);
    else if (h < 5.0f) rgb = glm::vec3(x, 0.0f, c);
    else rgb = glm::vec3(c, 0.0f, x);
    return rgb + glm::vec3(m);
}

float ContourRainbow::rgbHueDegrees(const glm::vec3& rgb) {
    const float maximum = std::max(rgb.r, std::max(rgb.g, rgb.b));
    const float minimum = std::min(rgb.r, std::min(rgb.g, rgb.b));
    const float delta = maximum - minimum;
    if (delta <= 1.0e-7f) return 0.0f;
    float hue = 0.0f;
    if (maximum == rgb.r) {
        hue = 60.0f * std::fmod((rgb.g - rgb.b) / delta, 6.0f);
    } else if (maximum == rgb.g) {
        hue = 60.0f * ((rgb.b - rgb.r) / delta + 2.0f);
    } else {
        hue = 60.0f * ((rgb.r - rgb.g) / delta + 4.0f);
    }
    return wrapHue(hue);
}

glm::vec3 ContourRainbow::impostorTint(const ContourRainbowConfig& config,
                                       const glm::vec3& worldPosition) {
    const glm::vec2 point = snappedContourPoint(config, worldPosition);
    const float hue = hueDegrees(config, point);
    return hsvToRgb(hue, std::clamp(config.impostorSaturation, 0.0f, 1.0f),
                    std::clamp(config.impostorValue, 0.0f, 1.0f));
}
