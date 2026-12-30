#include "src/geometry/character/CharacterAnatomyDeformer.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <map>
#include <set>
#include <string>

#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/character/CharacterMuscleActivationSolver.hpp"
#include "src/core/character/MuscleCatalogue.hpp"
#include "src/core/character/TendonCatalogue.hpp"
#include "src/core/character/FasciaCatalogue.hpp"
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

CharacterBoneId mirrorBoneForDependencies(CharacterBoneId bone) {
    switch (bone) {
        case CharacterBoneId::LeftCarpals: return CharacterBoneId::RightCarpals;
        case CharacterBoneId::LeftMetacarpal1: return CharacterBoneId::RightMetacarpal1;
        case CharacterBoneId::LeftMetacarpal2: return CharacterBoneId::RightMetacarpal2;
        case CharacterBoneId::LeftMetacarpal3: return CharacterBoneId::RightMetacarpal3;
        case CharacterBoneId::LeftMetacarpal4: return CharacterBoneId::RightMetacarpal4;
        case CharacterBoneId::LeftMetacarpal5: return CharacterBoneId::RightMetacarpal5;
        case CharacterBoneId::LeftThumbProximal: return CharacterBoneId::RightThumbProximal;
        case CharacterBoneId::LeftThumbDistal: return CharacterBoneId::RightThumbDistal;
        case CharacterBoneId::LeftIndexProximal: return CharacterBoneId::RightIndexProximal;
        case CharacterBoneId::LeftIndexMiddle: return CharacterBoneId::RightIndexMiddle;
        case CharacterBoneId::LeftIndexDistal: return CharacterBoneId::RightIndexDistal;
        case CharacterBoneId::LeftMiddleProximal: return CharacterBoneId::RightMiddleProximal;
        case CharacterBoneId::LeftMiddleMiddle: return CharacterBoneId::RightMiddleMiddle;
        case CharacterBoneId::LeftMiddleDistal: return CharacterBoneId::RightMiddleDistal;
        case CharacterBoneId::LeftRingProximal: return CharacterBoneId::RightRingProximal;
        case CharacterBoneId::LeftRingMiddle: return CharacterBoneId::RightRingMiddle;
        case CharacterBoneId::LeftRingDistal: return CharacterBoneId::RightRingDistal;
        case CharacterBoneId::LeftLittleProximal: return CharacterBoneId::RightLittleProximal;
        case CharacterBoneId::LeftLittleMiddle: return CharacterBoneId::RightLittleMiddle;
        case CharacterBoneId::LeftLittleDistal: return CharacterBoneId::RightLittleDistal;
        case CharacterBoneId::LeftTarsals: return CharacterBoneId::RightTarsals;
        case CharacterBoneId::LeftMetatarsal1: return CharacterBoneId::RightMetatarsal1;
        case CharacterBoneId::LeftMetatarsal2: return CharacterBoneId::RightMetatarsal2;
        case CharacterBoneId::LeftMetatarsal3: return CharacterBoneId::RightMetatarsal3;
        case CharacterBoneId::LeftMetatarsal4: return CharacterBoneId::RightMetatarsal4;
        case CharacterBoneId::LeftMetatarsal5: return CharacterBoneId::RightMetatarsal5;
        case CharacterBoneId::LeftHalluxProximal: return CharacterBoneId::RightHalluxProximal;
        case CharacterBoneId::LeftHalluxDistal: return CharacterBoneId::RightHalluxDistal;
        case CharacterBoneId::LeftToe2Proximal: return CharacterBoneId::RightToe2Proximal;
        case CharacterBoneId::LeftToe2Middle: return CharacterBoneId::RightToe2Middle;
        case CharacterBoneId::LeftToe2Distal: return CharacterBoneId::RightToe2Distal;
        case CharacterBoneId::LeftToe3Proximal: return CharacterBoneId::RightToe3Proximal;
        case CharacterBoneId::LeftToe3Middle: return CharacterBoneId::RightToe3Middle;
        case CharacterBoneId::LeftToe3Distal: return CharacterBoneId::RightToe3Distal;
        case CharacterBoneId::LeftToe4Proximal: return CharacterBoneId::RightToe4Proximal;
        case CharacterBoneId::LeftToe4Middle: return CharacterBoneId::RightToe4Middle;
        case CharacterBoneId::LeftToe4Distal: return CharacterBoneId::RightToe4Distal;
        case CharacterBoneId::LeftToe5Proximal: return CharacterBoneId::RightToe5Proximal;
        case CharacterBoneId::LeftToe5Middle: return CharacterBoneId::RightToe5Middle;
        case CharacterBoneId::LeftToe5Distal: return CharacterBoneId::RightToe5Distal;
        default: return bone;
    }
}

uint64_t torsoOnlyMask() {
    return characterRegionBit(CharacterRegion::Thorax) |
           characterRegionBit(CharacterRegion::Abdomen) |
           characterRegionBit(CharacterRegion::Neck) |
           characterRegionBit(CharacterRegion::LeftUpperArm) |
           characterRegionBit(CharacterRegion::RightUpperArm);
}

bool rootTransformsEqual(const SkeletonPose& a, const SkeletonPose& b) {
    const auto near = [](float x, float y) {
        return std::abs(x - y) <= 1.0e-6f;
    };
    if (!near(a.rootPosition.x, b.rootPosition.x) ||
        !near(a.rootPosition.y, b.rootPosition.y) ||
        !near(a.rootPosition.z, b.rootPosition.z))
        return false;
    for (int i = 0; i < 4; ++i)
        if (!near(a.rootRotation[i], b.rootRotation[i])) return false;
    return true;
}

SkeletonPose poseWithoutRoot(const SkeletonPose& pose) {
    SkeletonPose p = pose;
    p.rootPosition = glm::vec3(0.0f);
    p.rootRotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    return p;
}

bool localPoseEquals(const SkeletonPose& a, const SkeletonPose& b) {
    const auto near = [](float x, float y) {
        return std::abs(x - y) <= 1.0e-6f;
    };
    for (size_t i = 0; i < kCharacterBoneCount; ++i) {
        for (int c = 0; c < 4; ++c)
            if (!near(a.localRotations[i][c], b.localRotations[i][c]))
                return false;
        for (int c = 0; c < 3; ++c)
            if (!near(a.localOffsets[i][c], b.localOffsets[i][c]))
                return false;
    }
    return true;
}

void applyRootDeltaToPrimitive(CharacterPrimitive& p,
                               const glm::vec3& oldRootPosition,
                               const glm::vec3& newRootPosition,
                               const glm::quat& deltaRotation) {
    p.center = newRootPosition +
               deltaRotation * (p.center - oldRootPosition);
    p.rotation = glm::normalize(deltaRotation * p.rotation);
}

void transformRegionRoot(CharacterPrimitive& p,
                         const glm::vec3& oldRootPosition,
                         const glm::vec3& newRootPosition,
                         const glm::quat& deltaRotation) {
    applyRootDeltaToPrimitive(p, oldRootPosition, newRootPosition,
                              deltaRotation);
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
    model_.clear();
    diagnostics_.reset();
    diagnostics_.configured = true;
    regionDependencies_ = {};
    muscleRegions_.clear();
    lastResolvedActivation_.clear();
    resolvedActivation_.clear();
    lastEffectivePose_ = SkeletonPose{};
    haveResolvedPose_ = false;
    havePoseWorld_ = false;
    muscles_ = MuscleCatalogue::createDefaultHuman();
    tendons_ = TendonCatalogue::createDefaultHuman();
    fascia_ = FasciaCatalogue::createDefaultHuman();

    const auto addBone = [&](CharacterRegion region, CharacterBoneId bone) {
        const size_t r = static_cast<size_t>(region);
        const size_t b = static_cast<size_t>(bone);
        if (r < kCharacterRegionCount && b < kCharacterBoneCount)
            regionDependencies_[r].set(b);
    };
    // Exact owning bones from the rest anatomy (static primitives, joint
    // sleeves, fat/skin/bone/nail anchors), then dynamic catalogue anchors.
    const auto restPrimitives = CharacterAnatomyBuilder::buildAll(
        skeleton_, profile_, SkeletonPose{}, nullptr, 0.0f, 0.0f);
    for (const CharacterPrimitive& p : restPrimitives) {
        addBone(p.region, p.bone);
    }
    for (const MuscleDefinition& m : muscles_) {
        addBone(m.region, m.originBone);
        addBone(m.region, m.insertionBone);
        muscleRegions_[m.id] = m.region;
    }
    for (const TendonDefinition& t : tendons_) {
        addBone(t.region, t.originBone);
        addBone(t.region, t.insertionBone);
    }
    for (const FasciaDefinition& f : fascia_) {
        addBone(f.region, f.boneA);
        addBone(f.region, f.boneB);
    }
    // Joint-bridge and neighboring-bone dependencies: a sleeve spanning a
    // joint must rebuild when either side moves.
    const auto addSide = [&](int side, CharacterRegion upper, CharacterRegion fore,
                             CharacterRegion hand, CharacterRegion thigh,
                             CharacterRegion calf, CharacterRegion foot,
                             CharacterRegion footToes) {
        const bool left = side == 0;
        const auto sh = left ? CharacterBoneId::LeftShoulder
                             : CharacterBoneId::RightShoulder;
        const auto el = left ? CharacterBoneId::LeftElbow
                             : CharacterBoneId::RightElbow;
        const auto wr = left ? CharacterBoneId::LeftWrist
                             : CharacterBoneId::RightWrist;
        const auto hp = left ? CharacterBoneId::LeftHip
                             : CharacterBoneId::RightHip;
        const auto kn = left ? CharacterBoneId::LeftKnee
                             : CharacterBoneId::RightKnee;
        const auto an = left ? CharacterBoneId::LeftAnkle
                             : CharacterBoneId::RightAnkle;
        const auto clav = left ? CharacterBoneId::LeftClavicle
                               : CharacterBoneId::RightClavicle;
        const auto scap = left ? CharacterBoneId::LeftScapula
                               : CharacterBoneId::RightScapula;
        const auto hum = left ? CharacterBoneId::LeftHumerus
                              : CharacterBoneId::RightHumerus;
        const auto rad = left ? CharacterBoneId::LeftRadius
                              : CharacterBoneId::RightRadius;
        const auto uln = left ? CharacterBoneId::LeftUlna
                              : CharacterBoneId::RightUlna;
        for (CharacterBoneId b : {sh, el, clav, scap, hum})
            addBone(CharacterRegion::Thorax, b);
        for (CharacterBoneId b : {sh, el, hum, clav, scap})
            addBone(upper, b);
        for (CharacterBoneId b : {sh, el, wr, rad, uln, hum})
            addBone(fore, b);
        for (CharacterBoneId b : {el, wr})
            addBone(hand, b);
        for (CharacterBoneId b : {hp, kn, CharacterBoneId::Pelvis})
            addBone(thigh, b);
        for (CharacterBoneId b : {hp, kn, an})
            addBone(calf, b);
        for (CharacterBoneId b : {kn, an})
            addBone(foot, b);
        for (CharacterBoneId b : {kn, an})
            addBone(footToes, b);
    };
    addSide(0, CharacterRegion::LeftUpperArm, CharacterRegion::LeftForearm,
            CharacterRegion::LeftHand, CharacterRegion::LeftThigh,
            CharacterRegion::LeftLowerLeg, CharacterRegion::LeftFoot,
            CharacterRegion::LeftFootToes);
    addSide(1, CharacterRegion::RightUpperArm, CharacterRegion::RightForearm,
            CharacterRegion::RightHand, CharacterRegion::RightThigh,
            CharacterRegion::RightLowerLeg, CharacterRegion::RightFoot,
            CharacterRegion::RightFootToes);
    for (CharacterRegion r : {CharacterRegion::Head, CharacterRegion::Face,
                              CharacterRegion::LeftEye, CharacterRegion::RightEye,
                              CharacterRegion::LeftEar, CharacterRegion::RightEar,
                              CharacterRegion::Mouth, CharacterRegion::Nose}) {
        for (CharacterBoneId b : {CharacterBoneId::Head, CharacterBoneId::Neck,
                                  CharacterBoneId::Skull, CharacterBoneId::Mandible,
                                  CharacterBoneId::Cervical1,
                                  CharacterBoneId::Cervical2,
                                  CharacterBoneId::Cervical3})
            addBone(r, b);
    }
    for (CharacterBoneId b : {CharacterBoneId::Neck, CharacterBoneId::Head,
                              CharacterBoneId::Chest, CharacterBoneId::Skull,
                              CharacterBoneId::LeftClavicle,
                              CharacterBoneId::RightClavicle,
                              CharacterBoneId::LeftScapula,
                              CharacterBoneId::RightScapula,
                              CharacterBoneId::Cervical1,
                              CharacterBoneId::Cervical2,
                              CharacterBoneId::Cervical3})
        addBone(CharacterRegion::Neck, b);
    for (CharacterBoneId b : {CharacterBoneId::Chest, CharacterBoneId::Spine,
                              CharacterBoneId::Neck, CharacterBoneId::Thoracic1,
                              CharacterBoneId::Thoracic2, CharacterBoneId::Thoracic3,
                              CharacterBoneId::LeftRibsUpper,
                              CharacterBoneId::RightRibsUpper,
                              CharacterBoneId::LeftRibsLower,
                              CharacterBoneId::RightRibsLower,
                              CharacterBoneId::Sternum,
                              CharacterBoneId::LeftShoulder,
                              CharacterBoneId::RightShoulder})
        addBone(CharacterRegion::Thorax, b);
    for (CharacterBoneId b : {CharacterBoneId::Spine, CharacterBoneId::Pelvis,
                              CharacterBoneId::Chest, CharacterBoneId::Lumbar1,
                              CharacterBoneId::Lumbar2, CharacterBoneId::Lumbar3,
                              CharacterBoneId::LeftHip, CharacterBoneId::RightHip,
                              CharacterBoneId::LeftFemur,
                              CharacterBoneId::RightFemur})
        addBone(CharacterRegion::Abdomen, b);
    for (CharacterBoneId b : {CharacterBoneId::Pelvis, CharacterBoneId::Spine,
                              CharacterBoneId::Sacrum, CharacterBoneId::Lumbar1,
                              CharacterBoneId::Lumbar2, CharacterBoneId::Lumbar3,
                              CharacterBoneId::LeftHip, CharacterBoneId::RightHip,
                              CharacterBoneId::LeftFemur,
                              CharacterBoneId::RightFemur})
        addBone(CharacterRegion::Pelvis, b);
    // Per-digit and per-toe region dependencies.
    for (int side = 0; side < 2; ++side) {
        const bool left = side == 0;
        const auto handBone = [&](CharacterBoneId b) {
            return left ? b : mirrorBoneForDependencies(b);
        };
        const auto footBone = [&](CharacterBoneId b) {
            return left ? b : mirrorBoneForDependencies(b);
        };
        addBone(left ? CharacterRegion::LeftHand : CharacterRegion::RightHand,
                handBone(CharacterBoneId::LeftCarpals));
        for (CharacterBoneId b : {CharacterBoneId::LeftMetacarpal1,
                                  CharacterBoneId::LeftMetacarpal2,
                                  CharacterBoneId::LeftMetacarpal3,
                                  CharacterBoneId::LeftMetacarpal4,
                                  CharacterBoneId::LeftMetacarpal5})
            addBone(left ? CharacterRegion::LeftHand : CharacterRegion::RightHand,
                    handBone(b));
        const CharacterRegion thumbRegion =
            left ? CharacterRegion::LeftThumb : CharacterRegion::RightThumb;
        for (CharacterBoneId b : {CharacterBoneId::LeftWrist,
                                  CharacterBoneId::LeftCarpals,
                                  CharacterBoneId::LeftMetacarpal1,
                                  CharacterBoneId::LeftThumbProximal,
                                  CharacterBoneId::LeftThumbDistal})
            addBone(thumbRegion, handBone(b));
        const CharacterRegion fingerRegionsL[4] = {
            CharacterRegion::LeftIndexFinger, CharacterRegion::LeftMiddleFinger,
            CharacterRegion::LeftRingFinger, CharacterRegion::LeftLittleFinger};
        const CharacterRegion fingerRegionsR[4] = {
            CharacterRegion::RightIndexFinger, CharacterRegion::RightMiddleFinger,
            CharacterRegion::RightRingFinger, CharacterRegion::RightLittleFinger};
        const CharacterBoneId proxB[4] = {
            CharacterBoneId::LeftIndexProximal, CharacterBoneId::LeftMiddleProximal,
            CharacterBoneId::LeftRingProximal, CharacterBoneId::LeftLittleProximal};
        const CharacterBoneId midB[4] = {
            CharacterBoneId::LeftIndexMiddle, CharacterBoneId::LeftMiddleMiddle,
            CharacterBoneId::LeftRingMiddle, CharacterBoneId::LeftLittleMiddle};
        const CharacterBoneId distB[4] = {
            CharacterBoneId::LeftIndexDistal, CharacterBoneId::LeftMiddleDistal,
            CharacterBoneId::LeftRingDistal, CharacterBoneId::LeftLittleDistal};
        const CharacterBoneId metaB[4] = {
            CharacterBoneId::LeftMetacarpal2, CharacterBoneId::LeftMetacarpal3,
            CharacterBoneId::LeftMetacarpal4, CharacterBoneId::LeftMetacarpal5};
        for (int d = 0; d < 4; ++d) {
            const CharacterRegion r = left ? fingerRegionsL[d]
                                           : fingerRegionsR[d];
            for (CharacterBoneId b : {CharacterBoneId::LeftWrist,
                                      CharacterBoneId::LeftCarpals, metaB[d],
                                      proxB[d], midB[d], distB[d]})
                addBone(r, handBone(b));
        }
        const CharacterRegion footRegion =
            left ? CharacterRegion::LeftFoot : CharacterRegion::RightFoot;
        const CharacterRegion toeRegion =
            left ? CharacterRegion::LeftFootToes : CharacterRegion::RightFootToes;
        for (CharacterBoneId b : {CharacterBoneId::LeftAnkle,
                                  CharacterBoneId::LeftTarsals,
                                  CharacterBoneId::LeftMetatarsal1,
                                  CharacterBoneId::LeftMetatarsal2,
                                  CharacterBoneId::LeftMetatarsal3,
                                  CharacterBoneId::LeftMetatarsal4,
                                  CharacterBoneId::LeftMetatarsal5,
                                  CharacterBoneId::LeftHalluxProximal,
                                  CharacterBoneId::LeftHalluxDistal})
            addBone(footRegion, footBone(b));
        for (CharacterBoneId b : {CharacterBoneId::LeftAnkle,
                                  CharacterBoneId::LeftTarsals,
                                  CharacterBoneId::LeftMetatarsal1,
                                  CharacterBoneId::LeftHalluxProximal,
                                  CharacterBoneId::LeftHalluxDistal})
            addBone(toeRegion, footBone(b));
        for (int t = 0; t < 4; ++t) {
            const CharacterBoneId prox[4] = {
                CharacterBoneId::LeftToe2Proximal, CharacterBoneId::LeftToe3Proximal,
                CharacterBoneId::LeftToe4Proximal, CharacterBoneId::LeftToe5Proximal};
            const CharacterBoneId mid[4] = {
                CharacterBoneId::LeftToe2Middle, CharacterBoneId::LeftToe3Middle,
                CharacterBoneId::LeftToe4Middle, CharacterBoneId::LeftToe5Middle};
            const CharacterBoneId dist[4] = {
                CharacterBoneId::LeftToe2Distal, CharacterBoneId::LeftToe3Distal,
                CharacterBoneId::LeftToe4Distal, CharacterBoneId::LeftToe5Distal};
            for (CharacterBoneId b : {CharacterBoneId::LeftTarsals,
                                      CharacterBoneId::LeftMetatarsal1,
                                      prox[t], mid[t], dist[t]})
                addBone(toeRegion, footBone(b));
        }
    }
    return true;
}

void CharacterAnatomyDeformer::setProfile(const CharacterAnatomyProfile& profile,
                                           uint64_t dirtyRegionMask) {
    profile_ = profile;
    profile_.sanitize();
    haveResolvedPose_ = false;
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
    using Clock = std::chrono::steady_clock;
    const auto updateStart = Clock::now();
    diagnostics_.updateCount++;

    // Resolve the deterministic activation model once per update and pass the
    // resolved map to region builders so incremental rebuilds stay cheap.
    // Pure root motion (and unchanged poses with the same explicit overrides)
    // leaves all route lengths invariant, so reuse the cached resolution.
    const SkeletonPose effectiveForActivation =
        CharacterAnatomyBuilder::effectivePose(skeleton_, profile_, pose,
                                               timeSeconds);
    const SkeletonPose localEffective = poseWithoutRoot(effectiveForActivation);
    const bool reuseActivation =
        havePose_ && haveResolvedPose_ &&
        localPoseEquals(localEffective, lastEffectivePose_) &&
        activationEquals(activation);
    if (!reuseActivation) {
        const auto resolution = CharacterMuscleActivationSolver::resolve(
            skeleton_, profile_, effectiveForActivation, activation, &muscles_);
        resolvedActivation_ = resolution.effective;
        lastEffectivePose_ = localEffective;
        haveResolvedPose_ = true;
    }
    diagnostics_.lastActivationResolvedCount =
        static_cast<uint32_t>(resolvedActivation_.size());

    uint64_t rebuildMask = dirtyMask_;
    if (forceAll || !havePose_) rebuildMask = kAllCharacterRegionsMask;

    const auto world = skeleton_.evaluateWorld(pose);
    bool poseChanged = false;
    bool rootChanged = false;
    glm::quat rootDeltaRotation(1.0f, 0.0f, 0.0f, 0.0f);
    if (havePose_ && !forceAll && !poseEquals(lastPose_, pose)) {
        poseChanged = true;
        rootChanged = !rootTransformsEqual(lastPose_, pose);
        if (rootChanged) {
            rootDeltaRotation = glm::normalize(
                glm::normalize(pose.rootRotation) *
                glm::conjugate(glm::normalize(lastPose_.rootRotation)));
        }
        // Compare bone transforms with the root global transform stripped:
        // pure root motion is handled by a cheap rigid transform of cached
        // primitives, while local joint changes dirty only dependencies.
        const auto oldLocalWorld = skeleton_.evaluateWorld(
            poseWithoutRoot(lastPose_));
        const auto newLocalWorld = skeleton_.evaluateWorld(
            poseWithoutRoot(pose));
        std::bitset<kCharacterBoneCount> changedBones;
        for (size_t b = 0; b < kCharacterBoneCount; ++b) {
            const glm::mat4& a = newLocalWorld[b];
            const glm::mat4& c = oldLocalWorld[b];
            float diff = 0.0f;
            for (int col = 0; col < 4; ++col) {
                for (int row = 0; row < 4; ++row) {
                    diff = std::max(diff,
                        std::abs(a[col][row] - c[col][row]));
                }
            }
            if (diff > 1.0e-6f) changedBones.set(b);
        }
        if (changedBones.any()) {
            for (size_t ri = 0; ri < kCharacterRegionCount; ++ri) {
                if ((regionDependencies_[ri] & changedBones).any()) {
                    rebuildMask |= uint64_t{1} << ri;
                }
            }
        }
    }
    // Activation changes only dirty the regions containing changed muscles.
    if (havePose_) {
        const auto& next = resolvedActivation_.entries();
        if (next.size() != lastResolvedActivation_.size()) {
            bool mapped = true;
            for (const auto& [id, v] : next) {
                const auto it = lastResolvedActivation_.find(id);
                const bool differs = it == lastResolvedActivation_.end() ||
                    std::abs(it->second - v) > 1.0e-6f;
                if (!differs) continue;
                const auto regionIt = muscleRegions_.find(id);
                if (regionIt == muscleRegions_.end()) {
                    mapped = false;
                    break;
                }
                rebuildMask |= characterRegionBit(regionIt->second);
            }
            if (!mapped) rebuildMask = kAllCharacterRegionsMask;
        } else {
            for (const auto& [id, v] : next) {
                const auto it = lastResolvedActivation_.find(id);
                if (it != lastResolvedActivation_.end() &&
                    std::abs(it->second - v) <= 1.0e-6f)
                    continue;
                const auto regionIt = muscleRegions_.find(id);
                if (it != lastResolvedActivation_.end() &&
                    regionIt != muscleRegions_.end()) {
                    rebuildMask |= characterRegionBit(regionIt->second);
                } else {
                    rebuildMask = kAllCharacterRegionsMask;
                    break;
                }
            }
        }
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
    if (forceAll || !havePose_) rebuildMask = kAllCharacterRegionsMask;

    // Rigid root motion: cached primitives of unaffected regions are shifted
    // and rotated analytically instead of regenerating their anatomy.
    if (havePose_ && rootChanged && !forceAll &&
        rebuildMask != kAllCharacterRegionsMask) {
        for (size_t ri = 0; ri < kCharacterRegionCount; ++ri) {
            if ((rebuildMask & (uint64_t{1} << ri)) != 0ull) continue;
            for (CharacterPrimitive& p : regionPrimitives_[ri]) {
                transformRegionRoot(p, lastPose_.rootPosition,
                                    pose.rootPosition, rootDeltaRotation);
            }
        }
        diagnostics_.rootTransformUpdates++;
    }

    diagnostics_.lastRebuiltRegions.clear();
    uint32_t rebuiltCount = 0;
    float regionMs = 0.0f;
    if (rebuildMask == kAllCharacterRegionsMask) {
        // Full-body rebuilds use one builder pass (shared stage setup and
        // global muscle-to-skin contour list) instead of invoking the
        // builder separately for every region, then partition the result
        // back into the granular region cache in the original order.
        const auto r0 = Clock::now();
        std::vector<CharacterPrimitive> built =
            CharacterAnatomyBuilder::buildAll(
                skeleton_, profile_, pose, &resolvedActivation_,
                timeSeconds, effectiveBreath, true, &muscles_, &tendons_,
                &fascia_);
        regionMs = std::chrono::duration<float, std::milli>(
            Clock::now() - r0).count();
        for (auto& list : regionPrimitives_) list.clear();
        for (CharacterPrimitive& p : built) {
            const size_t ri = static_cast<size_t>(p.region);
            if (ri < kCharacterRegionCount)
                regionPrimitives_[ri].push_back(std::move(p));
        }
        for (size_t ri = 0; ri < kCharacterRegionCount; ++ri) {
            diagnostics_.regionVersions[ri]++;
            diagnostics_.totalRegionRebuilds++;
            diagnostics_.lastRebuiltRegions.push_back(
                static_cast<CharacterRegion>(ri));
        }
        rebuiltCount = static_cast<uint32_t>(kCharacterRegionCount);
    } else {
        uint32_t dirtyRegionCount = 0u;
        for (size_t ri = 0; ri < kCharacterRegionCount; ++ri)
            if ((rebuildMask & (uint64_t{1} << ri)) != 0ull) ++dirtyRegionCount;
        if (dirtyRegionCount > 6u) {
            // Above a small number of dirty regions, one full builder pass is
            // cheaper than invoking the builder once per region (its static
            // stages are shared); partition and keep only the dirty regions.
            const auto r0 = Clock::now();
            std::vector<CharacterPrimitive> built =
                CharacterAnatomyBuilder::buildAll(
                    skeleton_, profile_, pose, &resolvedActivation_,
                    timeSeconds, effectiveBreath, true, &muscles_, &tendons_,
                    &fascia_);
            regionMs = std::chrono::duration<float, std::milli>(
                Clock::now() - r0).count();
            std::array<std::vector<CharacterPrimitive>, kCharacterRegionCount>
                partitioned;
            for (CharacterPrimitive& p : built) {
                const size_t ri = static_cast<size_t>(p.region);
                if (ri < kCharacterRegionCount)
                    partitioned[ri].push_back(std::move(p));
            }
            for (size_t ri = 0; ri < kCharacterRegionCount; ++ri) {
                if ((rebuildMask & (uint64_t{1} << ri)) == 0ull) continue;
                regionPrimitives_[ri] = std::move(partitioned[ri]);
                diagnostics_.regionVersions[ri]++;
                diagnostics_.totalRegionRebuilds++;
                diagnostics_.lastRebuiltRegions.push_back(
                    static_cast<CharacterRegion>(ri));
                ++rebuiltCount;
            }
        } else {
            for (size_t ri = 0; ri < kCharacterRegionCount; ++ri) {
                if ((rebuildMask & (uint64_t{1} << ri)) == 0ull) continue;
                const auto region = static_cast<CharacterRegion>(ri);
                const auto r0 = Clock::now();
                regionPrimitives_[ri] = CharacterAnatomyBuilder::buildRegion(
                    skeleton_, profile_, region, pose, &resolvedActivation_,
                    timeSeconds, effectiveBreath, true, &muscles_, &tendons_,
                    &fascia_);
                regionMs += std::chrono::duration<float, std::milli>(
                    Clock::now() - r0).count();
                diagnostics_.regionVersions[ri]++;
                diagnostics_.totalRegionRebuilds++;
                diagnostics_.lastRebuiltRegions.push_back(region);
                ++rebuiltCount;
            }
        }
    }
    const auto model0 = Clock::now();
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
        model_.build(allPrimitives_,
                     profile_.morphology.effectiveSurfaceBlendScale());
    }
    diagnostics_.lastModelBuildMs =
        std::chrono::duration<float, std::milli>(Clock::now() - model0).count();
    diagnostics_.lastRegionBuildMs = regionMs;
    diagnostics_.accumulatedRegionBuildMs += regionMs;
    if (rebuiltCount == kCharacterRegionCount &&
        (forceAll || !havePose_)) {
        diagnostics_.fullUnitaryRebuilds++;
    } else if (rebuiltCount > 0 && poseChanged) {
        diagnostics_.partialPoseRebuilds++;
    }
    diagnostics_.lastRebuiltRegionCount = rebuiltCount;
    diagnostics_.totalPrimitiveCount =
        static_cast<uint32_t>(allPrimitives_.size());
    diagnostics_.lastUpdateMs = std::chrono::duration<float, std::milli>(
        Clock::now() - updateStart).count();
    dirtyMask_ = 0;
    lastPose_ = pose;
    lastPoseWorld_ = world;
    havePoseWorld_ = true;
    havePose_ = true;
    if (activation) lastActivation_ = activation->entries();
    else lastActivation_.clear();
    lastResolvedActivation_ = resolvedActivation_.entries();
    lastBreathing_ = effectiveBreath;
    lastTime_ = timeSeconds;
    return true;
}

float CharacterAnatomyDeformer::evaluateSdf(const glm::vec3& point,
                                             uint64_t layerMask) const {
    if (!model_.valid() || layerMask == 0u) return 1.0e30f;
    return model_.evaluate(point, layerMask);
}

float CharacterAnatomyDeformer::evaluateLayerSdf(
    const glm::vec3& point, AnatomicalLayer layer) const {
    if (!model_.valid()) return 1.0e30f;
    return model_.evaluateLayer(point, layer);
}

void CharacterAnatomyDeformer::evaluateLayerDistances(
    const glm::vec3& point,
    std::array<float, kAnatomicalLayerCount>& outDistances) const {
    if (!model_.valid()) {
        outDistances.fill(1.0e30f);
        return;
    }
    model_.evaluateLayerDistances(point, outDistances);
}

bool CharacterAnatomyDeformer::evaluateNormal(const glm::vec3& point,
                                              glm::vec3& outNormal,
                                              uint64_t layerMask) const {
    if (!model_.valid() || layerMask == 0u) return false;
    return model_.evaluateNormal(point, outNormal, layerMask, 0.0007f);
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
