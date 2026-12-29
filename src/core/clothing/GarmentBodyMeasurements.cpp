#include "src/core/clothing/GarmentBodyMeasurements.hpp"

#include <algorithm>
#include <cmath>

#include "src/core/character/CharacterBoneId.hpp"

namespace {

float finiteOr(float value, float fallback) {
    return std::isfinite(value) ? value : fallback;
}

uint64_t fnvMix(uint64_t hash, const void* data, size_t size) {
    const auto* bytes = static_cast<const unsigned char*>(data);
    for (size_t i = 0; i < size; ++i) {
        hash ^= bytes[i];
        hash *= 1099511628211ull;
    }
    return hash;
}

}  // namespace

GarmentBodyMeasurements GarmentBodyMeasurements::fromRestPose(
    const CharacterSkeleton& skeleton, const BodyProportions& proportions,
    const std::array<float, 2>& footLengthScale,
    const std::array<float, 2>& footWidthScale) {
    GarmentBodyMeasurements m;
    m.proportions = proportions;
    m.proportions.sanitize();
    const BodyProportions& p = m.proportions;
    m.height = p.height;
    m.shoulderWidth = p.shoulderWidth;
    m.chestWidth = p.chestWidth;
    m.chestDepth = p.chestDepth;
    m.waistWidth = p.waistWidth;
    m.waistDepth = p.waistDepth;
    m.hipWidth = p.hipWidth;
    m.hipDepth = p.hipDepth;

    const auto world = skeleton.evaluateWorld(SkeletonPose{});
    auto raw = [&](CharacterBoneId bone) {
        return glm::vec3(world[static_cast<size_t>(bone)][3]);
    };
    const glm::vec3 rawPelvis = raw(CharacterBoneId::Pelvis);
    const glm::vec3 rawSpine = raw(CharacterBoneId::Spine);
    const glm::vec3 rawChest = raw(CharacterBoneId::Chest);
    const glm::vec3 rawNeck = raw(CharacterBoneId::Neck);
    const glm::vec3 rawHead = raw(CharacterBoneId::Head);
    const glm::vec3 rawShoulder[2] = {raw(CharacterBoneId::LeftShoulder),
                                      raw(CharacterBoneId::RightShoulder)};
    const glm::vec3 rawElbow[2] = {raw(CharacterBoneId::LeftElbow),
                                   raw(CharacterBoneId::RightElbow)};
    const glm::vec3 rawWrist[2] = {raw(CharacterBoneId::LeftWrist),
                                   raw(CharacterBoneId::RightWrist)};
    const glm::vec3 rawHip[2] = {raw(CharacterBoneId::LeftHip),
                                 raw(CharacterBoneId::RightHip)};
    const glm::vec3 rawKnee[2] = {raw(CharacterBoneId::LeftKnee),
                                  raw(CharacterBoneId::RightKnee)};
    const glm::vec3 rawAnkle[2] = {raw(CharacterBoneId::LeftAnkle),
                                   raw(CharacterBoneId::RightAnkle)};
    // Estimate the skeleton rest stature so proportion height scales once and
    // does not double-apply when the skeleton was already built at stride.
    const float skeletonStature = std::max(1.0f,
        std::max(rawHead.y + 0.11f, rawHead.y - rawAnkle[0].y + 0.08f));
    const float verticalScale = std::clamp(m.height / skeletonStature, 0.65f,
                                           1.45f);
    auto scaled = [&](const glm::vec3& v) {
        return glm::vec3(v.x, v.y * verticalScale, v.z);
    };
    m.pelvis = scaled(rawPelvis);
    m.spine = scaled(rawSpine);
    m.chest = scaled(rawChest);
    m.neck = scaled(rawNeck);
    m.head = scaled(rawHead);
    const float halfShoulderWidth = std::max(0.06f, m.shoulderWidth * 0.5f);
    // Leg joint centers stay on the skeleton's hip line; wider hips expand
    // the pelvis/waistband shell rather than shifting lower legs sideways.
    const float hipHalfX = std::max(0.04f, std::abs(rawHip[0].x));
    m.shoulder[0] = glm::vec3(halfShoulderWidth,
                              rawShoulder[0].y * verticalScale, 0.0f);
    m.shoulder[1] = glm::vec3(-halfShoulderWidth,
                              rawShoulder[1].y * verticalScale, 0.0f);
    m.shoulder[0].y += p.shoulderHeightOffsetForSide(true);
    m.shoulder[1].y += p.shoulderHeightOffsetForSide(false);
    for (int side = 0; side < 2; ++side) {
        const bool left = side == 0;
        const float sign = left ? 1.0f : -1.0f;
        const float armScale = p.armLengthForSide(left);
        const glm::vec3 upperVec =
            (rawElbow[side] - rawShoulder[side]) * (armScale * p.upperArmScale);
        const glm::vec3 foreVec =
            (rawWrist[side] - rawElbow[side]) * (armScale * p.forearmScale);
        m.elbow[side] = m.shoulder[side] + scaled(upperVec);
        m.wrist[side] = m.elbow[side] + scaled(foreVec);
        m.upperArmLength[side] = glm::length(m.elbow[side] - m.shoulder[side]);
        m.forearmLength[side] = glm::length(m.wrist[side] - m.elbow[side]);
        m.armLength[side] = m.upperArmLength[side] + m.forearmLength[side];

        const float legScale = p.legLengthForSide(left);
        const glm::vec3 thighVec =
            (rawKnee[side] - rawHip[side]) * (legScale * p.thighScale);
        const glm::vec3 calfVec =
            (rawAnkle[side] - rawKnee[side]) * (legScale * p.calfScale);
        m.hip[side] = glm::vec3(sign * hipHalfX,
                                rawHip[side].y * verticalScale,
                                rawHip[side].z * verticalScale);
        m.knee[side] = m.hip[side] + scaled(thighVec);
        m.ankle[side] = m.knee[side] + scaled(calfVec);
        m.thighLength[side] = glm::length(m.knee[side] - m.hip[side]);
        m.lowerLegLength[side] = glm::length(m.ankle[side] - m.knee[side]);
        m.legLength[side] = m.thighLength[side] + m.lowerLegLength[side];
        const float heightRatio = std::max(0.5f, m.height / 1.75f);
        const float fl = finiteOr(footLengthScale[side], 1.0f);
        const float fw = finiteOr(footWidthScale[side], 1.0f);
        m.footLength[side] = 0.26f * heightRatio * std::clamp(fl, 0.65f, 1.5f);
        m.footWidth[side] = 0.10f * heightRatio * std::clamp(fw, 0.65f, 1.5f);
        m.muscleVolume[side] = p.muscleVolumeForSide(left);
    }
    m.torsoLength = std::max(0.05f, m.shoulder[0].y - m.hip[0].y);
    m.sanitize();
    return m;
}

void GarmentBodyMeasurements::sanitize() {
    proportions.sanitize();
    auto clampFinite = [](float& v, float lo, float hi, float fallback) {
        if (!std::isfinite(v)) v = fallback;
        v = std::clamp(v, lo, hi);
    };
    clampFinite(height, 1.0f, 2.4f, 1.75f);
    clampFinite(shoulderWidth, 0.20f, 0.75f, 0.41f);
    clampFinite(chestWidth, 0.16f, 0.70f, 0.30f);
    clampFinite(chestDepth, 0.12f, 0.50f, 0.21f);
    clampFinite(waistWidth, 0.14f, 0.70f, 0.27f);
    clampFinite(waistDepth, 0.10f, 0.50f, 0.19f);
    clampFinite(hipWidth, 0.16f, 0.70f, 0.32f);
    clampFinite(hipDepth, 0.12f, 0.50f, 0.22f);
    for (int side = 0; side < 2; ++side) {
        clampFinite(upperArmLength[side], 0.10f, 0.55f, 0.27f);
        clampFinite(forearmLength[side], 0.08f, 0.50f, 0.24f);
        clampFinite(thighLength[side], 0.15f, 0.70f, 0.45f);
        clampFinite(lowerLegLength[side], 0.15f, 0.70f, 0.42f);
        clampFinite(footLength[side], 0.12f, 0.45f, 0.26f);
        clampFinite(footWidth[side], 0.06f, 0.22f, 0.10f);
        clampFinite(muscleVolume[side], 0.45f, 1.9f, 1.0f);
        armLength[side] = upperArmLength[side] + forearmLength[side];
        legLength[side] = thighLength[side] + lowerLegLength[side];
    }
    clampFinite(torsoLength, 0.20f, 0.90f, 0.52f);
}

bool GarmentBodyMeasurements::validate(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (!proportions.valid()) return fail("body proportions are invalid");
    auto finite = [](float v) { return std::isfinite(v); };
    if (!finite(height) || height < 1.0f || height > 2.4f)
        return fail("body height out of range");
    for (float v : {shoulderWidth, chestWidth, chestDepth, waistWidth,
                    waistDepth, hipWidth, hipDepth}) {
        if (!finite(v) || v <= 0.0f) return fail("invalid body width/depth");
    }
    for (int s = 0; s < 2; ++s) {
        for (float v : {upperArmLength[s], forearmLength[s], thighLength[s],
                        lowerLegLength[s], footLength[s], footWidth[s],
                        muscleVolume[s]}) {
            if (!finite(v) || v <= 0.0f)
                return fail("invalid limb/foot measurement");
        }
    }
    for (const glm::vec3& v : {pelvis, spine, chest, neck, head, shoulder[0],
                               shoulder[1], elbow[0], elbow[1], wrist[0],
                               wrist[1], hip[0], hip[1], knee[0], knee[1],
                               ankle[0], ankle[1]}) {
        if (!finite(v.x) || !finite(v.y) || !finite(v.z))
            return fail("non-finite anatomical landmark");
    }
    return true;
}

float GarmentBodyMeasurements::waistY() const {
    return (pelvis.y + spine.y) * 0.5f + 0.01f;
}

uint64_t GarmentBodyMeasurements::contentHash() const {
    uint64_t hash = 1469598103934665603ull;
    hash = fnvMix(hash, &height, sizeof(height));
    hash = fnvMix(hash, &shoulderWidth, sizeof(shoulderWidth));
    hash = fnvMix(hash, &chestWidth, sizeof(chestWidth));
    hash = fnvMix(hash, &chestDepth, sizeof(chestDepth));
    hash = fnvMix(hash, &waistWidth, sizeof(waistWidth));
    hash = fnvMix(hash, &waistDepth, sizeof(waistDepth));
    hash = fnvMix(hash, &hipWidth, sizeof(hipWidth));
    hash = fnvMix(hash, &hipDepth, sizeof(hipDepth));
    hash = fnvMix(hash, &torsoLength, sizeof(torsoLength));
    for (int s = 0; s < 2; ++s) {
        hash = fnvMix(hash, &shoulder[s], sizeof(glm::vec3));
        hash = fnvMix(hash, &elbow[s], sizeof(glm::vec3));
        hash = fnvMix(hash, &wrist[s], sizeof(glm::vec3));
        hash = fnvMix(hash, &hip[s], sizeof(glm::vec3));
        hash = fnvMix(hash, &knee[s], sizeof(glm::vec3));
        hash = fnvMix(hash, &ankle[s], sizeof(glm::vec3));
        hash = fnvMix(hash, &armLength[s], sizeof(float));
        hash = fnvMix(hash, &legLength[s], sizeof(float));
        hash = fnvMix(hash, &footLength[s], sizeof(float));
        hash = fnvMix(hash, &footWidth[s], sizeof(float));
        hash = fnvMix(hash, &muscleVolume[s], sizeof(float));
    }
    hash = fnvMix(hash, &pelvis, sizeof(glm::vec3));
    hash = fnvMix(hash, &chest, sizeof(glm::vec3));
    return hash;
}
