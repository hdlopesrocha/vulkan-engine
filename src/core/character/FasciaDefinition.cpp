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
    if (static_cast<uint32_t>(classification) >=
        static_cast<uint32_t>(ConnectiveTissueClass::Count))
        return false;
    if (side.empty() || attachmentDescription.empty() ||
        associatedBones.empty() || associatedMuscles.empty() ||
        fiberOrientation.empty() || geometryKind.empty() || passage.empty() ||
        deformationBehavior.empty())
        return false;
    for (CharacterBoneId bone : associatedBones)
        if (bone == CharacterBoneId::Count) return false;
    if (!std::isfinite(curvature) || curvature < 0.0f || curvature > 1.0f)
        return false;
    return boneA != CharacterBoneId::Count && boneB != CharacterBoneId::Count;
}
