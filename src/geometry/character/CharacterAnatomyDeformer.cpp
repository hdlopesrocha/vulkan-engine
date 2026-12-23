#include "src/geometry/character/CharacterAnatomyDeformer.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <string>

#include "src/core/character/CharacterSkeleton.hpp"
#include "src/geometry/character/CharacterAnatomyBuilder.hpp"
#include "src/geometry/character/CharacterGeometryTemplate.hpp"

namespace {

uint64_t torsoAndUpperBodyMask() {
    uint64_t mask = 0;
    auto add = [&](CharacterRegion r) { mask |= characterRegionBit(r); };
    add(CharacterRegion::Thorax);
    add(CharacterRegion::Abdomen);
    add(CharacterRegion::Neck);
    add(CharacterRegion::Head);
    add(CharacterRegion::Face);
    add(CharacterRegion::LeftEye);
    add(CharacterRegion::RightEye);
    add(CharacterRegion::LeftEar);
    add(CharacterRegion::RightEar);
    add(CharacterRegion::Mouth);
    add(CharacterRegion::Nose);
    add(CharacterRegion::LeftUpperArm);
    add(CharacterRegion::RightUpperArm);
    add(CharacterRegion::LeftForearm);
    add(CharacterRegion::RightForearm);
    add(CharacterRegion::LeftHand);
    add(CharacterRegion::RightHand);
    for (uint32_t r = static_cast<uint32_t>(CharacterRegion::LeftThumb);
         r <= static_cast<uint32_t>(CharacterRegion::RightLittleFinger); ++r) {
        mask |= uint64_t{1} << r;
    }
    return mask;
}

uint64_t torsoOnlyMask() {
    return characterRegionBit(CharacterRegion::Thorax) |
           characterRegionBit(CharacterRegion::Abdomen) |
           characterRegionBit(CharacterRegion::Neck) |
           characterRegionBit(CharacterRegion::LeftUpperArm) |
           characterRegionBit(CharacterRegion::RightUpperArm);
}

}  // namespace

bool CharacterAnatomyDeformer::configure(
    const CharacterSkeleton& skeleton, const CharacterAnatomyProfile& profile) {
    skeleton_ = skeleton;
    profile_ = profile;
    profile_.sanitize();
    configured_ = true;
    dirtyMask_ = kAllCharacterRegionsMask;
    havePose_ = false;
    lastActivation_.clear();
    lastBreathing_ = -1.0f;
    lastTime_ = 0.0f;
    for (auto& v : regionPrimitives_) v.clear();
    allPrimitives_.clear();
    diagnostics_.reset();
    diagnostics_.configured = true;
    return true;
}

void CharacterAnatomyDeformer::setProfile(const CharacterAnatomyProfile& profile,
                                           uint64_t dirtyRegionMask) {
    profile_ = profile;
    profile_.sanitize();
    dirtyMask_ |= dirtyRegionMask;
}

void CharacterAnatomyDeformer::setSkeleton(const CharacterSkeleton& skeleton) {
    skeleton_ = skeleton;
    dirtyMask_ |= kAllCharacterRegionsMask;
}

void CharacterAnatomyDeformer::invalidateRegion(CharacterRegion region) {
    dirtyMask_ |= characterRegionBit(region);
}

void CharacterAnatomyDeformer::invalidateAll() {
    dirtyMask_ |= kAllCharacterRegionsMask;
}

const std::vector<CharacterPrimitive>&
CharacterAnatomyDeformer::regionPrimitives(CharacterRegion region) const {
    static const std::vector<CharacterPrimitive> kEmpty;
    const size_t index = static_cast<size_t>(region);
    if (index >= kCharacterRegionCount) return kEmpty;
    return regionPrimitives_[index];
}

bool CharacterAnatomyDeformer::poseEquals(const SkeletonPose& a,
                                           const SkeletonPose& b) const {
    const auto near = [](float x, float y) {
        return std::abs(x - y) <= 1.0e-6f;
    };
    if (!near(a.rootPosition.x, b.rootPosition.x) ||
        !near(a.rootPosition.y, b.rootPosition.y) ||
        !near(a.rootPosition.z, b.rootPosition.z))
        return false;
    for (int i = 0; i < 4; ++i) {
        if (!near(a.rootRotation[i], b.rootRotation[i])) return false;
    }
    for (size_t i = 0; i < kCharacterBoneCount; ++i) {
        for (int c = 0; c < 4; ++c) {
            if (!near(a.localRotations[i][c], b.localRotations[i][c]))
                return false;
        }
        for (int c = 0; c < 3; ++c) {
            if (!near(a.localOffsets[i][c], b.localOffsets[i][c]))
                return false;
        }
    }
    return true;
}

bool CharacterAnatomyDeformer::activationEquals(
    const MuscleActivationState* activation) const {
    if (!activation) return lastActivation_.empty();
    if (activation->entries().size() != lastActivation_.size()) return false;
    auto itA = activation->entries().begin();
    auto itB = lastActivation_.begin();
    for (; itA != activation->entries().end(); ++itA, ++itB) {
        if (itA->first != itB->first ||
            std::abs(itA->second - itB->second) > 1.0e-6f)
            return false;
    }
    return true;
}

bool CharacterAnatomyDeformer::update(const SkeletonPose& pose,
                                       const MuscleActivationState* activation,
                                       float timeSeconds, float breathing,
                                       bool forceAll) {
    if (!configured_) return false;
    diagnostics_.updateCount++;

    uint64_t rebuildMask = dirtyMask_;
    if (forceAll) rebuildMask = kAllCharacterRegionsMask;
    if (!havePose_) {
        rebuildMask = kAllCharacterRegionsMask;
    } else if (!poseEquals(lastPose_, pose)) {
        // Pose changes propagate kinematically through descendants; rebuild
        // all regions (incremental path is for profile/fat/region edits and
        // micro-motion).
        rebuildMask = kAllCharacterRegionsMask;
    }
    if (!activationEquals(activation)) {
        rebuildMask |= kAllCharacterRegionsMask;
    }
    const float effectiveBreath = breathing >= 0.0f ? breathing : -1.0f;
    if (havePose_) {
        const float breathDelta = std::abs(
            (effectiveBreath < 0.0f ? lastBreathing_ : effectiveBreath) -
            lastBreathing_);
        const bool timeChanged =
            std::abs(timeSeconds - lastTime_) > 1.0e-6f;
        if (timeChanged && profile_.microMotionEnabled) {
            rebuildMask |= torsoAndUpperBodyMask();
        }
        if (breathDelta > 1.0e-6f && effectiveBreath >= 0.0f) {
            rebuildMask |= torsoOnlyMask();
        }
    }

    diagnostics_.lastRebuiltRegions.clear();
    uint32_t rebuiltCount = 0;
    for (size_t ri = 0; ri < kCharacterRegionCount; ++ri) {
        if ((rebuildMask & (uint64_t{1} << ri)) == 0ull) continue;
        const auto region = static_cast<CharacterRegion>(ri);
        regionPrimitives_[ri] = CharacterAnatomyBuilder::buildRegion(
            skeleton_, profile_, region, pose, activation, timeSeconds,
            effectiveBreath);
        diagnostics_.regionVersions[ri]++;
        diagnostics_.totalRegionRebuilds++;
        diagnostics_.lastRebuiltRegions.push_back(region);
        ++rebuiltCount;
    }
    if (rebuiltCount > 0 || allPrimitives_.empty()) {
        allPrimitives_.clear();
        size_t total = 0;
        for (const auto& list : regionPrimitives_) total += list.size();
        allPrimitives_.reserve(total);
        diagnostics_.layerCounts.fill(0);
        for (const auto& list : regionPrimitives_) {
            for (const CharacterPrimitive& p : list) {
                allPrimitives_.push_back(p);
                const size_t li = static_cast<size_t>(p.layer);
                if (li < kAnatomicalLayerCount)
                    diagnostics_.layerCounts[li]++;
            }
        }
        diagnostics_.version++;
    }
    diagnostics_.lastRebuiltRegionCount = rebuiltCount;
    diagnostics_.totalPrimitiveCount =
        static_cast<uint32_t>(allPrimitives_.size());
    dirtyMask_ = 0;
    lastPose_ = pose;
    havePose_ = true;
    if (activation) lastActivation_ = activation->entries();
    else lastActivation_.clear();
    lastBreathing_ = effectiveBreath;
    lastTime_ = timeSeconds;
    return true;
}

float CharacterAnatomyDeformer::evaluateSdf(const glm::vec3& point,
                                             uint32_t layerMask) const {
    if (allPrimitives_.empty() || layerMask == 0u) return 1.0e30f;
    std::array<float, kAnatomicalLayerCount> layerDistance;
    layerDistance.fill(1.0e30f);
    std::array<bool, kAnatomicalLayerCount> used{};
    for (const CharacterPrimitive& p : allPrimitives_) {
        const size_t li = static_cast<size_t>(p.layer);
        if (li >= kAnatomicalLayerCount) continue;
        if ((layerMask & (1u << li)) == 0u) continue;
        const float d = CharacterGeometryTemplate::evaluatePrimitive(p, point);
        if (!used[li]) {
            layerDistance[li] = d;
            used[li] = true;
        } else if (p.blendRadius > 0.0f) {
            layerDistance[li] = CharacterGeometryTemplate::smoothMinDistance(
                layerDistance[li], d, p.blendRadius);
        } else {
            layerDistance[li] = std::min(layerDistance[li], d);
        }
    }
    float result = 1.0e30f;
    for (size_t li = 0; li < kAnatomicalLayerCount; ++li) {
        if (used[li]) result = std::min(result, layerDistance[li]);
    }
    return result;
}

float CharacterAnatomyDeformer::evaluateLayerSdf(
    const glm::vec3& point, AnatomicalLayer layer) const {
    const size_t wanted = static_cast<size_t>(layer);
    if (wanted >= kAnatomicalLayerCount) return 1.0e30f;
    float result = 1.0e30f;
    bool used = false;
    for (const CharacterPrimitive& p : allPrimitives_) {
        if (p.layer != layer) continue;
        const float d = CharacterGeometryTemplate::evaluatePrimitive(p, point);
        if (!used) {
            result = d;
            used = true;
        } else if (p.blendRadius > 0.0f) {
            result = CharacterGeometryTemplate::smoothMinDistance(
                result, d, p.blendRadius);
        } else {
            result = std::min(result, d);
        }
    }
    return result;
}

void CharacterAnatomyDeformer::evaluateLayerDistances(
    const glm::vec3& point,
    std::array<float, kAnatomicalLayerCount>& outDistances) const {
    outDistances.fill(1.0e30f);
    std::array<bool, kAnatomicalLayerCount> used{};
    for (const CharacterPrimitive& p : allPrimitives_) {
        const size_t li = static_cast<size_t>(p.layer);
        if (li >= kAnatomicalLayerCount) continue;
        const float d = CharacterGeometryTemplate::evaluatePrimitive(p, point);
        if (!used[li]) {
            outDistances[li] = d;
            used[li] = true;
        } else if (p.blendRadius > 0.0f) {
            outDistances[li] = CharacterGeometryTemplate::smoothMinDistance(
                outDistances[li], d, p.blendRadius);
        } else {
            outDistances[li] = std::min(outDistances[li], d);
        }
    }
}

bool CharacterAnatomyDeformer::evaluateNormal(const glm::vec3& point,
                                              glm::vec3& outNormal,
                                              uint32_t layerMask) const {
    if (allPrimitives_.empty()) return false;
    const float eps = 0.0007f;
    const float f0 = evaluateSdf(point, layerMask);
    const float fx = evaluateSdf(point + glm::vec3(eps, 0.0f, 0.0f), layerMask);
    const float fy = evaluateSdf(point + glm::vec3(0.0f, eps, 0.0f), layerMask);
    const float fz = evaluateSdf(point + glm::vec3(0.0f, 0.0f, eps), layerMask);
    glm::vec3 gradient(fx - f0, fy - f0, fz - f0);
    const float len = glm::length(gradient);
    if (!(len > 1.0e-10f)) return false;
    outNormal = gradient / len;
    return true;
}

float CharacterAnatomyDeformer::conservativeStep(float approximateDistance,
                                                 float errorBound,
                                                 float lipschitzBound) {
    if (!std::isfinite(approximateDistance)) return 0.0f;
    const float error = std::isfinite(errorBound)
        ? std::max(errorBound, 0.0f) : 0.0f;
    const float lip = std::isfinite(lipschitzBound)
        ? std::max(lipschitzBound, 1.0e-4f) : 1.0f;
    return std::max(0.0f, std::abs(approximateDistance) - error) / lip;
}
