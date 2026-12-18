#include "src/app/controllers/BrushMaterialSync.hpp"

#include <algorithm>

#include "src/core/types/SecondarySdfOperation.hpp"
#include "src/core/types/SecondarySdfPattern.hpp"
#include "src/render/gpu/core/VulkanApp.hpp"
#include "src/render/scene/SceneRenderer.hpp"
#include "src/render/gpu/resources/MaterialManager.hpp"

namespace app {

void BrushMaterialSync::sync(const BrushEntry& entry) {
    if (!renderer_ || entry.materialIndex < 0) return;
    const size_t idx = static_cast<size_t>(entry.materialIndex);
    if (idx >= materials_->size()) return;

    MaterialProperties& mat = (*materials_)[idx];
    const int pattern = entry.useSecondarySdf
        ? std::clamp(entry.secondarySdfType, 0, secondary_sdf::kCount - 1) : 0;
    const int target = (entry.useSecondarySdf &&
                        secondary_sdf::isSolid(pattern) &&
                        secondary_sdf::isSolid(entry.secondarySdfTargetType))
        ? entry.secondarySdfTargetType : 0;
    const float displacement = pattern > 0 ? entry.secondarySdfDisplacement : 0.0f;
    const float repeat = std::max(entry.secondarySdfRepeat, 1.0e-3f);
    const float intensity = std::clamp(entry.secondarySdfIntensity, 0.0f, 1.0f);
    const glm::vec3 velocity = entry.secondarySdfVelocity;
    const SecondarySdfOperation operation = entry.useSecondarySdf
        ? entry.secondarySdfOperation : SecondarySdfOperation::Displace;
    glm::vec3 patternAxis = entry.secondarySdfAxis;
    if (entry.secondarySdfAxisMode == 2) {
        patternAxis = entry.surfaceNormal;
    }
    if (glm::dot(patternAxis, patternAxis) <= 1.0e-8f) {
        patternAxis = glm::vec3(0.0f, 1.0f, 0.0f);
    }
    patternAxis = glm::normalize(patternAxis);
    const int patternAxisMode = entry.secondarySdfAxisMode == 0 ? 0 : 1;

    const bool changed =
        mat.displacementPattern != pattern ||
        mat.voronoiGeometric != (pattern == 4) ||
        mat.displacementPatternOperation != operation ||
        mat.displacementPatternDisplacement != displacement ||
        mat.displacementPatternRepeat != repeat ||
        mat.displacementSegmentTime != entry.secondarySdfSegmentTime ||
        mat.displacementSegmentVelocity != velocity ||
        mat.displacementSegmentIntensity != intensity ||
        mat.displacementPatternRadius != entry.secondarySdfRadius ||
        mat.displacementPatternHeight != entry.secondarySdfHeight ||
        mat.displacementPatternTopRadius != entry.secondarySdfTopRadius ||
        mat.displacementPatternVariation != entry.secondarySdfVariation ||
        mat.displacementPatternAxis != patternAxis ||
        mat.displacementPatternAxisMode != patternAxisMode ||
        mat.displacementPatternCaps != entry.secondarySdfCaps ||
        mat.displacementPatternTarget != target ||
        mat.displacementPatternBlend != entry.secondarySdfBlend ||
        mat.displacementPatternBlendEasing != entry.secondarySdfBlendEasing ||
        mat.displacementPatternBlendRamp != entry.secondarySdfBlendRamp ||
        mat.displacementPatternBlendRampOffset != entry.secondarySdfBlendRampOffset ||
        mat.displacementPatternBlendRampLength != entry.secondarySdfBlendRampLength ||
        mat.displacementPatternTargetRadius != entry.secondarySdfTargetRadius ||
        mat.displacementPatternTargetHeight != entry.secondarySdfTargetHeight ||
        mat.displacementPatternTargetTopRadius != entry.secondarySdfTargetTopRadius;
    if (!changed) return;

    mat.displacementPattern = pattern;
    mat.voronoiGeometric = (pattern == 4);
    mat.displacementPatternOperation = operation;
    mat.displacementPatternDisplacement = displacement;
    mat.displacementPatternRepeat = repeat;
    mat.displacementSegmentTime = entry.secondarySdfSegmentTime;
    mat.displacementSegmentVelocity = velocity;
    mat.displacementSegmentIntensity = intensity;
    mat.displacementPatternRadius = entry.secondarySdfRadius;
    mat.displacementPatternHeight = entry.secondarySdfHeight;
    mat.displacementPatternTopRadius = entry.secondarySdfTopRadius;
    mat.displacementPatternVariation = entry.secondarySdfVariation;
    mat.displacementPatternAxis = patternAxis;
    mat.displacementPatternAxisMode = patternAxisMode;
    mat.displacementPatternCaps = entry.secondarySdfCaps;
    mat.displacementPatternTarget = target;
    mat.displacementPatternBlend = std::clamp(entry.secondarySdfBlend, 0.0f, 1.0f);
    mat.displacementPatternBlendEasing =
        std::clamp(entry.secondarySdfBlendEasing, 0.0f, 1.0f);
    mat.displacementPatternBlendRamp =
        std::clamp(entry.secondarySdfBlendRamp, 0.0f, 1.0f);
    mat.displacementPatternBlendRampOffset = entry.secondarySdfBlendRampOffset;
    mat.displacementPatternBlendRampLength =
        std::max(entry.secondarySdfBlendRampLength, 0.0f);
    mat.displacementPatternTargetRadius =
        std::max(entry.secondarySdfTargetRadius, 0.0f);
    mat.displacementPatternTargetHeight =
        std::max(entry.secondarySdfTargetHeight, 0.0f);
    mat.displacementPatternTargetTopRadius =
        std::max(entry.secondarySdfTargetTopRadius, 0.0f);
    if (pattern > 0 && mat.displacementStrength <= 0.0f)
        mat.displacementStrength = 1.0f;
    manager_->update(idx, mat, app_);
}


} // namespace app
