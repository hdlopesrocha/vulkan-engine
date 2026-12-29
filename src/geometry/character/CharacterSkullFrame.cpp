#include "src/geometry/character/CharacterSkullFrame.hpp"

#include <algorithm>

CharacterSkullFrame CharacterSkullFrame::derive(
    const CharacterSkeleton& skeleton, const CharacterAnatomyProfile& profile) {
    CharacterSkullFrame f;
    const SkeletalMorphology& sk = profile.skeletal;
    const float stature = std::clamp(profile.proportions.height, 1.35f, 2.15f);
    const float base = stature / 1.75f;
    const auto rest = skeleton.restWorld();
    const glm::vec3 headJoint(
        rest[static_cast<size_t>(CharacterBoneId::Head)][3]);
    const glm::vec3 skullJoint(
        rest[static_cast<size_t>(CharacterBoneId::Skull)][3]);
    f.vertexY = stature;
    f.center = glm::vec3(
        0.0f,
        headJoint.y + 0.50f * std::max(0.12f, f.vertexY - headJoint.y),
        skullJoint.z - 0.0154f);
    f.externalHead = sk.externalHeadDimensionsM(stature);
    f.neurocranium = sk.neurocraniumDimensionsM(stature);
    f.cranialCavity = sk.cranialCavityDimensionsM(stature);
    f.brain = sk.brainDimensionsM(stature);
    const glm::vec3& n = f.neurocranium;
    const float brow = sk.browRidgeScale;
    const float facialW = sk.facialWidthScale / std::max(0.5f, sk.cranialWidthScale);
    const float orbitX = 0.216f * n.x * (0.96f + 0.04f * facialW);
    const float orbitY = f.center.y - 0.105f * n.y -
                         0.002f * (brow - 1.0f);
    const float orbitZ = f.center.z + 0.42f * n.z;
    f.orbitCenterLeft = glm::vec3(orbitX, orbitY, orbitZ);
    f.orbitCenterRight = glm::vec3(-orbitX, orbitY, orbitZ);
    f.nasalApertureCenter = glm::vec3(
        0.0f, f.center.y - 0.354f * n.y, f.center.z + 0.52f * n.z);
    f.faceWidth = 0.132f * base * sk.facialWidthScale;
    f.faceHeight = 0.125f * base * sk.facialHeightScale *
                   (0.97f + 0.03f * sk.cranialHeightScale);
    f.mandiblePivot = glm::vec3(
        0.0f, f.center.y - 0.385f * n.y, f.center.z + 0.137f * n.z);
    f.chin = glm::vec3(
        0.0f, f.center.y - 0.88f * n.y,
        f.center.z + 0.44f * n.z * (0.88f + 0.12f * sk.chinProjectionScale));
    return f;
}
