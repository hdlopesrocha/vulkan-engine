#include "src/core/character/PostureParameters.hpp"

#include <algorithm>
#include <cmath>

namespace {

float clampFinite(float v, float lo, float hi, float fallback) {
    return std::isfinite(v) ? std::clamp(v, lo, hi) : fallback;
}

glm::quat rotateX(float radians) {
    return glm::angleAxis(radians, glm::vec3(1.0f, 0.0f, 0.0f));
}

glm::quat rotateY(float radians) {
    return glm::angleAxis(radians, glm::vec3(0.0f, 1.0f, 0.0f));
}

glm::quat rotateZ(float radians) {
    return glm::angleAxis(radians, glm::vec3(0.0f, 0.0f, 1.0f));
}

void multiplyLocal(SkeletonPose& pose, CharacterBoneId bone, const glm::quat& q) {
    const size_t index = static_cast<size_t>(bone);
    pose.localRotations[index] =
        glm::normalize(pose.localRotations[index] * q);
}

}  // namespace

void PostureParameters::sanitize() {
    forwardHeadDeg = clampFinite(forwardHeadDeg, -25.0f, 45.0f, 0.0f);
    roundedShouldersDeg = clampFinite(roundedShouldersDeg, -20.0f, 45.0f, 0.0f);
    thoracicKyphosisDeg = clampFinite(thoracicKyphosisDeg, -20.0f, 50.0f, 0.0f);
    lumbarLordosisDeg = clampFinite(lumbarLordosisDeg, -30.0f, 45.0f, 0.0f);
    pelvicTiltDeg = clampFinite(pelvicTiltDeg, -30.0f, 30.0f, 0.0f);
    kneeValgusDeg = clampFinite(kneeValgusDeg, 0.0f, 25.0f, 0.0f);
    footRotationDeg = clampFinite(footRotationDeg, -25.0f, 25.0f, 0.0f);
    shoulderDropAsymmetryDeg =
        clampFinite(shoulderDropAsymmetryDeg, -20.0f, 20.0f, 0.0f);
}

bool PostureParameters::valid() const {
    PostureParameters copy = *this;
    copy.sanitize();
    auto eq = [](float a, float b) { return std::abs(a - b) < 1.0e-4f; };
    return eq(copy.forwardHeadDeg, forwardHeadDeg) &&
           eq(copy.roundedShouldersDeg, roundedShouldersDeg) &&
           eq(copy.thoracicKyphosisDeg, thoracicKyphosisDeg) &&
           eq(copy.lumbarLordosisDeg, lumbarLordosisDeg) &&
           eq(copy.pelvicTiltDeg, pelvicTiltDeg) &&
           eq(copy.kneeValgusDeg, kneeValgusDeg) &&
           eq(copy.footRotationDeg, footRotationDeg) &&
           eq(copy.shoulderDropAsymmetryDeg, shoulderDropAsymmetryDeg);
}

bool PostureParameters::neutral() const {
    return std::abs(forwardHeadDeg) < 1.0e-5f &&
           std::abs(roundedShouldersDeg) < 1.0e-5f &&
           std::abs(thoracicKyphosisDeg) < 1.0e-5f &&
           std::abs(lumbarLordosisDeg) < 1.0e-5f &&
           std::abs(pelvicTiltDeg) < 1.0e-5f &&
           std::abs(kneeValgusDeg) < 1.0e-5f &&
           std::abs(footRotationDeg) < 1.0e-5f &&
           std::abs(shoulderDropAsymmetryDeg) < 1.0e-5f;
}

void PostureParameters::applyToPose(SkeletonPose& pose) const {
    PostureParameters p = *this;
    p.sanitize();
    const float head = glm::radians(p.forwardHeadDeg);
    const float round = glm::radians(p.roundedShouldersDeg);
    const float kyph = glm::radians(p.thoracicKyphosisDeg);
    const float lord = glm::radians(p.lumbarLordosisDeg);
    const float tilt = glm::radians(p.pelvicTiltDeg);
    const float valgus = glm::radians(p.kneeValgusDeg);
    const float footRot = glm::radians(p.footRotationDeg);
    const float drop = glm::radians(p.shoulderDropAsymmetryDeg);

    // Pelvis / spine.
    multiplyLocal(pose, CharacterBoneId::Pelvis, rotateX(tilt * 0.65f));
    multiplyLocal(pose, CharacterBoneId::Spine,
                  rotateX(-lord * 0.55f + tilt * 0.20f));
    multiplyLocal(pose, CharacterBoneId::Lumbar1, rotateX(-lord * 0.15f));
    multiplyLocal(pose, CharacterBoneId::Lumbar2, rotateX(-lord * 0.15f));
    multiplyLocal(pose, CharacterBoneId::Lumbar3, rotateX(-lord * 0.15f));
    multiplyLocal(pose, CharacterBoneId::Chest, rotateX(kyph * 0.65f));
    multiplyLocal(pose, CharacterBoneId::Thoracic1, rotateX(kyph * 0.12f));
    multiplyLocal(pose, CharacterBoneId::Thoracic2, rotateX(kyph * 0.12f));
    multiplyLocal(pose, CharacterBoneId::Thoracic3, rotateX(kyph * 0.12f));
    multiplyLocal(pose, CharacterBoneId::Neck, rotateX(head * 0.55f));
    multiplyLocal(pose, CharacterBoneId::Cervical1, rotateX(head * 0.12f));
    multiplyLocal(pose, CharacterBoneId::Cervical2, rotateX(head * 0.12f));
    multiplyLocal(pose, CharacterBoneId::Cervical3, rotateX(head * 0.12f));
    multiplyLocal(pose, CharacterBoneId::Head, rotateX(head * 0.45f - kyph * 0.25f));

    // Shoulder girdle: protraction (forward roll) + scapular upward tilt.
    multiplyLocal(pose, CharacterBoneId::LeftShoulder,
                  rotateX(-round * 0.45f) * rotateZ(-round * 0.22f - drop * 0.4f));
    multiplyLocal(pose, CharacterBoneId::RightShoulder,
                  rotateX(-round * 0.45f) * rotateZ(round * 0.22f + drop * 0.4f));
    multiplyLocal(pose, CharacterBoneId::LeftClavicle,
                  rotateY(-round * 0.20f));
    multiplyLocal(pose, CharacterBoneId::RightClavicle,
                  rotateY(round * 0.20f));
    multiplyLocal(pose, CharacterBoneId::LeftScapula, rotateZ(-round * 0.12f));
    multiplyLocal(pose, CharacterBoneId::RightScapula, rotateZ(round * 0.12f));

    // Knees (valgus = knock-kneed adduction) and foot rotation.
    multiplyLocal(pose, CharacterBoneId::LeftHip, rotateZ(-valgus * 0.55f));
    multiplyLocal(pose, CharacterBoneId::RightHip, rotateZ(valgus * 0.55f));
    multiplyLocal(pose, CharacterBoneId::LeftKnee, rotateZ(-valgus * 0.20f));
    multiplyLocal(pose, CharacterBoneId::RightKnee, rotateZ(valgus * 0.20f));
    multiplyLocal(pose, CharacterBoneId::LeftAnkle,
                  rotateY(footRot * 0.55f) * rotateZ(valgus * 0.25f));
    multiplyLocal(pose, CharacterBoneId::RightAnkle,
                  rotateY(-footRot * 0.55f) * rotateZ(-valgus * 0.25f));
}

float PostureParameters::strainMagnitude() const {
    PostureParameters p = *this;
    p.sanitize();
    return std::min(1.0f,
                    (std::abs(p.forwardHeadDeg) + std::abs(p.roundedShouldersDeg) +
                     std::abs(p.thoracicKyphosisDeg) +
                     std::abs(p.lumbarLordosisDeg) + std::abs(p.pelvicTiltDeg) +
                     std::abs(p.kneeValgusDeg) + std::abs(p.footRotationDeg)) /
                        160.0f);
}

std::array<glm::vec3, 3> PostureParameters::anatomicalAxes() {
    // Local frame convention: +X anatomical left/lateral, +Y superior,
    // +Z anterior/forward.
    return {glm::vec3(1.0f, 0.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f),
            glm::vec3(0.0f, 0.0f, 1.0f)};
}
