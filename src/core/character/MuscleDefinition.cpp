#include "src/core/character/MuscleDefinition.hpp"

#include <cmath>

bool MuscleDefinition::valid() const {
    if (id.empty() || displayName.empty()) return false;
    if (restPath.size() < 2) return false;
    if (bellyProfile.size() < 2) return false;
    if (!std::isfinite(baseRadius) || baseRadius <= 0.0f) return false;
    if (!std::isfinite(volumeM3) || volumeM3 <= 0.0f) return false;
    if (!std::isfinite(contractionRange) || contractionRange < 0.0f ||
        contractionRange > 0.85f)
        return false;
    if (!std::isfinite(stretchRange) || stretchRange < 0.0f ||
        stretchRange > 0.6f)
        return false;
    if (!std::isfinite(relaxBulge) || relaxBulge < 0.0f ||
        relaxBulge > 0.6f)
        return false;
    if (!std::isfinite(fiberDirection.x) || !std::isfinite(fiberDirection.y) ||
        !std::isfinite(fiberDirection.z))
        return false;
    if (glm::length(fiberDirection) < 1.0e-4f) return false;
    for (const glm::vec3& p : restPath) {
        if (!std::isfinite(p.x) || !std::isfinite(p.y) ||
            !std::isfinite(p.z))
            return false;
    }
    for (float r : bellyProfile) {
        if (!std::isfinite(r) || r <= 0.05f || r > 3.0f) return false;
    }
    if (originBone == CharacterBoneId::Count ||
        insertionBone == CharacterBoneId::Count)
        return false;
    return true;
}
