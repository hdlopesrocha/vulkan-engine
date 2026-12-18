#include "src/world/trees/TreeLightEmitter.hpp"

#include <algorithm>
#include <cmath>

namespace {

float finiteOrZero(float value) {
    return std::isfinite(value) ? value : 0.0f;
}

bool finiteVec3(const glm::vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

bool finiteQuat(const glm::quat& q) {
    return std::isfinite(q.w) && std::isfinite(q.x) &&
           std::isfinite(q.y) && std::isfinite(q.z);
}

float finiteColorChannel(float value) {
    return std::isfinite(value) ? std::max(value, 0.0f) : 0.0f;
}

} // namespace

TreeLightEmitter treeLightEmitter(const tree::TreeParameters& params,
                                  const Transformation& model) {
    if (!params.emitLight) return TreeLightEmitter{};
    if (!finiteVec3(model.translate) || !finiteVec3(model.scale) ||
        !finiteQuat(model.quaternion)) {
        return TreeLightEmitter{};
    }

    // Crown center above the root, in normalized tree space (root = 0,0,0).
    const glm::vec3 localCenter(0.0f, finiteOrZero(params.crownCenterY), 0.0f);
    // Matches the SDF model transform: p_world = translate + quat*(scale*p_local).
    const glm::vec3 position =
        model.translate + model.quaternion * (model.scale * localCenter);

    const float maxScale = std::max(
        {std::abs(model.scale.x), std::abs(model.scale.y),
         std::abs(model.scale.z), 0.0f});
    const float radiusXZ = std::max(finiteOrZero(params.crownRadiusXZ), 0.0f);
    const float radiusY = std::max(finiteOrZero(params.crownRadiusY), 0.0f);
    const float glowRadius =
        std::max(std::max(radiusXZ, radiusY) * maxScale * 0.8f, 1.0f);

    TreeLightEmitter emitter;
    emitter.enabled = true;
    emitter.position = position;
    emitter.color = glm::vec3(finiteColorChannel(params.lightColor.x),
                              finiteColorChannel(params.lightColor.y),
                              finiteColorChannel(params.lightColor.z));
    emitter.intensity = std::max(finiteOrZero(params.lightIntensity), 0.0f);
    emitter.range = std::max(finiteOrZero(params.lightRange), 0.0f);
    emitter.glow = std::clamp(finiteOrZero(params.lightGlow), 0.0f, 5.0f);
    emitter.glowRadius = std::isfinite(glowRadius) ? glowRadius : 1.0f;
    return emitter;
}
