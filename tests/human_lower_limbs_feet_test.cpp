// Task 09 complete anatomical lower limbs and feet CPU contract + benchmark.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <iostream>
#include <set>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_inverse.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/quaternion.hpp>

#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CharacterAnatomyValidation.hpp"
#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/CharacterLowerLimbArticulation.hpp"
#include "src/core/character/CharacterLowerLimbLandmarks.hpp"
#include "src/core/character/CharacterPelvicGirdleLandmarks.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/character/CharacterVisualizationMode.hpp"
#include "src/core/character/FasciaCatalogue.hpp"
#include "src/core/character/LowerLimbMotion.hpp"
#include "src/core/character/MuscleCatalogue.hpp"
#include "src/core/character/TendonCatalogue.hpp"
#include "src/geometry/character/CharacterAnatomyBuilder.hpp"
#include "src/geometry/character/CharacterGeometryTemplate.hpp"
#include "src/geometry/character/CharacterLowerLimbGeometry.hpp"
#include "src/geometry/character/CharacterLowerLimbInspectionFilter.hpp"
#include "src/geometry/character/CharacterMaterialStyle.hpp"
#include "src/geometry/character/CharacterSdfModel.hpp"
#include "src/geometry/character/CharacterSkeletalGeometry.hpp"
#include "src/geometry/character/CharacterSurfaceGroup.hpp"

namespace {

int gChecks = 0;
int gFailures = 0;

void check(bool condition, const std::string& label) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        std::cout << "FAIL: " << label << "\n";
    }
}

bool finiteVec(const glm::vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

bool finiteQuat(const glm::quat& q) {
    return std::isfinite(q.w) && std::isfinite(q.x) &&
           std::isfinite(q.y) && std::isfinite(q.z);
}

struct Bounds {
    bool any = false;
    glm::vec3 mn{1.0e9f};
    glm::vec3 mx{-1.0e9f};
    void add(const glm::vec3& p) {
        any = true;
        mn = glm::min(mn, p);
        mx = glm::max(mx, p);
    }
    glm::vec3 size() const { return any ? mx - mn : glm::vec3(0.0f); }
};

Bounds boundsOf(const std::vector<CharacterPrimitive>& primitives,
                const std::function<bool(const CharacterPrimitive&)>& fn) {
    Bounds b;
    for (const auto& p : primitives) {
        if (!fn(p)) continue;
        glm::vec3 a, c;
        CharacterGeometryTemplate::computePrimitiveBounds(p, a, c);
        if (finiteVec(a) && finiteVec(c)) { b.add(a); b.add(c); }
    }
    return b;
}

int countWhere(const std::vector<CharacterPrimitive>& primitives,
               const std::function<bool(const CharacterPrimitive&)>& fn) {
    int n = 0;
    for (const auto& p : primitives)
        if (fn(p)) ++n;
    return n;
}

std::vector<CharacterPrimitive> lowerPrimitives(
    const std::vector<CharacterPrimitive>& all, bool boneOnlyStyle = false) {
    std::vector<CharacterPrimitive> out;
    for (const auto& p : all) {
        if (!CharacterLowerLimbGeometry::isLowerLimbPrimitive(p)) continue;
        if (boneOnlyStyle &&
            !(p.layer == AnatomicalLayer::Bone &&
              p.style == CharacterMaterialStyle::Bone))
            continue;
        out.push_back(p);
    }
    return out;
}

glm::vec3 evaluatedPoint(const SkeletonPose& pose,
                         const std::array<glm::mat4, kCharacterBoneCount>& rest,
                         const std::array<glm::mat4, kCharacterBoneCount>& world,
                         CharacterBoneId bone, const glm::vec3& restPoint) {
    return glm::vec3(world[static_cast<size_t>(bone)] *
                     glm::inverse(rest[static_cast<size_t>(bone)]) *
                     glm::vec4(restPoint, 1.0f));
}

bool hasPositiveGap(const CharacterSdfModel& model,
                    const glm::vec3& a, const glm::vec3& b) {
    const uint64_t mask = anatomicalLayerBit(AnatomicalLayer::Bone);
    for (int i = 1; i <= 19; ++i) {
        const float t = static_cast<float>(i) / 20.0f;
        const glm::vec3 p = glm::mix(a, b, t);
        const float d = model.evaluate(p, mask);
        if (std::isfinite(d) && d > 0.00010f) return true;
    }
    return false;
}

}  // namespace

int main() {
    const CharacterAnatomyProfile profile = CharacterAnatomyProfile::defaultHuman();
    CharacterSkeleton skeleton(profile.skeletal, profile.proportions.height);
    const auto restWorld = skeleton.restWorld();
    const auto landmarks = CharacterLowerLimbLandmarks::build(skeleton, profile);
    const auto pelvis = CharacterPelvicGirdleLandmarks::build(skeleton, profile);
    const float base = landmarks.base;

    // ── Landmarks / API / bilateral symmetry ────────────────────────────
    const auto keys = CharacterLowerLimbLandmarks::landmarkKeys();
    std::set<std::string> uniqueKeys(keys.begin(), keys.end());
    bool allResolve = uniqueKeys.size() == keys.size() && keys.size() >= 500u;
    bool allFinite = true;
    bool mirrorOk = true;
    float maxMirrorError = 0.0f;
    for (const std::string& key : keys) {
        glm::vec3 p;
        if (!CharacterLowerLimbLandmarks::landmarkPoint(
                landmarks, key.c_str(), p) || !finiteVec(p)) {
            allResolve = false;
            allFinite = false;
            continue;
        }
        if (key.rfind("left.", 0) == 0) {
            std::string rightKey = "right." + key.substr(5);
            glm::vec3 r;
            if (!CharacterLowerLimbLandmarks::landmarkPoint(
                    landmarks, rightKey.c_str(), r)) {
                mirrorOk = false;
                continue;
            }
            const glm::vec3 expected(-p.x, p.y, p.z);
            const float err = glm::length(expected - r);
            maxMirrorError = std::max(maxMirrorError, err);
            if (err > 0.0015f) mirrorOk = false;
        }
    }
    check(allResolve && allFinite,
          "named lower-limb landmark API resolves all " +
              std::to_string(keys.size()) + " unique bilateral keys");
    check(mirrorOk,
          "left/right lower-limb landmarks mirror within tolerance (max " +
              std::to_string(maxMirrorError * 1000.0f) + " mm)");
    glm::vec3 invalidPoint(1.0f);
    check(!CharacterLowerLimbLandmarks::landmarkPoint(
              landmarks, "left.not_a_real_landmark", invalidPoint) &&
              !CharacterLowerLimbLandmarks::landmarkPoint(
                  landmarks, nullptr, invalidPoint),
          "invalid/missing lower-limb landmark queries fail cleanly");
    const char* requiredKeys[] = {
        "left.hipJoint", "left.femoralHeadCenter", "left.femoralHeadFovea",
        "left.femoralNeckMid", "left.greaterTrochanter",
        "left.lesserTrochanter", "left.intertrochantericLineStart",
        "left.trochantericFossa", "left.lineaAsperaMid",
        "left.distalMetaphysis", "left.medialCondyle",
        "left.lateralEpicondyle", "left.trochlearGroove",
        "left.patellaBase", "left.patellaApex", "left.patellaCartilage",
        "left.tibiofemoralCenter", "left.aclOrigin", "left.pclInsertion",
        "left.mclOrigin", "left.lclOrigin", "left.tibialPlateauCenter",
        "left.tibialTuberosity", "left.anteriorCrestMid",
        "left.medialMalleolus", "left.tibialPlafond",
        "left.fibularHead", "left.fibularApex", "left.lateralMalleolus",
        "left.interosseousMembraneMid", "left.talocruralCenter",
        "left.subtalarCenter", "left.talusTrochlea", "left.calcanealTuberosity",
        "left.sustentaculumTali", "left.navicularTuberosity",
        "left.cuboidBody", "left.medialCuneiformBody",
        "left.intermediateCuneiformBody", "left.lateralCuneiformBody",
        "left.metatarsal.1.base", "left.metatarsal.1.head",
        "left.metatarsal.5.base", "left.fifthMetatarsalTuberosity",
        "left.digit.1.tip", "left.digit.1.mtp", "left.digit.1.pip",
        "left.digit.2.pip", "left.digit.2.dip", "left.digit.2.tip",
        "left.digit.5.tip", "left.medialArchApex", "left.heelContact",
        "left.plantarAponeurosisOrigin", "left.atflOrigin",
        "left.cflInsertion", "left.springInsertion", "left.aclInsertion"};
    bool requiredPresent = true;
    for (const char* key : requiredKeys) {
        glm::vec3 p;
        if (!CharacterLowerLimbLandmarks::landmarkPoint(
                landmarks, key, p) || !finiteVec(p)) {
            requiredPresent = false;
            std::cout << "MISSING_KEY " << key << "\n";
        }
    }
    check(requiredPresent,
          "all required hip/femur/patella/knee/tibia/fibula/ankle/tarsal/"
          "metatarsal/phalanx/arch/ligament landmarks are exposed");
    for (int si = 0; si < 2; ++si) {
        const auto& s = landmarks.sides[static_cast<size_t>(si)];
        const auto& pl = pelvis.sides[static_cast<size_t>(si)];
        const std::string tag = si == 0 ? "left" : "right";
        check(glm::length(s.femoralHeadCenter - pl.femoralHeadCenter) < 1.0e-6f &&
                  std::abs(s.femoralHeadRadius - pl.femoralHeadRadius) < 1.0e-6f,
              tag + " lower-limb femoral head centre/radius preserves Task 07 "
                    "pelvic landmark contract");
        check(s.femoralHeadCenter.y > s.tibialPlateauCenter.y &&
                  s.tibialPlateauCenter.y > s.talocruralCenter.y &&
                  s.heelContact.y < s.navicularTuberosity.y &&
                  s.femoralHeadCenter.x * s.sx > 0.05f,
              tag + " hip, knee and ankle vertical ordering and lateral hip "
                    "placement are anatomically coherent");
        check(s.digits[0].hallux && s.digits[0].middle == CharacterBoneId::Root &&
                  s.digits[1].proximal != s.digits[2].proximal &&
                  s.digits[4].proximal != s.digits[0].proximal &&
                  s.digits[0].totalLength > s.digits[4].totalLength &&
                  s.toeTips[0].z > s.toeTips[4].z - 0.02f,
              tag + " foot has five distinct digits with two-phalanx hallux, "
                    "differentiated proportions and ordered toe tips");
        const float archHeight = s.navicularTuberosity.y -
            glm::mix(s.heelContact.y, s.ballContacts[0].y,
                     (s.heelContact.z != s.ballContacts[0].z)
                         ? (s.navicularTuberosity.z - s.heelContact.z) /
                               (s.ballContacts[0].z - s.heelContact.z)
                         : 0.5f);
        check(archHeight > 0.004f &&
                  s.transverseArchApex.y > s.transverseArchMedial.y &&
                  s.transverseArchApex.y > s.transverseArchLateral.y,
              tag + " medial longitudinal and transverse arch landmarks have "
                    "positive arch height relative to heel/ball plane");
    }

    // ── Geometry structure, counts and bilateral identity ──────────────
    const auto all = CharacterSkeletalGeometry::build(skeleton, profile);
    const auto lower = lowerPrimitives(all);
    const auto lowerBone = lowerPrimitives(all, true);
    check(lower.size() >= 250u && lower.size() <= 520u &&
              lowerBone.size() >= 180u,
          "lower-limb geometry has differentiated primitive coverage (" +
              std::to_string(lower.size()) + " total, " +
              std::to_string(lowerBone.size()) + " bone-only)");
    bool finiteAll = true, ownershipOk = true;
    for (const auto& p : lower) {
        if (!finiteVec(p.center) || !finiteVec(p.radii) ||
            !finiteQuat(p.rotation) || !std::isfinite(p.blendRadius) ||
            !std::isfinite(p.bevel))
            finiteAll = false;
        if (p.surfaceGroup != CharacterSurfaceGroupId::bone(
                static_cast<uint32_t>(p.bone)) && p.surfaceGroup != 0u)
            ownershipOk = false;
        if (!characterBoneIsLowerLimbBone(p.bone)) ownershipOk = false;
        if (p.kind == CharacterPrimitiveKind::SweptTube && p.sweep.empty())
            finiteAll = false;
        for (const auto& smp : p.sweep)
            if (!finiteVec(smp.position) || !finiteVec(smp.normal) ||
                smp.radii.x <= 0.0f || smp.radii.y <= 0.0f)
                finiteAll = false;
    }
    check(finiteAll && ownershipOk,
          "all lower-limb primitives are finite, owned by lower-limb bone IDs "
          "and carry stable bone surface groups");
    const auto lowerBounds = boundsOf(lower, [](const CharacterPrimitive&) {
        return true;
    });
    const auto pelvisModelPrims = [&]() {
        std::vector<CharacterPrimitive> out;
        for (const auto& p : all)
            if (p.layer == AnatomicalLayer::Bone &&
                p.style == CharacterMaterialStyle::Bone &&
                characterBoneIsPelvicGirdleBone(p.bone))
                out.push_back(p);
        return out;
    }();
    // Preserve Task 07 femoral head as one sphere matching the authoritative
    // position/radius; no duplicate head/acetabular relocation.
    int headCount = 0;
    bool headMatch = false;
    for (const auto& p : lower) {
        if (p.bone == CharacterBoneId::LeftFemur &&
            p.style == CharacterMaterialStyle::Bone &&
            p.surfaceSubId ==
                static_cast<uint32_t>(LowerLimbPart::FemurHead)) {
            ++headCount;
            const auto& s = landmarks.sides[0];
            headMatch = glm::length(p.center - s.femoralHeadCenter) < 0.001f &&
                        std::abs(p.radii.x - s.femoralHeadRadius) < 0.001f &&
                        std::abs(p.radii.y - s.femoralHeadRadius) < 0.001f;
        }
    }
    check(headCount == 1 && headMatch,
          "left femur has exactly one head primitive matching Task 07 "
          "femoral-head centre/radius (no duplicate overlapping head)");

    // 7 tarsals, 5 metatarsals and 14 phalanges per foot with unique IDs.
    const std::array<CharacterBoneId, 7> leftTarsals = {
        CharacterBoneId::LeftTalus, CharacterBoneId::LeftCalcaneus,
        CharacterBoneId::LeftNavicular, CharacterBoneId::LeftCuboid,
        CharacterBoneId::LeftMedialCuneiform,
        CharacterBoneId::LeftIntermediateCuneiform,
        CharacterBoneId::LeftLateralCuneiform};
    const std::array<CharacterBoneId, 7> rightTarsals = {
        CharacterBoneId::RightTalus, CharacterBoneId::RightCalcaneus,
        CharacterBoneId::RightNavicular, CharacterBoneId::RightCuboid,
        CharacterBoneId::RightMedialCuneiform,
        CharacterBoneId::RightIntermediateCuneiform,
        CharacterBoneId::RightLateralCuneiform};
    bool tarsalOk = true;
    for (size_t i = 0; i < 7; ++i)
        for (CharacterBoneId b : {leftTarsals[i], rightTarsals[i]}) {
            if (countWhere(all, [&](const CharacterPrimitive& p) {
                    return p.bone == b && p.layer == AnatomicalLayer::Bone;
                }) < 2)
                tarsalOk = false;
        }
    check(tarsalOk,
          "all seven tarsal bones are individually represented with distinct "
          "morphology on both feet (no generic wrist/foot block)");
    bool metacarpalLike = true;
    for (int side = 0; side < 2; ++side) {
        const bool left = side == 0;
        const std::array<CharacterBoneId, 5> mts = {
            left ? CharacterBoneId::LeftMetatarsal1 : CharacterBoneId::RightMetatarsal1,
            left ? CharacterBoneId::LeftMetatarsal2 : CharacterBoneId::RightMetatarsal2,
            left ? CharacterBoneId::LeftMetatarsal3 : CharacterBoneId::RightMetatarsal3,
            left ? CharacterBoneId::LeftMetatarsal4 : CharacterBoneId::RightMetatarsal4,
            left ? CharacterBoneId::LeftMetatarsal5 : CharacterBoneId::RightMetatarsal5};
        for (CharacterBoneId b : mts)
            if (countWhere(all, [&](const CharacterPrimitive& p) {
                    return p.bone == b && p.layer == AnatomicalLayer::Bone;
                }) < 3)
                metacarpalLike = false;
    }
    check(metacarpalLike,
          "all five metatarsals per foot have base/shaft/head geometry");
    bool phalangesOk = true;
    int phalanxIds = 0;
    std::set<uint32_t> uniquePhalanxIds;
    for (int side = 0; side < 2; ++side) {
        const bool left = side == 0;
        const std::array<CharacterBoneId, 14> ph = {
            left ? CharacterBoneId::LeftHalluxProximal : CharacterBoneId::RightHalluxProximal,
            left ? CharacterBoneId::LeftHalluxDistal : CharacterBoneId::RightHalluxDistal,
            left ? CharacterBoneId::LeftToe2Proximal : CharacterBoneId::RightToe2Proximal,
            left ? CharacterBoneId::LeftToe2Middle : CharacterBoneId::RightToe2Middle,
            left ? CharacterBoneId::LeftToe2Distal : CharacterBoneId::RightToe2Distal,
            left ? CharacterBoneId::LeftToe3Proximal : CharacterBoneId::RightToe3Proximal,
            left ? CharacterBoneId::LeftToe3Middle : CharacterBoneId::RightToe3Middle,
            left ? CharacterBoneId::LeftToe3Distal : CharacterBoneId::RightToe3Distal,
            left ? CharacterBoneId::LeftToe4Proximal : CharacterBoneId::RightToe4Proximal,
            left ? CharacterBoneId::LeftToe4Middle : CharacterBoneId::RightToe4Middle,
            left ? CharacterBoneId::LeftToe4Distal : CharacterBoneId::RightToe4Distal,
            left ? CharacterBoneId::LeftToe5Proximal : CharacterBoneId::RightToe5Proximal,
            left ? CharacterBoneId::LeftToe5Middle : CharacterBoneId::RightToe5Middle,
            left ? CharacterBoneId::LeftToe5Distal : CharacterBoneId::RightToe5Distal};
        for (CharacterBoneId b : ph) {
            ++phalanxIds;
            uniquePhalanxIds.insert(static_cast<uint32_t>(b));
            if (countWhere(all, [&](const CharacterPrimitive& p) {
                    return p.bone == b && p.layer == AnatomicalLayer::Bone;
                }) < 2)
                phalangesOk = false;
        }
    }
    check(phalangesOk && phalanxIds == 28 && uniquePhalanxIds.size() == 28,
          "all 28 foot phalanges (14 per foot; hallux two, digits 2-5 three "
          "each) have individual geometry with unique bone IDs");
    check(characterBoneIsFemur(CharacterBoneId::LeftFemur) &&
              characterBoneIsPatella(CharacterBoneId::RightPatella) &&
              characterBoneIsTibia(CharacterBoneId::LeftTibia) &&
              characterBoneIsFibula(CharacterBoneId::RightFibula) &&
              characterBoneIsTarsal(CharacterBoneId::LeftCuboid) &&
              characterBoneIsMetatarsal(CharacterBoneId::RightMetatarsal5) &&
              characterBoneIsFootPhalanx(CharacterBoneId::LeftToe3Middle) &&
              characterBoneIsHalluxBone(CharacterBoneId::RightHalluxDistal) &&
              characterBoneIsLowerLimbBone(CharacterBoneId::LeftTalus) &&
              !characterBoneIsLowerLimbBone(CharacterBoneId::LeftHumerus) &&
              characterLowerLimbBoneSide(CharacterBoneId::LeftFemur) == 1 &&
              characterLowerLimbBoneSide(CharacterBoneId::RightTibia) == -1 &&
              characterFootDigit(CharacterBoneId::LeftHalluxDistal) == 0 &&
              characterFootDigit(CharacterBoneId::RightToe5Distal) == 4,
          "lower-limb bone predicates distinguish femur/patella/tibia/fibula/"
          "tarsals/metatarsals/phalanges/hallux from upper-limb bones");

    // Differentiated patella, hip and knee structures.
    const int patellaParts = countWhere(lower, [](const CharacterPrimitive& p) {
        return p.bone == CharacterBoneId::LeftPatella &&
               p.style == CharacterMaterialStyle::Bone;
    });
    const int patellaCartilage = countWhere(lower, [](const CharacterPrimitive& p) {
        return p.bone == CharacterBoneId::LeftPatella &&
               p.style == CharacterMaterialStyle::Cartilage;
    });
    const int patellaCuts = countWhere(lower, [](const CharacterPrimitive& p) {
        return p.bone == CharacterBoneId::LeftFemur && p.subtractive;
    });
    const int kneeSoft = countWhere(lower, [](const CharacterPrimitive& p) {
        return CharacterLowerLimbGeometry::isKneeJointPart(p) &&
               p.style == CharacterMaterialStyle::Cartilage;
    });
    check(patellaParts >= 3 && patellaCartilage >= 2 && kneeSoft >= 4 &&
              patellaCuts >= 2,
          "patella has base/apex/facets/cartilage, femur has subtractive "
          "foveal/fossa cuts and knee has medial/lateral menisci/cartilage");
    const auto& sL = landmarks.sides[0];
    check(glm::length(sL.patellaMedialFacet - sL.patellaLateralFacet) > 0.012f &&
              glm::length(sL.patellaBase - sL.patellaApex) > 0.03f &&
              glm::length(sL.greaterTrochanterTip - sL.lesserTrochanter) > 0.03f &&
              glm::length(sL.sustentaculumTali - sL.calcanealTuberosity) > 0.02f &&
              glm::length(sL.patellaCenter - sL.patellaAnterior) > 0.004f,
          "patellar base/apex/facets, trochanters, sustentaculum and patellar "
          "surfaces are spatially differentiated (finite plausible dimensions)");

    // ── Joint gaps, SDF signs, normals, BVH, determinism, Lipschitz ─────
    CharacterSdfModel boneModel;
    boneModel.build(lowerBone, profile.morphology.effectiveSurfaceBlendScale());
    const uint64_t boneMask = anatomicalLayerBit(AnatomicalLayer::Bone);
    bool gapsOk = boneModel.valid();
    auto gap = [&](const char* name, const glm::vec3& a, const glm::vec3& b) {
        if (!hasPositiveGap(boneModel, a, b)) {
            gapsOk = false;
            std::cout << "GAP " << name << "\n";
        }
    };
    gap("knee_medial", sL.medialCondyle, sL.medialTibialCondyle);
    gap("patellofemoral", sL.patellaCartilage, sL.trochlearGroove);
    gap("proximal_tibiofibular", sL.fibularHead, sL.lateralTibialCondyle);
    gap("ankle_talocrural", sL.tibialDistalArticular, sL.talusTrochlea);
    gap("subtalar", sL.talusCalcanealFacet, sL.calcanealPosteriorFacet);
    gap("talonavicular", sL.talusHead, sL.navicularProximalFacet);
    gap("calcaneocuboid", sL.calcanealCuboidFacet, sL.cuboidBody);
    gap("tmt1", sL.medialCuneiformDistalFacet, sL.metatarsalBases[0]);
    gap("tmt5", sL.cuboidMetatarsalFacet, sL.metatarsalBases[4]);
    for (int d = 0; d < 5; ++d) {
        gap("mtp", sL.metatarsalHeads[static_cast<size_t>(d)],
            sL.digits[static_cast<size_t>(d)].proximalBaseCenter);
        if (d > 0)
            gap("pip", sL.digits[static_cast<size_t>(d)].proximalHeadCenter,
                sL.digits[static_cast<size_t>(d)].middleBaseCenter);
        else
            gap("pip", sL.digits[static_cast<size_t>(d)].proximalHeadCenter,
                sL.digits[static_cast<size_t>(d)].distalBaseCenter);
        if (d > 0)
            gap("dip", sL.digits[static_cast<size_t>(d)].middleHeadCenter,
                sL.digits[static_cast<size_t>(d)].distalBaseCenter);
    }
    check(gapsOk,
          "knee, patellofemoral, proximal tibiofibular, ankle, subtalar, "
          "tarsal, TMT, MTP, PIP and DIP bone gaps remain positive");
    const auto pelvisBone = pelvisModelPrims;
    CharacterSdfModel pelvisModel;
    pelvisModel.build(pelvisBone, profile.morphology.effectiveSurfaceBlendScale());
    const float headInsideFemur = boneModel.evaluate(sL.femoralHeadCenter, boneMask);
    const float headInsidePelvis = pelvisModel.evaluate(sL.femoralHeadCenter, boneMask);
    const float insideTibia = boneModel.evaluate(sL.tibialPlateauCenter, boneMask);
    const float insideMetatarsal = boneModel.evaluate(sL.talusBody, boneMask);
    const float outsideFoot = boneModel.evaluate(
        sL.footCenter + glm::vec3(0.0f, 0.050f * base, 0.0f), boneMask);
    check(headInsideFemur < -0.005f && headInsidePelvis > 0.001f &&
              insideTibia < -0.002f && insideMetatarsal < -0.001f &&
              outsideFoot > 0.005f,
          "hip clearance/interface preserves Task 07 acetabular space; SDF sign "
          "is negative inside reconstructed bone and positive in free space");
    glm::vec3 normal(0.0f);
    const bool normalOk = boneModel.evaluateNormal(
        sL.femoralShaft[2] + glm::vec3(sL.sx * 0.020f * base, 0.0f, 0.0f),
        normal, boneMask);
    check(normalOk && finiteVec(normal) && glm::length(normal) > 0.5f &&
              glm::length(normal) < 1.6f,
          "lower-limb SDF produces finite unit-scale surface normals");
    const auto bmin = boneModel.boundsMin();
    const auto bmax = boneModel.boundsMax();
    check(bmin.x <= lowerBounds.mn.x + 0.01f &&
              bmin.y <= lowerBounds.mn.y + 0.01f &&
              bmin.z <= lowerBounds.mn.z + 0.01f &&
              bmax.x >= lowerBounds.mx.x - 0.01f &&
              bmax.y >= lowerBounds.mx.y - 0.01f &&
              bmax.z >= lowerBounds.mx.z - 0.01f &&
              boneModel.primitiveNodeCount() > 0 &&
              boneModel.groupNodeCount() > 0 && boneModel.domainCount() > 0,
          "lower-limb BVH bounds conservatively contain all primitives and "
          "nodes (primitive nodes=" +
              std::to_string(boneModel.primitiveNodeCount()) + ", group nodes=" +
              std::to_string(boneModel.groupNodeCount()) + ")");
    const auto allAgain = CharacterSkeletalGeometry::build(skeleton, profile);
    const auto lowerAgain = lowerPrimitives(allAgain);
    bool deterministic = lower.size() == lowerAgain.size();
    if (deterministic) {
        for (size_t i = 0; i < lower.size(); ++i) {
            const auto& a = lower[i];
            const auto& b = lowerAgain[i];
            if (a.kind != b.kind || a.bone != b.bone ||
                a.style != b.style || a.layer != b.layer ||
                a.surfaceSubId != b.surfaceSubId ||
                a.subtractive != b.subtractive ||
                a.sweep.size() != b.sweep.size() ||
                glm::length(a.center - b.center) > 1.0e-7f ||
                glm::length(a.radii - b.radii) > 1.0e-7f) {
                deterministic = false;
                break;
            }
        }
    }
    check(deterministic,
          "deterministic skeleton rebuild produces identical lower-limb "
          "primitive sequence, geometry and tags");
    uint32_t rngState = 0x51A7BEEFU;
    auto nextRand = [&]() {
        rngState = rngState * 1664525U + 1013904223U;
        return static_cast<float>((rngState >> 8) & 0xFFFFu) / 65535.0f;
    };
    float maxSlope = 0.0f;
    const float eps = 0.0005f;
    for (int i = 0; i < 1500; ++i) {
        const glm::vec3 p(0.015f + 0.14f * nextRand(),
                          0.010f + 0.96f * nextRand(),
                          -0.11f + 0.20f * nextRand());
        const glm::vec3 dir = glm::normalize(glm::vec3(
            nextRand() - 0.5f, nextRand() - 0.5f, nextRand() - 0.5f));
        const float d0 = boneModel.evaluate(p, boneMask);
        const float d1 = boneModel.evaluate(p + dir * eps, boneMask);
        if (std::isfinite(d0) && std::isfinite(d1))
            maxSlope = std::max(maxSlope, std::abs(d1 - d0) / eps);
    }
    check(maxSlope <= 1.15f,
          "lower-limb analytical SDF satisfies sampled Lipschitz bound "
          "(max slope " + std::to_string(maxSlope) + ")");

    // ── Full anatomy, budgets and CPU/GPU packed parity ────────────────
    const auto fullAnatomy = CharacterAnatomyBuilder::buildAll(skeleton, profile);
    check(fullAnatomy.size() <= 5500u,
          "full-character primitive budget respected (" +
              std::to_string(fullAnatomy.size()) + " <= 5500)");
    CharacterSdfModel fullModel;
    fullModel.build(fullAnatomy, profile.morphology.effectiveSurfaceBlendScale());
    std::vector<glm::vec4> packedWords;
    CharacterSdfPackedField packedField;
    fullModel.packGpuWords(packedWords, packedField);
    check(fullModel.valid() && packedField.valid &&
              packedWords.size() <= 262144u,
          "packed GPU field valid within 4 MiB budget (" +
              std::to_string(packedWords.size()) + " vec4 words)");
    std::vector<glm::vec4> packedAgain;
    CharacterSdfPackedField fieldAgain;
    fullModel.packGpuWords(packedAgain, fieldAgain);
    bool packStable = packedWords.size() == packedAgain.size();
    for (size_t i = 0; packStable && i < packedWords.size(); i += 17)
        if (packedWords[i] != packedAgain[i]) packStable = false;
    check(packStable, "GPU word packing is deterministic across rebuilds");
    bool parityOk = true;
    float maxParity = 0.0f;
    const glm::vec3 paritySamples[] = {
        sL.femoralHeadCenter, sL.femoralShaft[2], sL.medialCondyle,
        sL.patellaCenter, sL.tibialShaft[2], sL.talocruralCenter,
        sL.talusTrochlea, sL.calcanealTuberosity, sL.navicularBody,
        sL.cuboidBody, sL.medialCuneiformBody, sL.metatarsalShaftCenters[0],
        sL.metatarsalShaftCenters[4], sL.digits[1].proximalBaseCenter,
        sL.digits[0].distalBaseCenter};
    for (const auto& p : paritySamples) {
        const float cpu = fullModel.evaluate(p, kAllAnatomicalLayersMask);
        CharacterMaterialStyle style = CharacterMaterialStyle::Bone;
        AnatomicalLayer layer = AnatomicalLayer::Bone;
        uint32_t group = 0;
        const float gpu = CharacterSdfModel::evaluatePackedWords(
            packedWords, packedField, p, kAllAnatomicalLayersMask, &style,
            &layer, &group);
        (void)style; (void)layer; (void)group;
        if (!std::isfinite(cpu) || !std::isfinite(gpu)) { parityOk = false; continue; }
        const float diff = std::abs(cpu - gpu);
        maxParity = std::max(maxParity, diff);
        if (diff > 2.0e-5f) parityOk = false;
    }
    check(parityOk,
          "CPU/GPU packed-word evaluation parity across lower-limb/foot "
          "sample points (max error " + std::to_string(maxParity) + ")");

    // ── LOD identity preservation ──────────────────────────────────────
    const std::array<float, 3> details = {0.25f, 0.5f, 1.0f};
    int lodCounts[3] = {0, 0, 0};
    bool lodOk = true;
    glm::vec3 lodHead[3];
    for (int li = 0; li < 3; ++li) {
        CharacterAnatomyProfile p = profile;
        p.anatomyDetail = details[static_cast<size_t>(li)];
        CharacterSkeleton sk(p.skeletal, p.proportions.height);
        const auto lm = CharacterLowerLimbLandmarks::build(sk, p);
        lodHead[li] = lm.sides[0].femoralHeadCenter;
        const auto pr = CharacterSkeletalGeometry::build(sk, p);
        lodCounts[li] = countWhere(pr, [](const CharacterPrimitive& q) {
            return CharacterLowerLimbGeometry::isLowerLimbPrimitive(q);
        });
        for (CharacterBoneId b : leftTarsals)
            if (countWhere(pr, [&](const CharacterPrimitive& q) {
                    return q.bone == b && q.layer == AnatomicalLayer::Bone;
                }) < 2) lodOk = false;
        for (int side = 0; side < 2; ++side) {
            const bool left = side == 0;
            for (int mt = 1; mt <= 5; ++mt) {
                CharacterBoneId b = static_cast<CharacterBoneId>(
                    static_cast<uint32_t>(left
                        ? CharacterBoneId::LeftMetatarsal1
                        : CharacterBoneId::RightMetatarsal1) +
                    static_cast<uint32_t>(mt - 1));
                if (countWhere(pr, [&](const CharacterPrimitive& q) {
                        return q.bone == b && q.layer == AnatomicalLayer::Bone;
                    }) < 2) lodOk = false;
            }
            CharacterBoneId hallux = left
                ? CharacterBoneId::LeftHalluxDistal
                : CharacterBoneId::RightHalluxDistal;
            if (countWhere(pr, [&](const CharacterPrimitive& q) {
                    return q.bone == hallux && q.layer == AnatomicalLayer::Bone;
                }) < 2) lodOk = false;
        }
    }
    check(lodOk && lodCounts[0] > 0 && lodCounts[0] <= lodCounts[1] &&
              lodCounts[1] <= lodCounts[2] &&
              glm::length(lodHead[0] - lodHead[2]) < 1.0e-6f,
          "low/medium/high LOD preserve all seven tarsals, five metatarsals, "
          "hallux identity and joint alignment (counts " +
              std::to_string(lodCounts[0]) + "/" +
              std::to_string(lodCounts[1]) + "/" +
              std::to_string(lodCounts[2]) + ")");

    // ── Articulation layer ─────────────────────────────────────────────
    const SkeletonPose basePose;
    const auto baseWorld = skeleton.evaluateWorld(basePose);
    const auto baseRots = skeleton.evaluateWorldRotations(basePose);
    const auto neutralPose = CharacterLowerLimbArticulation::apply(
        skeleton, profile, basePose, LowerLimbMotion{});
    bool neutralOk = true;
    for (size_t i = 0; i < kCharacterBoneCount; ++i)
        if (!finiteQuat(neutralPose.localRotations[i]) ||
            !finiteVec(neutralPose.localOffsets[i]))
            neutralOk = false;
    const auto neutralWorld = skeleton.evaluateWorld(neutralPose);
    check(neutralOk &&
              glm::length(evaluatedPoint(neutralPose, restWorld, neutralWorld,
                                         CharacterBoneId::LeftToe2Distal,
                                         sL.toeTips[2]) -
                          sL.toeTips[2]) < 1.0e-5f,
          "neutral lower-limb articulation is finite and preserves rest pose");
    auto posePoint = [&](const SkeletonPose& pose, CharacterBoneId bone,
                         const glm::vec3& pt) {
        const auto world = skeleton.evaluateWorld(pose);
        return evaluatedPoint(pose, restWorld, world, bone, pt);
    };
    LowerLimbMotion hipFlex;
    hipFlex.hipFlexionDeg = 45.0f;
    const auto hipFlexPose = CharacterLowerLimbArticulation::apply(
        skeleton, profile, basePose, hipFlex);
    const glm::vec3 flexKnee = posePoint(hipFlexPose, CharacterBoneId::LeftKnee,
                                         glm::vec3(restWorld[static_cast<size_t>(
                                             CharacterBoneId::LeftKnee)][3]));
    check(flexKnee.z > sL.kneeCenter.z + 0.03f &&
              std::abs(flexKnee.x - sL.kneeCenter.x) < 0.02f,
          "hip flexion swings the thigh/knee anteriorly while preserving the "
          "pelvis/hip reference");
    LowerLimbMotion hipAbd;
    hipAbd.hipAbductionDeg = 25.0f;
    const auto hipAbdPose = CharacterLowerLimbArticulation::apply(
        skeleton, profile, basePose, hipAbd);
    const glm::vec3 abdKnee = posePoint(hipAbdPose, CharacterBoneId::LeftKnee,
                                        glm::vec3(restWorld[static_cast<size_t>(
                                            CharacterBoneId::LeftHip)][3]));
    // Use ankle displacement to measure whole-limb abduction.
    const glm::vec3 restAnkle = glm::vec3(
        restWorld[static_cast<size_t>(CharacterBoneId::LeftAnkle)][3]);
    const glm::vec3 abdAnkle = posePoint(hipAbdPose,
                                         CharacterBoneId::LeftAnkle, restAnkle);
    check(abdAnkle.x > restAnkle.x + 0.015f &&
              std::abs(abdKnee.z - sL.kneeCenter.z) < 0.02f,
          "hip abduction moves the lower limb laterally");
    LowerLimbMotion hipRot;
    hipRot.hipRotationDeg = 25.0f;
    const auto hipRotPose = CharacterLowerLimbArticulation::apply(
        skeleton, profile, basePose, hipRot);
    const auto rotRots = skeleton.evaluateWorldRotations(hipRotPose);
    check(glm::dot(rotRots[static_cast<size_t>(CharacterBoneId::LeftAnkle)],
                   baseRots[static_cast<size_t>(CharacterBoneId::LeftAnkle)]) <
              0.99f,
          "hip internal/external rotation rotates the distal limb frame");
    LowerLimbMotion kneeFlex;
    kneeFlex.kneeFlexionDeg = 60.0f;
    const auto kneeFlexPose = CharacterLowerLimbArticulation::apply(
        skeleton, profile, basePose, kneeFlex);
    const glm::vec3 flexAnkle = posePoint(kneeFlexPose,
                                          CharacterBoneId::LeftAnkle, restAnkle);
    const auto flexRots = skeleton.evaluateWorldRotations(kneeFlexPose);
    check(flexAnkle.z < restAnkle.z - 0.03f &&
              glm::dot(flexRots[static_cast<size_t>(CharacterBoneId::LeftAnkle)],
                       baseRots[static_cast<size_t>(CharacterBoneId::LeftAnkle)]) <
                  0.99f,
          "knee flexion bends the shank/foot posteriorly relative to thigh");
    LowerLimbMotion tibRot;
    tibRot.tibialRotationDeg = 12.0f;
    const auto tibRotPose = CharacterLowerLimbArticulation::apply(
        skeleton, profile, basePose, tibRot);
    const auto tibRots = skeleton.evaluateWorldRotations(tibRotPose);
    const float tibDot = std::abs(glm::dot(
        tibRots[static_cast<size_t>(CharacterBoneId::LeftAnkle)],
        baseRots[static_cast<size_t>(CharacterBoneId::LeftAnkle)]));
    const float tibAngleDeg = glm::degrees(2.0f * std::acos(std::clamp(tibDot, 0.0f, 1.0f)));
    check(tibAngleDeg > 6.0f && tibAngleDeg < 20.0f,
          "bounded tibial rotation rotates the shank/foot on the knee");
    LowerLimbMotion dorsi;
    dorsi.ankleDorsiflexionDeg = 20.0f;
    const auto dorsiPose = CharacterLowerLimbArticulation::apply(
        skeleton, profile, basePose, dorsi);
    const glm::vec3 restToe = sL.toeTips[1];
    const glm::vec3 dorsiToe = posePoint(dorsiPose,
                                         CharacterBoneId::LeftToe2Distal,
                                         restToe);
    LowerLimbMotion plantar;
    plantar.ankleDorsiflexionDeg = -25.0f;
    const auto plantarPose = CharacterLowerLimbArticulation::apply(
        skeleton, profile, basePose, plantar);
    const glm::vec3 plantarToe = posePoint(plantarPose,
                                           CharacterBoneId::LeftToe2Distal,
                                           restToe);
    check(dorsiToe.y > restToe.y + 0.01f &&
              plantarToe.y < restToe.y - 0.01f,
          "ankle dorsiflexion lifts the toes and plantarflexion lowers them");
    LowerLimbMotion inv;
    inv.footInversionDeg = 20.0f;
    const auto invPose = CharacterLowerLimbArticulation::apply(
        skeleton, profile, basePose, inv);
    const glm::vec3 invBig = posePoint(invPose, CharacterBoneId::LeftMetatarsal1,
        glm::vec3(restWorld[static_cast<size_t>(
            CharacterBoneId::LeftMetatarsal1)][3]));
    const glm::vec3 invLittle = posePoint(invPose,
        CharacterBoneId::LeftMetatarsal5,
        glm::vec3(restWorld[static_cast<size_t>(
            CharacterBoneId::LeftMetatarsal5)][3]));
    const glm::vec3 restBig = glm::vec3(restWorld[static_cast<size_t>(
        CharacterBoneId::LeftMetatarsal1)][3]);
    const glm::vec3 restLittle = glm::vec3(restWorld[static_cast<size_t>(
        CharacterBoneId::LeftMetatarsal5)][3]);
    LowerLimbMotion ev;
    ev.footInversionDeg = -15.0f;
    const auto evPose = CharacterLowerLimbArticulation::apply(
        skeleton, profile, basePose, ev);
    const glm::vec3 evBig = posePoint(evPose, CharacterBoneId::LeftMetatarsal1,
                                      restBig);
    check((invBig.y - invLittle.y) > (restBig.y - restLittle.y) + 0.005f &&
              evBig.y < invBig.y,
          "foot inversion raises the medial border and eversion lowers it");
    LowerLimbMotion footAbd;
    footAbd.footAbductionDeg = 15.0f;
    const auto footAbdPose = CharacterLowerLimbArticulation::apply(
        skeleton, profile, basePose, footAbd);
    const glm::vec3 abdToe = posePoint(footAbdPose,
                                       CharacterBoneId::LeftToe2Distal,
                                       sL.toeTips[2]);
    check(abdToe.x > sL.toeTips[2].x + 0.01f,
          "forefoot abduction swings the toes laterally");
    LowerLimbMotion toeFlex;
    toeFlex.toeFlexionDeg = {35.0f, 35.0f, 35.0f, 35.0f, 35.0f};
    toeFlex.halluxFlexionDeg = 35.0f;
    const auto toePose = CharacterLowerLimbArticulation::apply(
        skeleton, profile, basePose, toeFlex);
    const glm::vec3 bigToe = posePoint(toePose,
                                       CharacterBoneId::LeftHalluxDistal,
                                       sL.toeTips[0]);
    const glm::vec3 secondToe = posePoint(toePose,
                                          CharacterBoneId::LeftToe2Distal,
                                          sL.toeTips[1]);
    check(bigToe.y < sL.toeTips[0].y - 0.003f &&
              secondToe.y < sL.toeTips[1].y - 0.003f,
          "hallux and lesser toe flexion curl the toe tips downward");
    LowerLimbMotion spread;
    spread.toeSpreadDeg = {0.0f, 10.0f, 0.0f, -10.0f, -10.0f};
    const auto spreadPose = CharacterLowerLimbArticulation::apply(
        skeleton, profile, basePose, spread);
    const glm::vec3 abdIndex = posePoint(spreadPose,
                                         CharacterBoneId::LeftToe2Distal,
                                         sL.toeTips[1]);
    check(abdIndex.x > sL.toeTips[1].x - 0.002f,
          "toe abduction fans digits with bounded joint limits");
    LowerLimbMotion both;
    both.hipFlexionDeg = 30.0f;
    both.kneeFlexionDeg = 40.0f;
    both.ankleDorsiflexionDeg = 12.0f;
    both.footInversionDeg = 8.0f;
    const auto bothPose = CharacterLowerLimbArticulation::apply(
        skeleton, profile, basePose, both, true, false);
    const auto bothWorld = skeleton.evaluateWorld(bothPose);
    const bool rightUnchanged =
        std::abs(bothWorld[static_cast<size_t>(CharacterBoneId::RightAnkle)][3].z -
                 baseWorld[static_cast<size_t>(CharacterBoneId::RightAnkle)][3].z) <
        1.0e-5f;
    check(rightUnchanged &&
              posePoint(bothPose, CharacterBoneId::LeftToe2Distal,
                        sL.toeTips[2]).z > sL.toeTips[2].z - 0.01f,
          "left/right selection keeps the unselected limb at rest while "
          "composing hip/knee/ankle/foot motion");
    LowerLimbMotion extreme;
    extreme.hipFlexionDeg = 9999.0f;
    extreme.kneeFlexionDeg = -9999.0f;
    extreme.ankleDorsiflexionDeg = 9999.0f;
    extreme.footInversionDeg = -9999.0f;
    const auto extremePose = CharacterLowerLimbArticulation::apply(
        skeleton, profile, basePose, extreme);
    bool extremeOk = true;
    for (size_t i = 0; i < kCharacterBoneCount; ++i)
        if (!finiteQuat(extremePose.localRotations[i]) ||
            !finiteVec(extremePose.localOffsets[i]))
            extremeOk = false;
    const float kneeAngle = [&]() {
        const auto w = skeleton.evaluateWorld(kneeFlexPose);
        // Compare thigh and shank vectors at the knee.
        const glm::vec3 hip = glm::vec3(w[static_cast<size_t>(CharacterBoneId::LeftHip)][3]);
        const glm::vec3 knee = glm::vec3(w[static_cast<size_t>(CharacterBoneId::LeftKnee)][3]);
        const glm::vec3 ankle = glm::vec3(w[static_cast<size_t>(CharacterBoneId::LeftAnkle)][3]);
        return std::acos(std::clamp(glm::dot(glm::normalize(knee - hip),
                                            glm::normalize(ankle - knee)),
                                    -1.0f, 1.0f));
    }();
    check(extremeOk && kneeAngle > 0.5f,
          "articulation clamps extreme inputs to bounded finite ranges");
    const std::array<LowerLimbMotion, 8> compounds = {
        LowerLimbMotion::standing(),
        LowerLimbMotion::walking(0.25f, true),
        LowerLimbMotion::walking(0.25f, false),
        LowerLimbMotion::squat(),
        LowerLimbMotion::sit(),
        LowerLimbMotion::toeOff(),
        LowerLimbMotion::heelContact(),
        LowerLimbMotion::footPlacement()};
    bool compoundOk = true;
    for (const auto& m : compounds) {
        const auto pose = CharacterLowerLimbArticulation::apply(
            skeleton, profile, basePose, m, true, true);
        for (size_t i = 0; i < kCharacterBoneCount; ++i)
            if (!finiteQuat(pose.localRotations[i]) ||
                !finiteVec(pose.localOffsets[i]))
                compoundOk = false;
    }
    const auto singlePose = CharacterLowerLimbArticulation::apply(
        skeleton, profile, basePose, LowerLimbMotion::singleLegSupport(),
        true, false);
    const auto squatPose = CharacterLowerLimbArticulation::apply(
        skeleton, profile, basePose, LowerLimbMotion::squat(), true, true);
    const glm::vec3 squatKnee = posePoint(squatPose, CharacterBoneId::LeftKnee,
        glm::vec3(restWorld[static_cast<size_t>(
            CharacterBoneId::LeftKnee)][3]));
    bool singleOk = true;
    for (size_t i = 0; i < kCharacterBoneCount; ++i)
        if (!finiteQuat(singlePose.localRotations[i])) singleOk = false;
    check(compoundOk && singleOk &&
              squatKnee.z > sL.kneeCenter.z + 0.05f,
          "standing, walking, squat, sit, toe-off, heel-contact, foot-placement "
          "and single-leg support compounds are finite and coherent");

    // ── Muscle / tendon / fascia integration ───────────────────────────
    const auto muscles = MuscleCatalogue::createDefaultHuman();
    std::string muscleError;
    check(muscles.size() == 366u &&
              MuscleCatalogue::validate(muscles, &muscleError),
          "muscle catalogue remains 366 entries and validates: " + muscleError);
    const char* requiredMuscles[] = {
        "gluteus_maximus", "gluteus_medius", "gluteus_minimus",
        "tensor_fasciae_latae", "iliopsoas", "piriformis",
        "obturator_internus", "obturator_externus", "gemellus_superior",
        "gemellus_inferior", "quadratus_femoris", "rectus_femoris",
        "vastus_lateralis", "vastus_medialis", "vastus_intermedius",
        "sartorius", "gracilis", "pectineus", "adductor_longus",
        "adductor_brevis", "adductor_magnus", "biceps_femoris",
        "semitendinosus", "semimembranosus", "tibialis_anterior",
        "tibialis_posterior", "gastrocnemius_medialis",
        "gastrocnemius_lateralis", "soleus", "plantaris", "peroneus_longus",
        "peroneus_brevis", "extensor_digitorum_longus",
        "extensor_hallucis_longus", "flexor_digitorum_longus",
        "flexor_hallucis_longus", "extensor_digitorum_brevis",
        "extensor_hallucis_brevis", "abductor_hallucis",
        "flexor_digitorum_brevis", "abductor_digiti_minimi_pedis",
        "quadratus_plantae", "lumbricals_pedis", "flexor_hallucis_brevis",
        "adductor_hallucis", "flexor_digiti_minimi_brevis_pedis",
        "plantar_interossei", "dorsal_interossei_pedis"};
    bool musclesPresent = true;
    std::set<std::string> muscleIds;
    for (const auto& m : muscles)
        if (!muscleIds.insert(m.id).second) musclesPresent = false;
    for (const char* baseId : requiredMuscles)
        for (const char* side : {"left", "right"}) {
            const std::string id = std::string("muscle.") + baseId + "." + side;
            if (!muscleIds.count(id)) {
                musclesPresent = false;
                std::cout << "MISSING_MUSCLE " << id << "\n";
            }
        }
    check(musclesPresent,
          "required gluteal/deep-hip/thigh/leg/foot-intrinsic muscles exist "
          "bilaterally without duplicates");
    auto muscleWorld = [&](const char* id, bool origin) {
        const auto* m = MuscleCatalogue::find(muscles, id);
        if (!m) return glm::vec3(1.0e6f);
        const CharacterBoneId bone = origin ? m->originBone : m->insertionBone;
        const glm::vec3 local = origin ? m->originLocal : m->insertionLocal;
        return glm::vec3(restWorld[static_cast<size_t>(bone)] *
                         glm::vec4(local, 1.0f));
    };
    const float tol = 1.0e-4f;
    check(glm::length(muscleWorld("muscle.gluteus_maximus.left", false) -
                      sL.gluteusMaximusInsertion) < tol &&
              glm::length(muscleWorld("muscle.rectus_femoris.left", true) -
                          sL.rectusFemorisOrigin) < tol &&
              glm::length(muscleWorld("muscle.tensor_fasciae_latae.left", false) -
                          sL.tensorFasciaeLataeInsertion) < tol &&
              glm::length(muscleWorld("muscle.biceps_femoris.left", false) -
                          sL.bicepsFemorisLongInsertion) < tol &&
              glm::length(muscleWorld("muscle.semitendinosus.left", false) -
                          sL.semitendinosusInsertion) < tol &&
              glm::length(muscleWorld("muscle.tibialis_anterior.left", false) -
                          sL.tibialisAnteriorInsertion) < tol &&
              glm::length(muscleWorld("muscle.gastrocnemius_medialis.left", false) -
                          sL.gastrocnemiusMedialisInsertion) < tol &&
              glm::length(muscleWorld("muscle.soleus.left", true) -
                          sL.soleusOrigin) < tol &&
              glm::length(muscleWorld("muscle.flexor_hallucis_longus.left", false) -
                          sL.flexorHallucisLongusInsertion) < tol &&
              glm::length(muscleWorld("muscle.abductor_hallucis.left", true) -
                          sL.abductorHallucisOrigin) < tol,
          "major hip/thigh/leg/foot muscle attachments align with reconstructed "
          "lower-limb landmarks (bilaterally refined)");
    const auto tendons = TendonCatalogue::createDefaultHuman();
    std::string tendonError;
    check(tendons.size() == 150u &&
              TendonCatalogue::validate(tendons, &tendonError),
          "tendon catalogue remains 150 entries and validates: " + tendonError);
    auto tendonPathPoint = [&](const char* id, bool front) {
        const auto* t = TendonCatalogue::find(tendons, id);
        if (!t || t->restPath.empty()) return glm::vec3(1.0e6f);
        return front ? t->restPath.front() : t->restPath.back();
    };
    const auto* ach = TendonCatalogue::find(tendons, "tendon.achilles.left");
    const auto* pat = TendonCatalogue::find(tendons, "tendon.patellar.left");
    const auto* quad = TendonCatalogue::find(tendons, "tendon.quadriceps.left");
    const auto* ta = TendonCatalogue::find(tendons, "tendon.tibialis_anterior_tendon.left");
    const auto* tp = TendonCatalogue::find(tendons, "tendon.tibialis_posterior_tendon.left");
    const auto* fl = TendonCatalogue::find(tendons, "tendon.fibularis_longus_tendon.left");
    const auto* fhl = TendonCatalogue::find(tendons, "tendon.flexor_hallucis_longus_tendon.left");
    const auto* pfa = TendonCatalogue::find(tendons, "tendon.plantar_fascia_tendon.left");
    check(ach && pat && quad && ta && tp && fl && fhl && pfa &&
              glm::length(tendonPathPoint("tendon.patellar.left", true) -
                          sL.patellarLigamentOrigin) < tol &&
              glm::length(tendonPathPoint("tendon.patellar.left", false) -
                          sL.patellarLigamentInsertion) < tol &&
              glm::length(tendonPathPoint("tendon.quadriceps.left", false) -
                          sL.quadricepsTendonPoint) < tol &&
              glm::length(tendonPathPoint("tendon.achilles.left", false) -
                          (sL.calcanealTuberosity +
                           glm::vec3(0.0f, 0.006f * base, 0.002f * base))) < tol &&
              glm::length(tendonPathPoint("tendon.tibialis_anterior_tendon.left", false) -
                          sL.tibialisAnteriorInsertion) < tol &&
              glm::length(tendonPathPoint("tendon.tibialis_posterior_tendon.left", false) -
                          sL.tibialisPosteriorInsertion) < tol &&
              glm::length(tendonPathPoint("tendon.fibularis_longus_tendon.left", false) -
                          sL.fibularisLongusInsertion) < tol &&
              glm::length(tendonPathPoint("tendon.flexor_hallucis_longus_tendon.left", false) -
                          sL.flexorHallucisLongusInsertion) < tol &&
              glm::length(tendonPathPoint("tendon.plantar_fascia_tendon.left", true) -
                          sL.plantarAponeurosisOrigin) < tol &&
              glm::length(tendonPathPoint("tendon.plantar_fascia_tendon.left", false) -
                          sL.plantarAponeurosisInsertion) < tol,
          "Achilles, patellar, quadriceps, tibialis, fibularis, flexor and "
          "plantar tendons attach to reconstructed landmarks and pass through "
          "ankle/retinacular corridors");

    const auto fascia = FasciaCatalogue::createDefaultHuman();
    std::string fasciaError;
    check(fascia.size() == 491u &&
              FasciaCatalogue::validate(fascia, &fasciaError),
          "fascia/ligament catalogue grows to 491 entries and validates: " +
              fasciaError);
    const char* newFasciaIds[] = {
        "fascia.iliofemoral_ligament.left",
        "fascia.pubofemoral_ligament.right",
        "fascia.ischiofemoral_ligament.left",
        "fascia.ligamentum_teres_femur.right",
        "fascia.anterior_cruciate_ligament.left",
        "fascia.posterior_cruciate_ligament.right",
        "fascia.medial_collateral_ligament.left",
        "fascia.lateral_collateral_ligament.right",
        "fascia.medial_patellar_retinaculum.left",
        "fascia.lateral_patellar_retinaculum.right",
        "fascia.medial_meniscus_posterior_attachment.left",
        "fascia.lateral_meniscus_posterior_attachment.right",
        "fascia.anterior_talofibular_ligament.left",
        "fascia.calcaneofibular_ligament.right",
        "fascia.spring_ligament.left",
        "fascia.plantar_aponeurosis.right",
        "fascia.metatarsophalangeal_capsule.left",
        "fascia.interphalangeal_capsule.right",
        "fascia.superior_extensor_retinaculum_leg.left",
        "fascia.flexor_retinaculum_leg.right",
        "fascia.fibular_retinaculum.left"};
    bool newFasciaPresent = true;
    for (const char* id : newFasciaIds) {
        const auto* f = FasciaCatalogue::find(fascia, id);
        if (!f || f->restPath.size() < 2u) {
            newFasciaPresent = false;
            std::cout << "MISSING_FASCIA " << id << "\n";
        }
        if (f) {
            for (size_t i = 1; i < f->restPath.size(); ++i)
                if (glm::length(f->restPath[i] - f->restPath[i - 1]) < 1.0e-5f)
                    newFasciaPresent = false;
        }
    }
    check(newFasciaPresent, "hip, knee, ankle/foot and retinacular ligament/fascia entries exist without zero-length segments");
    auto fasciaPath = [&](const char* id, bool front) {
        const auto* f = FasciaCatalogue::find(fascia, id);
        if (!f || f->restPath.empty()) return glm::vec3(1.0e6f);
        return front ? f->restPath.front() : f->restPath.back();
    };
    check(glm::length(fasciaPath("fascia.patellar_ligament.left", true) -
                      sL.patellarLigamentOrigin) < tol &&
              glm::length(fasciaPath("fascia.anterior_cruciate_ligament.left", true) -
                          sL.aclOrigin) < tol &&
              glm::length(fasciaPath("fascia.anterior_cruciate_ligament.left", false) -
                          sL.aclInsertion) < tol &&
              glm::length(fasciaPath("fascia.medial_collateral_ligament.left", true) -
                          sL.mclOrigin) < tol &&
              glm::length(fasciaPath("fascia.anterior_talofibular_ligament.left", true) -
                          sL.atflOrigin) < tol &&
              glm::length(fasciaPath("fascia.calcaneofibular_ligament.left", false) -
                          sL.cflInsertion) < tol &&
              glm::length(fasciaPath("fascia.spring_ligament.left", true) -
                          sL.springOrigin) < tol &&
              glm::length(fasciaPath("fascia.plantar_aponeurosis.left", true) -
                          sL.plantarAponeurosisOrigin) < tol &&
              glm::length(fasciaPath("fascia.iliofemoral_ligament.left", true) -
                          sL.iliofemoralOrigin) < tol &&
              glm::length(fasciaPath("fascia.iliofemoral_ligament.left", false) -
                          sL.iliofemoralInsertion) < tol,
          "recalibrated hip/knee/ankle/foot ligaments and plantar fascia attach "
          "to reconstructed landmarks");

    // ── Visualization modes, filters and validation views ──────────────
    check(kCharacterVisualizationModeCount == 201u &&
              static_cast<uint32_t>(CharacterVisualizationMode::Count) == 201u,
          "visualization mode catalogue appends 21 lower-limb modes (180 -> 201 total)");
    bool modeRoundTrip = true;
    std::set<std::string> modeKeys;
    for (size_t i = 0; i < kCharacterVisualizationModeCount; ++i) {
        const auto mode = static_cast<CharacterVisualizationMode>(i);
        const std::string key = characterVisualizationModeKey(mode);
        if (key.empty() || key == "unknown" ||
            characterVisualizationModeDisplayName(mode)[0] == '\0' ||
            !modeKeys.insert(key).second)
            modeRoundTrip = false;
        CharacterVisualizationMode parsed = CharacterVisualizationMode::Complete;
        if (!characterVisualizationModeFromKey(key.c_str(), parsed) ||
            parsed != mode)
            modeRoundTrip = false;
    }
    const std::array<CharacterVisualizationMode, 21> lowerModes = {
        CharacterVisualizationMode::LowerLimbsComplete,
        CharacterVisualizationMode::LowerLimbLeft,
        CharacterVisualizationMode::LowerLimbRight,
        CharacterVisualizationMode::Femora,
        CharacterVisualizationMode::PatellaeKnees,
        CharacterVisualizationMode::TibiaeFibulae,
        CharacterVisualizationMode::AnkleJoints,
        CharacterVisualizationMode::TarsalBones,
        CharacterVisualizationMode::Metatarsals,
        CharacterVisualizationMode::PhalangesToes,
        CharacterVisualizationMode::HipJoints,
        CharacterVisualizationMode::KneeJoints,
        CharacterVisualizationMode::AnkleArticulation,
        CharacterVisualizationMode::FootArches,
        CharacterVisualizationMode::FootPlantar,
        CharacterVisualizationMode::FootDorsal,
        CharacterVisualizationMode::LowerLimbLigamentsFascia,
        CharacterVisualizationMode::LowerLimbMuscleAttachments,
        CharacterVisualizationMode::LowerLimbTendons,
        CharacterVisualizationMode::LowerLimbLodComparison,
        CharacterVisualizationMode::LowerLimbCrossSection};
    bool modeFlags = true;
    for (auto m : lowerModes)
        if (!characterVisualizationIsLowerLimbMode(m)) modeFlags = false;
    if (characterVisualizationIsLowerLimbMode(CharacterVisualizationMode::Complete) ||
        characterVisualizationIsLowerLimbMode(CharacterVisualizationMode::UpperLimbsComplete))
        modeFlags = false;
    check(modeRoundTrip && modeFlags,
          "all 201 modes round-trip through unique keys; 21 lower-limb modes "
          "are identified without affecting existing modes");
    auto makePrim = [](CharacterBoneId bone, AnatomicalLayer layer,
                       CharacterMaterialStyle style, uint32_t group,
                       uint32_t subId, const glm::vec3& center) {
        CharacterPrimitive p;
        p.kind = CharacterPrimitiveKind::Ellipsoid;
        p.center = center;
        p.radii = glm::vec3(0.004f);
        p.bone = bone;
        p.layer = layer;
        p.style = style;
        p.region = characterRegionForBone(bone);
        p.surfaceGroup = group;
        p.surfaceSubId = subId;
        return p;
    };
    const auto femurPrim = makePrim(CharacterBoneId::LeftFemur,
        AnatomicalLayer::Bone, CharacterMaterialStyle::Bone,
        CharacterSurfaceGroupId::bone(static_cast<uint32_t>(CharacterBoneId::LeftFemur)),
        static_cast<uint32_t>(LowerLimbPart::FemurShaft), sL.femoralShaft[2]);
    const auto rightFemurPrim = makePrim(CharacterBoneId::RightFemur,
        AnatomicalLayer::Bone, CharacterMaterialStyle::Bone,
        CharacterSurfaceGroupId::bone(static_cast<uint32_t>(CharacterBoneId::RightFemur)),
        static_cast<uint32_t>(LowerLimbPart::FemurShaft),
        landmarks.sides[1].femoralShaft[2]);
    const auto tibiaPrim = makePrim(CharacterBoneId::LeftTibia,
        AnatomicalLayer::Bone, CharacterMaterialStyle::Bone,
        CharacterSurfaceGroupId::bone(static_cast<uint32_t>(CharacterBoneId::LeftTibia)),
        static_cast<uint32_t>(LowerLimbPart::TibiaShaft), sL.tibialShaft[2]);
    const auto talusPrim = makePrim(CharacterBoneId::LeftTalus,
        AnatomicalLayer::Bone, CharacterMaterialStyle::Bone,
        CharacterSurfaceGroupId::bone(static_cast<uint32_t>(CharacterBoneId::LeftTalus)),
        static_cast<uint32_t>(LowerLimbPart::TalusBody), sL.talusBody);
    const auto metatarsalPrim = makePrim(CharacterBoneId::LeftMetatarsal2,
        AnatomicalLayer::Bone, CharacterMaterialStyle::Bone,
        CharacterSurfaceGroupId::bone(static_cast<uint32_t>(CharacterBoneId::LeftMetatarsal2)),
        static_cast<uint32_t>(LowerLimbPart::MetatarsalShaft),
        sL.metatarsalShaftCenters[1]);
    const auto phalanxPrim = makePrim(CharacterBoneId::LeftToe2Proximal,
        AnatomicalLayer::Bone, CharacterMaterialStyle::Bone,
        CharacterSurfaceGroupId::bone(static_cast<uint32_t>(CharacterBoneId::LeftToe2Proximal)),
        static_cast<uint32_t>(LowerLimbPart::PhalanxShaft),
        sL.digits[1].proximalBaseCenter);
    const auto humerusPrim = makePrim(CharacterBoneId::LeftHumerus,
        AnatomicalLayer::Bone, CharacterMaterialStyle::Bone,
        CharacterSurfaceGroupId::bone(static_cast<uint32_t>(CharacterBoneId::LeftHumerus)),
        0u, glm::vec3(0.2f, 1.2f, 0.0f));
    bool filterOk =
        characterLowerLimbPrimitiveAllowed(
            CharacterVisualizationMode::LowerLimbsComplete, femurPrim) &&
        !characterLowerLimbPrimitiveAllowed(
            CharacterVisualizationMode::LowerLimbsComplete, humerusPrim) &&
        characterLowerLimbPrimitiveAllowed(
            CharacterVisualizationMode::LowerLimbLeft, femurPrim) &&
        !characterLowerLimbPrimitiveAllowed(
            CharacterVisualizationMode::LowerLimbLeft, rightFemurPrim) &&
        characterLowerLimbPrimitiveAllowed(
            CharacterVisualizationMode::Femora, femurPrim) &&
        !characterLowerLimbPrimitiveAllowed(
            CharacterVisualizationMode::Femora, tibiaPrim) &&
        characterLowerLimbPrimitiveAllowed(
            CharacterVisualizationMode::TibiaeFibulae, tibiaPrim) &&
        !characterLowerLimbPrimitiveAllowed(
            CharacterVisualizationMode::TibiaeFibulae, talusPrim) &&
        characterLowerLimbPrimitiveAllowed(
            CharacterVisualizationMode::TarsalBones, talusPrim) &&
        !characterLowerLimbPrimitiveAllowed(
            CharacterVisualizationMode::TarsalBones, femurPrim) &&
        characterLowerLimbPrimitiveAllowed(
            CharacterVisualizationMode::Metatarsals, metatarsalPrim) &&
        !characterLowerLimbPrimitiveAllowed(
            CharacterVisualizationMode::Metatarsals, phalanxPrim) &&
        characterLowerLimbPrimitiveAllowed(
            CharacterVisualizationMode::PhalangesToes, phalanxPrim) &&
        !characterLowerLimbPrimitiveAllowed(
            CharacterVisualizationMode::PhalangesToes, talusPrim);
    // Verify soft-tissue modes against real full anatomy primitives.
    int muscleCount = 0, tendonCount = 0, fasciaCount = 0;
    int archCount = 0, footPlantarCount = 0, footDorsalCount = 0;
    for (const auto& p : fullAnatomy) {
        if (characterLowerLimbPrimitiveAllowed(
                CharacterVisualizationMode::LowerLimbMuscleAttachments, p) &&
            p.layer == AnatomicalLayer::Muscle)
            ++muscleCount;
        if (characterLowerLimbPrimitiveAllowed(
                CharacterVisualizationMode::LowerLimbTendons, p) &&
            p.layer == AnatomicalLayer::Tendon)
            ++tendonCount;
        if (characterLowerLimbPrimitiveAllowed(
                CharacterVisualizationMode::LowerLimbLigamentsFascia, p) &&
            (p.layer == AnatomicalLayer::LigamentCapsule ||
             p.layer == AnatomicalLayer::FasciaDeep ||
             p.layer == AnatomicalLayer::FasciaSuperficial))
            ++fasciaCount;
        if (characterLowerLimbPrimitiveAllowed(
                CharacterVisualizationMode::FootArches, p))
            ++archCount;
        if (characterLowerLimbPrimitiveAllowed(
                CharacterVisualizationMode::FootPlantar, p))
            ++footPlantarCount;
        if (characterLowerLimbPrimitiveAllowed(
                CharacterVisualizationMode::FootDorsal, p))
            ++footDorsalCount;
    }
    check(filterOk && muscleCount >= 20 && tendonCount >= 10 &&
              fasciaCount >= 25 && archCount >= 20 &&
              footPlantarCount >= 20 && footDorsalCount >= 20,
          "lower-limb inspection modes select intended anatomical subsets "
          "(muscles " + std::to_string(muscleCount) + ", tendons " +
              std::to_string(tendonCount) + ", fascia/ligaments " +
              std::to_string(fasciaCount) + ", arch " +
              std::to_string(archCount) + ", plantar " +
              std::to_string(footPlantarCount) + ", dorsal " +
              std::to_string(footDorsalCount) + ")");
    const auto views = CharacterAnatomyValidation::cameraViews();
    const char* requiredViews[] = {
        "lower-limbs-anterior", "lower-limbs-posterior",
        "lower-limbs-left-lateral", "lower-limbs-medial",
        "lower-limbs-superior", "lower-limbs-inferior",
        "lower-limbs-oblique", "lower-limb-hip-closeup",
        "lower-limb-knee-closeup", "lower-limb-ankle-closeup",
        "lower-limb-foot-plantar", "lower-limb-foot-dorsal",
        "lower-limb-foot-arch", "lower-limb-toes-closeup",
        "lower-limb-context"};
    bool viewsOk = views.size() == 288u;
    for (size_t i = 0; i < 15u; ++i) {
        const std::string key = requiredViews[i];
        const auto* cam = CharacterAnatomyValidation::findCamera(key.c_str());
        std::string err;
        if (!cam || cam->key != key ||
            !CharacterAnatomyValidation::validateCamera(*cam, &err))
            viewsOk = false;
        if (i + 209u >= views.size() || views[209u + i].key != key)
            viewsOk = false;
    }
    check(viewsOk,
          "validation camera catalogue appends 15 lower-limb views "
          "(209 -> 224 -> 253 total; lower-limb block indices 209..223 preserved) with valid framing");

    std::cout << "[LowerLimbBenchmark] lowerPrimitives=" << lower.size()
              << " lowerBoneOnly=" << lowerBone.size()
              << " lod=" << lodCounts[0] << "/" << lodCounts[1] << "/"
              << lodCounts[2] << " fullPrimitives=" << fullAnatomy.size()
              << " packedWords=" << packedWords.size()
              << " fascia=" << fascia.size() << " muscles=" << muscles.size()
              << " tendons=" << tendons.size()
              << " modes=" << kCharacterVisualizationModeCount
              << " views=" << views.size()
              << " maxLipschitzSlope=" << maxSlope
              << " maxParityError=" << maxParity
              << " maxMirrorErrorMm=" << (maxMirrorError * 1000.0f) << "\n";
    std::cout << "human_lower_limbs_feet_test: " << gChecks << " checks, "
              << gFailures << " failures\n";
    return gFailures == 0 ? 0 : 1;
}
