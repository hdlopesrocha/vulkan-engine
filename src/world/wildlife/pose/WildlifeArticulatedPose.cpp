#include "src/world/wildlife/pose/WildlifeArticulatedPose.hpp"

#include <cmath>
#include <cstring>

namespace {

std::uint64_t hashCombine(std::uint64_t h, std::uint64_t v) {
    h ^= v + 0x9E3779B97F4A7C15ull + (h << 6u) + (h >> 2u);
    return h;
}

std::uint64_t hashFloat(std::uint64_t h, float value) {
    std::uint32_t bits = 0u;
    const float v = std::isfinite(value) ? value : 0.0f;
    std::memcpy(&bits, &v, sizeof(bits));
    return hashCombine(h, static_cast<std::uint64_t>(bits));
}

std::uint64_t hashVec3(std::uint64_t h, const glm::vec3& v) {
    h = hashFloat(h, v.x);
    h = hashFloat(h, v.y);
    return hashFloat(h, v.z);
}

std::uint64_t hashQuat(std::uint64_t h, const glm::quat& q) {
    h = hashFloat(h, q.x);
    h = hashFloat(h, q.y);
    h = hashFloat(h, q.z);
    return hashFloat(h, q.w);
}

std::uint64_t hashTransform(std::uint64_t h, const WildlifeTransform& t) {
    h = hashQuat(h, t.rotation);
    return hashVec3(h, t.translation);
}

} // namespace

const WildlifeJoint* WildlifeArticulatedPose::findJoint(
    WildlifeJointRole role, std::uint8_t limbPair, std::uint8_t segment,
    int side) const {
    for (std::uint8_t i = 0; i < jointCount && i < kWildlifePoseMaxJoints; ++i) {
        const WildlifeJoint& j = joints[i];
        if (!j.active || j.role != role) continue;
        if (limbPair != 255u && j.limbPair != limbPair) continue;
        if (segment != 255u && j.segment != segment) continue;
        if (side != 0 && static_cast<int>(j.side) != side) continue;
        return &j;
    }
    return nullptr;
}

std::uint64_t WildlifeArticulatedPose::cacheHash() const {
    std::uint64_t h = 0xCBF29CE484222325ull;
    h = hashCombine(h, active ? 1u : 0u);
    h = hashCombine(h, lod);
    h = hashCombine(h, contactSolved ? 1u : 0u);
    if (!active) {
        h = hashCombine(h, legacyResting ? 1u : 0u);
        h = hashCombine(h, legacyGrazing ? 1u : 0u);
        h = hashCombine(h, legacyAlert ? 1u : 0u);
        h = hashCombine(h, legacyFlying ? 1u : 0u);
        h = hashFloat(h, legacyGaitAmplitude);
        if (legacyGaitAmplitude > 1.0e-6f)
            h = hashFloat(h, legacyLocomotionPhase);
        return h;
    }

    h = hashCombine(h, static_cast<std::uint64_t>(gaitFamily));
    h = hashCombine(h, static_cast<std::uint64_t>(blendFamily));
    h = hashFloat(h, gaitBlend);
    h = hashFloat(h, gaitWeight);
    h = hashFloat(h, idleWeight);
    if (gaitWeight > 1.0e-6f || flightWeight > 1.0e-6f) {
        h = hashFloat(h, phaseRad);
        h = hashFloat(h, cycleFraction);
    }
    h = hashFloat(h, speedNorm);
    h = hashFloat(h, flightWeight);
    h = hashFloat(h, wingPhaseRad);
    h = hashFloat(h, wingFrequencyScale);
    h = hashFloat(h, gaitStrength);
    h = hashFloat(h, postureGrazing);
    h = hashFloat(h, postureAlert);
    h = hashFloat(h, bodyBobMeters);
    h = hashFloat(h, bodyPitchDeg);
    h = hashFloat(h, bodyRollDeg);
    h = hashCombine(h, stanceFootCount);
    h = hashCombine(h, swingFootCount);
    h = hashCombine(h, terrainContactActive ? 1u : 0u);
    h = hashCombine(h, supportContactCount);
    h = hashCombine(h, supportPartial ? 1u : 0u);
    h = hashCombine(h, supportValid ? 1u : 0u);
    h = hashFloat(h, supportElevationMeters);
    h = hashFloat(h, supportPitchDeg);
    h = hashFloat(h, supportRollDeg);

    h = hashTransform(h, rootTransform);
    for (std::uint8_t i = 0; i < kWildlifeMaxTorsoParts; ++i)
        h = hashTransform(h, torsoTransforms[i]);
    h = hashCombine(h, neckPointCount);
    for (std::uint8_t i = 0; i < neckPointCount &&
                            i < kWildlifeMaxChainNodes; ++i)
        h = hashVec3(h, neckPoints[i]);
    h = hashTransform(h, headTransform);
    for (std::uint8_t i = 0; i < 2u; ++i) {
        h = hashTransform(h, earLocalTransforms[i]);
        h = hashTransform(h, antennaLocalTransforms[i]);
    }
    h = hashTransform(h, insectHeadTransform);
    h = hashTransform(h, insectThoraxTransform);
    h = hashTransform(h, insectAbdomenTransform);
    h = hashTransform(h, spineTransform);

    h = hashCombine(h, tail.valid ? 1u : 0u);
    h = hashCombine(h, tail.nodeCount);
    for (std::uint8_t i = 0; i < tail.nodeCount &&
                            i < kWildlifeMaxChainNodes; ++i) {
        h = hashVec3(h, tail.nodes[i]);
        h = hashQuat(h, tail.segmentRotations[i]);
    }
    h = hashCombine(h, tail.hasTip ? 1u : 0u);
    h = hashTransform(h, tail.tipTransform);

    for (std::uint8_t i = 0; i < kWildlifeMaxLimbPairs * 2; ++i) {
        const WildlifeLimbPose& l = limbs[i];
        h = hashCombine(h, l.valid ? 1u : 0u);
        h = hashCombine(h, l.contactSolved ? 1u : 0u);
        h = hashCombine(h, l.nodeCount);
        for (std::uint8_t n = 0; n < l.nodeCount &&
                                n < kWildlifeMaxLimbNodes; ++n)
            h = hashVec3(h, l.nodes[n]);
        const WildlifeFootPose& f = feet[i];
        h = hashCombine(h, f.valid ? 1u : 0u);
        h = hashCombine(h, f.stance ? 1u : 0u);
        h = hashCombine(h, f.swing ? 1u : 0u);
        h = hashCombine(h, f.contact ? 1u : 0u);
        h = hashCombine(h, f.contactSolved ? 1u : 0u);
        h = hashFloat(h, f.stanceFraction);
        h = hashFloat(h, f.swingProgress);
        h = hashFloat(h, f.liftMeters);
        h = hashFloat(h, f.strideMeters);
        h = hashVec3(h, f.position);
        h = hashVec3(h, f.supportPoint);
        h = hashQuat(h, f.rotation);
        h = hashVec3(h, f.desiredPoint);
        h = hashVec3(h, f.desiredWorldPoint);
        h = hashVec3(h, f.groundNormal);
        h = hashCombine(h, f.groundStatus);
        h = hashCombine(h, f.terrainSampleValid ? 1u : 0u);
        h = hashCombine(h, f.terrainDirectSample ? 1u : 0u);
        h = hashCombine(h, f.terrainContact ? 1u : 0u);
        h = hashCombine(h, f.unreachable ? 1u : 0u);
    }

    for (std::uint8_t i = 0; i < kWildlifeMaxWingPairs * 2; ++i) {
        const WildlifeWingPose& w = wings[i];
        h = hashCombine(h, w.valid ? 1u : 0u);
        h = hashFloat(h, w.extension);
        h = hashFloat(h, w.flapDeg);
        h = hashVec3(h, w.root);
        h = hashVec3(h, w.mid);
        h = hashVec3(h, w.tip);
        h = hashQuat(h, w.rotation);
    }

    h = hashCombine(h, jointCount);
    for (std::uint8_t i = 0; i < jointCount && i < kWildlifePoseMaxJoints; ++i) {
        const WildlifeJoint& j = joints[i];
        h = hashCombine(h, j.active ? 1u : 0u);
        h = hashCombine(h, static_cast<std::uint64_t>(j.role));
        h = hashCombine(h, j.limbPair);
        h = hashCombine(h, static_cast<std::uint64_t>(j.limbId));
        h = hashCombine(h, j.segment);
        h = hashCombine(h, static_cast<std::uint64_t>(
                               static_cast<std::uint8_t>(j.side)));
        h = hashCombine(h, j.parent);
        h = hashQuat(h, j.localRotation);
        h = hashVec3(h, j.localTranslation);
        h = hashQuat(h, j.worldRotation);
        h = hashVec3(h, j.worldTranslation);
    }
    return h;
}
