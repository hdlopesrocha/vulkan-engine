#include "src/geometry/sdf/primitives/RobeDistanceFunction.hpp"

#include <algorithm>
#include <cmath>

namespace {

float smoothStep(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

} // namespace

RobeDistanceFunction::RobeDistanceFunction(float bottomRadius_, float waistRadius_,
                                           float topRadius_, float waistHeight_,
                                           float foldAmount_, int foldCount_,
                                           float foldTwist_, const Transformation &model,
                                           float bias)
    : SignedDistanceFunction(model.translate, model),
      bottomRadius(std::max(0.01f, bottomRadius_)),
      waistRadius(std::max(0.01f, waistRadius_)),
      topRadius(std::max(0.01f, topRadius_)),
      waistHeight(std::clamp(waistHeight_, 0.05f, 0.95f)),
      foldAmount(std::clamp(foldAmount_, 0.0f, 0.35f)),
      foldCount(std::max(0, foldCount_)),
      foldTwist(foldTwist_) {
    m_sphere = getSphere(model, bias);
}

float RobeDistanceFunction::distance(const glm::vec3 &p) const {
    glm::vec3 pos = p - getCenter();
    pos = glm::inverse(m_model.quaternion) * pos;

    const glm::vec3 scale = m_model.scale;
    const glm::vec3 q = pos / scale;

    // Radius profile: an eased flare from the hem to the waist, then a longer
    // taper up to the shoulders. The bottom flare is slightly wider still so
    // the hem reads as a settled fold rather than a cut cone.
    const float t = std::clamp(q.y + 0.5f, 0.0f, 1.0f);
    float radius;
    if (t <= waistHeight) {
        radius = glm::mix(bottomRadius, waistRadius,
                          smoothStep(t / waistHeight));
    } else {
        radius = glm::mix(waistRadius, topRadius,
                          smoothStep((t - waistHeight) / (1.0f - waistHeight)));
    }
    const float hem = 0.07f;
    if (t < hem) {
        radius *= 1.0f + 0.08f * (1.0f - t / hem);
    }

    // Drapery flutes. The phase twists slightly with height so the folds do not
    // look like a machined gear, and the angle is measured in the elliptical
    // cross-section so the flutes stay evenly spaced around the robe.
    const float theta = std::atan2(q.z, q.x);
    if (foldCount > 0 && foldAmount > 0.0f) {
        radius *= 1.0f + foldAmount *
            std::sin(static_cast<float>(foldCount) * theta +
                     foldTwist * (q.y + 0.5f));
    }

    const float radial = std::sqrt(q.x * q.x + q.z * q.z);
    const float radialDistance = (radial - radius) *
        std::min(scale.x, scale.z); // local radius -> world metres
    const float capDistance = (std::abs(q.y) - 0.5f) * scale.y;

    // Conservative fold correction: a radial step over a fluted circumference
    // is shorter than the raw radial delta. Scaling both terms keeps the field
    // from overestimating the distance outside the creases.
    const float foldSlope = foldAmount * static_cast<float>(foldCount);
    const float foldScale = 1.0f / std::sqrt(1.0f + foldSlope * foldSlope);

    return glm::max(radialDistance, capDistance) * foldScale;
}

BoundingSphere RobeDistanceFunction::getSphere(const Transformation &model,
                                               float bias) const {
    const float maxRadius = std::max({bottomRadius, waistRadius, topRadius}) *
                            (1.0f + foldAmount);
    const float worldRadius = maxRadius * std::max(model.scale.x, model.scale.z);
    const float halfHeight = 0.5f * model.scale.y;
    return BoundingSphere(getCenter(),
                          std::sqrt(worldRadius * worldRadius +
                                    halfHeight * halfHeight) + bias);
}
