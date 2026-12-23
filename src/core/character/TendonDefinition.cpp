#include "src/core/character/TendonDefinition.hpp"

#include <cmath>

bool TendonDefinition::valid() const {
    if (id.empty() || displayName.empty()) return false;
    if (restPath.size() < 2) return false;
    if (!std::isfinite(radius) || radius <= 0.0f) return false;
    if (!std::isfinite(restTension) || restTension < 0.0f || restTension > 1.0f)
        return false;
    if (!std::isfinite(stretchStiffness) || stretchStiffness <= 0.0f) return false;
    for (const glm::vec3& p : restPath) {
        if (!std::isfinite(p.x) || !std::isfinite(p.y) ||
            !std::isfinite(p.z)) {
            return false;
        }
    }
    return originBone != CharacterBoneId::Count &&
           insertionBone != CharacterBoneId::Count;
}
