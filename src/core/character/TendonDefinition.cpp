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
    if (!std::isfinite(flattening) || flattening <= 0.05f ||
        flattening > 2.0f ||
        !std::isfinite(proximalScale) || proximalScale <= 0.1f ||
        proximalScale > 3.0f ||
        !std::isfinite(distalScale) || distalScale <= 0.1f ||
        distalScale > 3.0f)
        return false;
    return originBone != CharacterBoneId::Count &&
           insertionBone != CharacterBoneId::Count;
}
