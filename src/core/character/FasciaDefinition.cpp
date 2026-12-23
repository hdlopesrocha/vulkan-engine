#include "src/core/character/FasciaDefinition.hpp"

#include <cmath>

bool FasciaDefinition::valid() const {
    if (id.empty() || displayName.empty()) return false;
    if (restPath.size() < 2) return false;
    if (!std::isfinite(thickness) || thickness <= 0.0f) return false;
    if (!std::isfinite(width) || width <= 0.0f) return false;
    if (!std::isfinite(stiffness) || stiffness <= 0.0f) return false;
    for (const glm::vec3& p : restPath) {
        if (!std::isfinite(p.x) || !std::isfinite(p.y) ||
            !std::isfinite(p.z)) {
            return false;
        }
    }
    return boneA != CharacterBoneId::Count && boneB != CharacterBoneId::Count;
}
