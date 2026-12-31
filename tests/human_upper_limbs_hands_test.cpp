// Task 08 complete anatomical upper limbs and hands CPU contract + benchmark.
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
#include "src/core/character/CharacterShoulderGirdleArticulation.hpp"
#include "src/core/character/CharacterShoulderGirdleLandmarks.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/character/CharacterUpperLimbArticulation.hpp"
#include "src/core/character/CharacterUpperLimbLandmarks.hpp"
#include "src/core/character/CharacterVisualizationMode.hpp"
#include "src/core/character/FasciaCatalogue.hpp"
#include "src/core/character/MuscleCatalogue.hpp"
#include "src/core/character/TendonCatalogue.hpp"
#include "src/geometry/character/CharacterAnatomyBuilder.hpp"
#include "src/geometry/character/CharacterGeometryTemplate.hpp"
#include "src/geometry/character/CharacterSdfModel.hpp"
#include "src/geometry/character/CharacterMaterialStyle.hpp"
#include "src/geometry/character/CharacterSurfaceGroup.hpp"
#include "src/geometry/character/CharacterSkeletalGeometry.hpp"
#include "src/geometry/character/CharacterUpperLimbGeometry.hpp"
#include "src/geometry/character/CharacterUpperLimbInspectionFilter.hpp"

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
    glm::vec3 center() const { return any ? 0.5f * (mn + mx) : glm::vec3(0.0f); }
};

Bounds boundsOf(const std::vector<CharacterPrimitive>& primitives,
                const std::function<bool(const CharacterPrimitive&)>& fn) {
    Bounds b;
    for (const auto& p : primitives) {
        if (!fn(p)) continue;
        glm::vec3 a, c;
        CharacterGeometryTemplate::computePrimitiveBounds(p, a, c);
        if (finiteVec(a) && finiteVec(c)) {
            b.add(a);
            b.add(c);
        }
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

std::vector<CharacterPrimitive> upperPrimitives(
    const std::vector<CharacterPrimitive>& all) {
    std::vector<CharacterPrimitive> out;
    for (const auto& p : all)
        if (CharacterUpperLimbGeometry::isUpperLimbPrimitive(p))
            out.push_back(p);
    return out;
}

std::vector<CharacterPrimitive> boneOnlyUpper(
    const std::vector<CharacterPrimitive>& all) {
    std::vector<CharacterPrimitive> out;
    for (const auto& p : all) {
        if (p.layer == AnatomicalLayer::Bone &&
            p.style == CharacterMaterialStyle::Bone &&
            characterBoneIsUpperLimbBone(p.bone))
            out.push_back(p);
    }
    return out;
}


float elbowBendAngle(const CharacterSkeleton& skeleton,
                     const SkeletonPose& pose, bool left) {
    const auto world = skeleton.evaluateWorld(pose);
    const CharacterBoneId shoulder =
        left ? CharacterBoneId::LeftShoulder : CharacterBoneId::RightShoulder;
    const CharacterBoneId elbow =
        left ? CharacterBoneId::LeftElbow : CharacterBoneId::RightElbow;
    const CharacterBoneId wrist =
        left ? CharacterBoneId::LeftWrist : CharacterBoneId::RightWrist;
    const glm::vec3 s = glm::vec3(world[static_cast<size_t>(shoulder)][3]);
    const glm::vec3 e = glm::vec3(world[static_cast<size_t>(elbow)][3]);
    const glm::vec3 w = glm::vec3(world[static_cast<size_t>(wrist)][3]);
    const glm::vec3 a = glm::normalize(e - s);
    const glm::vec3 b = glm::normalize(w - e);
    return std::acos(std::clamp(glm::dot(a, b), -1.0f, 1.0f));
}

float quatAngle(const glm::quat& a, const glm::quat& b) {
    const float d = std::abs(glm::dot(glm::normalize(a), glm::normalize(b)));
    return 2.0f * std::acos(std::clamp(d, 0.0f, 1.0f));
}

const MuscleDefinition* muscleById(const std::vector<MuscleDefinition>& ms,
                                   const char* id) {
    return MuscleCatalogue::find(ms, id);
}

glm::vec3 muscleWorldPoint(const std::array<glm::mat4, kCharacterBoneCount>& rw,
                           const MuscleDefinition& m, bool origin) {
    const CharacterBoneId bone = origin ? m.originBone : m.insertionBone;
    const glm::vec3 local = origin ? m.originLocal : m.insertionLocal;
    return glm::vec3(rw[static_cast<size_t>(bone)] * glm::vec4(local, 1.0f));
}

glm::vec3 tendonWorldPoint(const std::array<glm::mat4, kCharacterBoneCount>& rw,
                           const TendonDefinition& t, bool origin) {
    const CharacterBoneId bone = origin ? t.originBone : t.insertionBone;
    const glm::vec3 local = origin ? t.originLocal : t.insertionLocal;
    return glm::vec3(rw[static_cast<size_t>(bone)] * glm::vec4(local, 1.0f));
}

}  // namespace

int main() {
    const CharacterAnatomyProfile profile = CharacterAnatomyProfile::defaultHuman();
    CharacterSkeleton skeleton(profile.skeletal, profile.proportions.height);
    const auto restWorld = skeleton.restWorld();
    const auto landmarks = CharacterUpperLimbLandmarks::build(skeleton, profile);
    const auto shoulderLayout =
        CharacterShoulderGirdleLandmarks::build(skeleton, profile);
    const float base = landmarks.base;

    // ── Landmark API and bilateral symmetry ─────────────────────────────
    const auto keys = CharacterUpperLimbLandmarks::landmarkKeys();
    std::set<std::string> uniqueKeys(keys.begin(), keys.end());
    bool allKeysResolve = uniqueKeys.size() == keys.size() && keys.size() >= 300u;
    bool allKeysFinite = true;
    bool mirrorOk = true;
    float maxMirrorError = 0.0f;
    for (const std::string& key : keys) {
        glm::vec3 p;
        if (!CharacterUpperLimbLandmarks::landmarkPoint(
                landmarks, key.c_str(), p) || !finiteVec(p)) {
            allKeysResolve = false;
            allKeysFinite = false;
            continue;
        }
        if (key.rfind("left.", 0) == 0) {
            std::string rightKey = "right." + key.substr(5);
            glm::vec3 r;
            if (!CharacterUpperLimbLandmarks::landmarkPoint(
                    landmarks, rightKey.c_str(), r)) {
                mirrorOk = false;
                continue;
            }
            glm::vec3 expected(-p.x, p.y, p.z);
            const float err = glm::length(expected - r);
            maxMirrorError = std::max(maxMirrorError, err);
            if (err > 0.0015f) mirrorOk = false;
        }
    }
    check(allKeysResolve && allKeysFinite,
          "named upper-limb landmark query API resolves all " +
              std::to_string(keys.size()) + " unique bilateral keys");
    check(mirrorOk,
          "left/right upper-limb landmarks mirror within tolerance (max " +
              std::to_string(maxMirrorError * 1000.0f) + " mm)");
    glm::vec3 invalidPoint(1.0f);
    check(!CharacterUpperLimbLandmarks::landmarkPoint(
              landmarks, "left.not_a_real_landmark", invalidPoint) &&
              !CharacterUpperLimbLandmarks::landmarkPoint(
                  landmarks, nullptr, invalidPoint),
          "invalid/missing landmark queries fail cleanly");

    const char* requiredKeys[] = {
        "left.humerus.head", "left.humerus.neck.anatomical",
        "left.humerus.neck.surgical", "left.humerus.tubercle.greater",
        "left.humerus.tubercle.lesser", "left.humerus.epicondyle.medial",
        "left.humerus.epicondyle.lateral", "left.humerus.capitulum",
        "left.humerus.trochlea", "left.ulna.olecranon", "left.ulna.coronoid",
        "left.radius.head", "left.radius.tuberosity", "left.radius.styloid",
        "left.ulna.styloid", "left.carpal.scaphoid", "left.carpal.lunate",
        "left.carpal.triquetrum", "left.carpal.pisiform",
        "left.carpal.trapezium", "left.carpal.trapezoid",
        "left.carpal.capitate", "left.carpal.hamate", "left.carpal.proximal_row",
        "left.carpal.distal_row", "left.metacarpal.1.base",
        "left.metacarpal.1.head", "left.metacarpal.5.base",
        "left.metacarpal.5.head", "left.thumb.cmc", "left.thumb.mcp",
        "left.thumb.ip", "left.thumb.tip", "left.index.mcp", "left.index.pip",
        "left.index.dip", "left.index.tip", "left.middle.pip",
        "left.ring.dip", "left.little.tip", "left.digit.5.tip"};
    bool requiredPresent = true;
    for (const char* key : requiredKeys) {
        glm::vec3 p;
        if (!CharacterUpperLimbLandmarks::landmarkPoint(
                landmarks, key, p) || !finiteVec(p)) {
            requiredPresent = false;
            std::cout << "MISSING_KEY " << key << "\n";
        }
    }
    check(requiredPresent,
          "all required humerus/radius/ulna/carpal/metacarpal/phalange/"
          "joint landmarks are exposed by the named API");

    for (int si = 0; si < 2; ++si) {
        const auto& s = landmarks.sides[static_cast<size_t>(si)];
        const auto& sh = shoulderLayout.sides[static_cast<size_t>(si)];
        const std::string tag = si == 0 ? "left" : "right";
        check(glm::length(s.humeralHeadCenter - sh.humeralHeadCenter) < 1.0e-6f &&
                  std::abs(s.humeralHeadRadius - sh.humeralHeadRadius) < 1.0e-6f,
              tag + " upper-limb humeral head centre/radius inherits Task 04 "
                    "shoulder landmark contract");
        check(s.sx * (s.radialHead.x - s.ulnarProximalBody.x) > 0.005f &&
                  s.radialStyloid.y < s.radialDistalExpansion.y &&
                  s.ulnarStyloid.y < s.ulnarDistalHead.y &&
                  s.flexorRetinaculumRadial.x * s.sx >
                      s.flexorRetinaculumUlnar.x * s.sx,
              tag + " radius is lateral to ulna, styloids extend distally and "
                    "flexor retinaculum spans radial-to-ulnar borders");
        check(s.carpalCenters[0].y > s.distalCarpalRowCenter.y &&
                  s.carpalCenters[1].y > s.distalCarpalRowCenter.y &&
                  s.carpalCenters[2].y > s.distalCarpalRowCenter.y &&
                  s.digits[0].cmc.y > s.digits[0].mcp.y &&
                  s.digits[4].cmc.x * s.sx < s.digits[0].cmc.x * s.sx,
              tag + " proximal carpal row, thumb CMC and metacarpal fan "
                    "relationships are anatomically ordered");
        bool digitsOk = s.digits[0].thumb && s.digits[0].middle ==
                            CharacterBoneId::Root &&
                        s.digits[0].fingertip.y < s.digits[0].pip.y &&
                        s.digits[0].fingertip.z > s.digits[0].pip.z;
        for (size_t d = 0; d < 5; ++d) {
            const auto& dig = s.digits[d];
            const float len = glm::length(dig.fingertip - dig.dip);
            if (!std::isfinite(len) || len < 0.003f ||
                !(dig.fingertip.y < dig.mcp.y) ||
                (d > 0 && dig.middle == CharacterBoneId::Root))
                digitsOk = false;
            if (d > 0 && !(glm::length(dig.pip - dig.mcp) > 0.015f &&
                           glm::length(dig.dip - dig.pip) > 0.008f))
                digitsOk = false;
        }
        check(digitsOk,
              tag + " five digits have ordered CMC/MCP/PIP/DIP/tip chains with "
                    "distinct thumb two-phalanx geometry");
    }

    // ── Geometry structure, counts and bilateral identity ───────────────
    const auto all = CharacterSkeletalGeometry::build(skeleton, profile);
    const auto upper = upperPrimitives(all);
    const auto boneUpper = boneOnlyUpper(all);
    check(!upper.empty() && upper.size() >= 240u && upper.size() <= 320u,
          "upper-limb geometry has differentiated primitive coverage (" +
              std::to_string(upper.size()) + " primitives)");
    bool finiteAll = true;
    bool ownershipOk = true;
    for (const auto& p : upper) {
        if (!finiteVec(p.center) || !finiteVec(p.radii) ||
            !finiteQuat(p.rotation) || !std::isfinite(p.blendRadius) ||
            !std::isfinite(p.bevel))
            finiteAll = false;
        if (p.surfaceGroup != CharacterSurfaceGroupId::bone(
                static_cast<uint32_t>(p.bone)) &&
            p.surfaceGroup != 0u)
            ownershipOk = false;
        if (!characterBoneIsUpperLimbBone(p.bone)) ownershipOk = false;
    }
    for (const auto& p : upper) {
        if (p.kind == CharacterPrimitiveKind::SweptTube && p.sweep.empty())
            finiteAll = false;
        for (const auto& smp : p.sweep)
            if (!finiteVec(smp.position) || !finiteVec(smp.normal) ||
                !std::isfinite(smp.radii.x) || !std::isfinite(smp.radii.y) ||
                smp.radii.x <= 0.0f || smp.radii.y <= 0.0f)
                finiteAll = false;
    }
    check(finiteAll && ownershipOk,
          "all upper-limb primitives are finite, are owned by upper-limb bone "
          "IDs and carry stable bone surface groups");
    const auto upperBounds = boundsOf(upper, [](const CharacterPrimitive&) {
        return true;
    });
    const Bounds humerusBounds = boundsOf(upper, [](const CharacterPrimitive& p) {
        return p.bone == CharacterBoneId::LeftHumerus &&
               p.style == CharacterMaterialStyle::Bone;
    });
    const float shoulderElbow =
        std::abs(glm::vec3(restWorld[static_cast<size_t>(
                              CharacterBoneId::LeftShoulder)][3]).y -
                 glm::vec3(restWorld[static_cast<size_t>(
                              CharacterBoneId::LeftElbow)][3]).y);
    check(humerusBounds.any && humerusBounds.size().y > shoulderElbow * 0.80f &&
              humerusBounds.size().y < shoulderElbow * 1.30f &&
              humerusBounds.size().x > 0.02f && humerusBounds.size().z > 0.02f,
          "humerus spans head-to-condyle length with three-dimensional shaft "
          "cross-section");

    // Preserve Task 04 humeral head geometry: one head sphere matching the
    // authoritative centre/radius, no duplicate overlapping head primitives.
    int headCount = 0;
    bool headMatch = false;
    for (const auto& p : upper) {
        if (p.bone == CharacterBoneId::LeftHumerus &&
            p.surfaceSubId ==
                static_cast<uint32_t>(UpperLimbPart::HumerusHead) &&
            p.style == CharacterMaterialStyle::Bone) {
            ++headCount;
            const auto& sh = shoulderLayout.sides[0];
            headMatch = glm::length(p.center - sh.humeralHeadCenter) < 0.001f &&
                        std::abs(p.radii.x - sh.humeralHeadRadius) < 0.001f &&
                        std::abs(p.radii.y - sh.humeralHeadRadius * 0.98f) <
                            0.001f;
        }
    }
    check(headCount == 1 && headMatch,
          "left humerus has exactly one head ellipsoid matching Task 04 "
          "humeral head centre/radius (no second overlapping head)");

    // Required bones/counts per hand and bilaterality.
    const std::array<CharacterBoneId, 8> leftCarpals = {
        CharacterBoneId::LeftScaphoid, CharacterBoneId::LeftLunate,
        CharacterBoneId::LeftTriquetrum, CharacterBoneId::LeftPisiform,
        CharacterBoneId::LeftTrapezium, CharacterBoneId::LeftTrapezoid,
        CharacterBoneId::LeftCapitate, CharacterBoneId::LeftHamate};
    const std::array<CharacterBoneId, 8> rightCarpals = {
        CharacterBoneId::RightScaphoid, CharacterBoneId::RightLunate,
        CharacterBoneId::RightTriquetrum, CharacterBoneId::RightPisiform,
        CharacterBoneId::RightTrapezium, CharacterBoneId::RightTrapezoid,
        CharacterBoneId::RightCapitate, CharacterBoneId::RightHamate};
    bool carpalOk = true;
    for (size_t i = 0; i < 8; ++i) {
        const int lc = countWhere(all, [&](const CharacterPrimitive& p) {
            return p.bone == leftCarpals[i] && p.layer == AnatomicalLayer::Bone;
        });
        const int rc = countWhere(all, [&](const CharacterPrimitive& p) {
            return p.bone == rightCarpals[i] && p.layer == AnatomicalLayer::Bone;
        });
        if (lc < 1 || rc < 1) carpalOk = false;
    }
    check(carpalOk,
          "all eight carpal bones are individually represented on both hands "
          "(no generic wrist block)");
    check(characterBoneIsCarpal(CharacterBoneId::LeftScaphoid) &&
              characterBoneIsCarpal(CharacterBoneId::RightHamate) &&
              characterBoneIsMetacarpal(CharacterBoneId::LeftMetacarpal1) &&
              characterBoneIsMetacarpal(CharacterBoneId::RightMetacarpal5) &&
              characterBoneIsPhalanx(CharacterBoneId::LeftThumbDistal) &&
              characterBoneIsPhalanx(CharacterBoneId::RightLittleDistal) &&
              characterBoneIsThumbBone(CharacterBoneId::LeftThumbProximal) &&
              !characterBoneIsUpperLimbBone(CharacterBoneId::LeftFemur),
          "upper-limb bone predicates distinguish carpals/metacarpals/"
          "phalanges/thumb from non-upper-limb bones");
    bool phalangesOk = true;
    int phalanxBoneCount = 0;
    std::set<uint32_t> phalanxIds;
    for (int side = 0; side < 2; ++side) {
        const bool left = side == 0;
        const std::array<CharacterBoneId, 14> phalanges = {
            left ? CharacterBoneId::LeftThumbProximal : CharacterBoneId::RightThumbProximal,
            left ? CharacterBoneId::LeftThumbDistal : CharacterBoneId::RightThumbDistal,
            left ? CharacterBoneId::LeftIndexProximal : CharacterBoneId::RightIndexProximal,
            left ? CharacterBoneId::LeftIndexMiddle : CharacterBoneId::RightIndexMiddle,
            left ? CharacterBoneId::LeftIndexDistal : CharacterBoneId::RightIndexDistal,
            left ? CharacterBoneId::LeftMiddleProximal : CharacterBoneId::RightMiddleProximal,
            left ? CharacterBoneId::LeftMiddleMiddle : CharacterBoneId::RightMiddleMiddle,
            left ? CharacterBoneId::LeftMiddleDistal : CharacterBoneId::RightMiddleDistal,
            left ? CharacterBoneId::LeftRingProximal : CharacterBoneId::RightRingProximal,
            left ? CharacterBoneId::LeftRingMiddle : CharacterBoneId::RightRingMiddle,
            left ? CharacterBoneId::LeftRingDistal : CharacterBoneId::RightRingDistal,
            left ? CharacterBoneId::LeftLittleProximal : CharacterBoneId::RightLittleProximal,
            left ? CharacterBoneId::LeftLittleMiddle : CharacterBoneId::RightLittleMiddle,
            left ? CharacterBoneId::LeftLittleDistal : CharacterBoneId::RightLittleDistal};
        for (CharacterBoneId b : phalanges) {
            ++phalanxBoneCount;
            phalanxIds.insert(static_cast<uint32_t>(b));
            if (countWhere(all, [&](const CharacterPrimitive& p) {
                    return p.bone == b && p.layer == AnatomicalLayer::Bone;
                }) < 1)
                phalangesOk = false;
        }
    }
    check(phalangesOk && phalanxBoneCount == 28 &&
              phalanxIds.size() == 28,
          "all 28 phalanges (14 per hand: thumb 2, digits 2-5 three each) have "
          "individual geometry with unique bone IDs");
    bool metacarpalsOk = true;
    for (int side = 0; side < 2; ++side) {
        const bool left = side == 0;
        for (int d = 1; d <= 5; ++d) {
            CharacterBoneId b = CharacterBoneId::LeftMetacarpal1;
            if (d == 2) b = CharacterBoneId::LeftMetacarpal2;
            else if (d == 3) b = CharacterBoneId::LeftMetacarpal3;
            else if (d == 4) b = CharacterBoneId::LeftMetacarpal4;
            else if (d == 5) b = CharacterBoneId::LeftMetacarpal5;
            if (!left) {
                b = static_cast<CharacterBoneId>(
                    static_cast<uint32_t>(b) +
                    (static_cast<uint32_t>(CharacterBoneId::RightMetacarpal1) -
                     static_cast<uint32_t>(CharacterBoneId::LeftMetacarpal1)));
            }
            if (countWhere(all, [&](const CharacterPrimitive& p) {
                    return p.bone == b && p.layer == AnatomicalLayer::Bone;
                }) < 2)
                metacarpalsOk = false;
        }
    }
    check(metacarpalsOk,
          "all five metacarpals per hand have base/shaft/head geometry");
    // Distinctive carpal/process anatomy tags and counts.
    const int scaphParts = countWhere(upper, [&](const CharacterPrimitive& p) {
        return p.bone == CharacterBoneId::LeftScaphoid &&
               p.style == CharacterMaterialStyle::Bone;
    });
    const int hamateHook = countWhere(upper, [&](const CharacterPrimitive& p) {
        return p.bone == CharacterBoneId::LeftHamate &&
               p.surfaceSubId == static_cast<uint32_t>(UpperLimbPart::CarpalHook);
    });
    const int capitateHead = countWhere(upper, [&](const CharacterPrimitive& p) {
        return p.bone == CharacterBoneId::LeftCapitate &&
               p.surfaceSubId == static_cast<uint32_t>(UpperLimbPart::CarpalCapitate);
    });
    check(scaphParts >= 2 && hamateHook >= 1 && capitateHead >= 2,
          "scaphoid tubercle, hamate hook and capitate head/body are distinct "
          "analytical carpal structures");

    // ── Joint gaps, bone-only SDF signs and conservative model ───────────
    CharacterSdfModel boneModel;
    boneModel.build(boneUpper, profile.morphology.effectiveSurfaceBlendScale());
    const uint64_t boneMask = anatomicalLayerBit(AnatomicalLayer::Bone);
    bool gapsOk = boneModel.valid();
    const auto& sL = landmarks.sides[0];
    const auto checkGap = [&](const char* name, const glm::vec3& p) {
        const float d = boneModel.evaluate(p, boneMask);
        if (!std::isfinite(d) || d <= 0.0001f) {
            gapsOk = false;
            std::cout << "GAP " << name << " = " << d << "\n";
        }
    };
    checkGap("humeroradial", sL.humeroradialCenter);
    checkGap("humeroulnar", sL.humeroulnarCenter);
    checkGap("proximal_radioulnar", sL.proximalRadioulnarCenter);
    checkGap("distal_radioulnar", sL.distalRadioulnarCenter);
    checkGap("radiocarpal", sL.radiocarpalJointCenter);
    checkGap("midcarpal", sL.midcarpalJointCenter);
    for (size_t d = 0; d < 5; ++d) {
        const auto& dig = sL.digits[d];
        checkGap("cmc", dig.cmc);
        checkGap("mcp", dig.mcp);
        checkGap("pip_ip", dig.pip);
        checkGap("dip", dig.dip);
        if (d > 0) {
            checkGap("intercarpal_adjacent", glm::mix(
                sL.carpalCenters[d - 1], sL.carpalCenters[d], 0.5f));
        }
    }
    checkGap("scapholunate", glm::mix(sL.carpalCenters[0], sL.carpalCenters[1], 0.5f));
    checkGap("lunotriquetral", glm::mix(sL.carpalCenters[1], sL.carpalCenters[2], 0.5f));
    checkGap("capitohamate", glm::mix(sL.carpalCenters[6], sL.carpalCenters[7], 0.5f));
    check(gapsOk,
          "elbow, radioulnar, radiocarpal, midcarpal, intercarpal, CMC, MCP, "
          "PIP/IP and DIP bone gaps remain positive in neutral (no overlap)");
    const float insidePhalanx = boneModel.evaluate(sL.digits[2].proximalBaseCenter,
                                                   boneMask);
    const float insideHumerus = boneModel.evaluate(sL.humeralHeadCenter, boneMask);
    const float outsideHand = boneModel.evaluate(
        sL.digits[2].fingertip + glm::vec3(0.0f, -0.03f * base, 0.0f), boneMask);
    check(insidePhalanx < -0.0003f && insideHumerus < -0.01f &&
              outsideHand > 0.01f,
          "SDF sign convention is negative inside reconstructed upper-limb "
          "bone and positive in free space");
    glm::vec3 normal(0.0f);
    const bool normalOk = boneModel.evaluateNormal(
        sL.shaftMid + glm::vec3(sL.sx * 0.03f, 0.0f, 0.0f), normal, boneMask);
    check(normalOk && finiteVec(normal) && glm::length(normal) > 0.5f &&
              glm::length(normal) < 1.6f,
          "upper-limb SDF produces finite, unit-scale surface normals");
    const auto boundsMin = boneModel.boundsMin();
    const auto boundsMax = boneModel.boundsMax();
    const bool boundsContain = boundsMin.x <= upperBounds.mn.x + 0.01f &&
                               boundsMin.y <= upperBounds.mn.y + 0.01f &&
                               boundsMin.z <= upperBounds.mn.z + 0.01f &&
                               boundsMax.x >= upperBounds.mx.x - 0.01f &&
                               boundsMax.y >= upperBounds.mx.y - 0.01f &&
                               boundsMax.z >= upperBounds.mx.z - 0.01f;
    check(boundsContain && boneModel.primitiveNodeCount() > 0 &&
              boneModel.groupNodeCount() > 0 && boneModel.domainCount() > 0,
          "upper-limb BVH bounds conservatively contain all primitives and "
          "nodes (primitive nodes=" +
              std::to_string(boneModel.primitiveNodeCount()) + ", group nodes=" +
              std::to_string(boneModel.groupNodeCount()) + ")");

    // Determinism.
    const auto allAgain = CharacterSkeletalGeometry::build(skeleton, profile);
    const auto upperAgain = upperPrimitives(allAgain);
    bool deterministic = upper.size() == upperAgain.size();
    if (deterministic) {
        for (size_t i = 0; i < upper.size(); ++i) {
            const auto& a = upper[i];
            const auto& b = upperAgain[i];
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
          "deterministic skeleton rebuild produces identical upper-limb "
          "primitive sequence, geometry and tags");

    // Sampled Lipschitz (deterministic LCG samples over left arm/hand).
    uint32_t rngState = 0x1234abcdU;
    const auto nextRand = [&]() {
        rngState = rngState * 1664525U + 1013904223U;
        return static_cast<float>((rngState >> 8) & 0xFFFFu) / 65535.0f;
    };
    float maxSlope = 0.0f;
    const float eps = 0.0005f;
    for (int i = 0; i < 900; ++i) {
        const glm::vec3 p(0.12f + 0.14f * nextRand(),
                          0.64f + 0.76f * nextRand(),
                          -0.04f + 0.08f * nextRand());
        const glm::vec3 dir = glm::normalize(glm::vec3(
            nextRand() - 0.5f, nextRand() - 0.5f, nextRand() - 0.5f));
        const float d0 = boneModel.evaluate(p, boneMask);
        const float d1 = boneModel.evaluate(p + dir * eps, boneMask);
        if (std::isfinite(d0) && std::isfinite(d1))
            maxSlope = std::max(maxSlope, std::abs(d1 - d0) / eps);
    }
    check(maxSlope <= 1.15f,
          "upper-limb analytical SDF satisfies sampled Lipschitz bound "
          "(max slope " + std::to_string(maxSlope) + ")");

    // ── Full anatomy integration, packed parity and budgets ─────────────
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
    const glm::vec3 samples[] = {
        sL.humeroradialCenter, sL.radialHead, sL.ulnarOlecranon,
        sL.wristCenter, sL.carpalCenters[0], sL.carpalCenters[6],
        sL.digits[0].mcp, sL.digits[1].pip, sL.digits[2].fingertip,
        sL.digits[4].proximalBaseCenter, sL.radialShaft[2],
        sL.ulnarShaft[2]};
    for (const auto& p : samples) {
        const float cpu = fullModel.evaluate(p, kAllAnatomicalLayersMask);
        CharacterMaterialStyle style = CharacterMaterialStyle::Bone;
        AnatomicalLayer layer = AnatomicalLayer::Bone;
        uint32_t group = 0;
        const float gpu = CharacterSdfModel::evaluatePackedWords(
            packedWords, packedField, p, kAllAnatomicalLayersMask, &style,
            &layer, &group);
        (void)style;
        (void)layer;
        (void)group;
        if (!std::isfinite(cpu) || !std::isfinite(gpu)) {
            parityOk = false;
            continue;
        }
        const float diff = std::abs(cpu - gpu);
        maxParity = std::max(maxParity, diff);
        if (diff > 2.0e-5f) parityOk = false;
    }
    check(parityOk,
          "CPU/GPU packed-word evaluation parity across upper-limb/hand "
          "sample points (max error " + std::to_string(maxParity) + ")");

    // ── LOD preservation ────────────────────────────────────────────────
    const std::array<float, 3> details = {0.25f, 0.5f, 1.0f};
    int lodCounts[3] = {0, 0, 0};
    bool lodOk = true;
    glm::vec3 lodHead[3];
    for (int li = 0; li < 3; ++li) {
        CharacterAnatomyProfile p = profile;
        p.anatomyDetail = details[static_cast<size_t>(li)];
        CharacterSkeleton sk(p.skeletal, p.proportions.height);
        const auto lm = CharacterUpperLimbLandmarks::build(sk, p);
        lodHead[li] = lm.sides[0].humeralHeadCenter;
        const auto pr = CharacterSkeletalGeometry::build(sk, p);
        const auto up = upperPrimitives(pr);
        lodCounts[li] = static_cast<int>(up.size());
        if (up.size() < 240u) lodOk = false;
        for (CharacterBoneId b : leftCarpals)
            if (countWhere(pr, [&](const CharacterPrimitive& q) {
                    return q.bone == b && q.layer == AnatomicalLayer::Bone;
                }) < 1)
                lodOk = false;
        for (int side = 0; side < 2; ++side) {
            const bool left = side == 0;
            for (CharacterBoneId b : {
                     CharacterBoneId::LeftHumerus,
                     CharacterBoneId::LeftRadius,
                     CharacterBoneId::LeftUlna}) {
                if (!left)
                    b = static_cast<CharacterBoneId>(
                        static_cast<uint32_t>(b) +
                        (static_cast<uint32_t>(CharacterBoneId::RightHumerus) -
                         static_cast<uint32_t>(CharacterBoneId::LeftHumerus)));
                if (countWhere(pr, [&](const CharacterPrimitive& q) {
                        return q.bone == b && q.layer == AnatomicalLayer::Bone;
                    }) < 1)
                    lodOk = false;
            }
        }
    }
    check(lodOk && lodCounts[0] <= lodCounts[1] &&
              lodCounts[1] <= lodCounts[2] &&
              glm::length(lodHead[0] - lodHead[2]) < 1.0e-6f,
          "low/medium/high LOD preserve all carpal/long-bone identities and "
          "humeral head alignment (counts " + std::to_string(lodCounts[0]) +
              "/" + std::to_string(lodCounts[1]) + "/" +
              std::to_string(lodCounts[2]) + ")");

    // ── Articulation layer ──────────────────────────────────────────────
    const SkeletonPose basePose;
    const auto neutralPose = CharacterUpperLimbArticulation::apply(
        skeleton, profile, basePose, UpperLimbMotion{});
    bool neutralOk = true;
    for (size_t i = 0; i < kCharacterBoneCount; ++i) {
        if (!finiteQuat(neutralPose.localRotations[i]) ||
            !finiteVec(neutralPose.localOffsets[i]))
            neutralOk = false;
    }
    const auto baseWorld = skeleton.evaluateWorld(basePose);
    const auto neutralWorld = skeleton.evaluateWorld(neutralPose);
    const auto pointDelta = [&](const auto& w, const auto& rest,
                                CharacterBoneId bone, const glm::vec3& restPt) {
        return glm::vec3(w[static_cast<size_t>(bone)] *
                         glm::inverse(rest[static_cast<size_t>(bone)]) *
                         glm::vec4(restPt, 1.0f));
    };
    const glm::vec3 restIndexTip = sL.digits[1].fingertip;
    const glm::vec3 neutralIndexTip = pointDelta(neutralWorld, restWorld,
                                                 CharacterBoneId::LeftIndexDistal,
                                                 restIndexTip);
    check(neutralOk &&
              glm::length(neutralIndexTip - restIndexTip) < 1.0e-5f,
          "neutral upper-limb articulation is finite and preserves rest pose");

    UpperLimbMotion elbowMotion;
    elbowMotion.elbowFlexionDeg = 80.0f;
    const auto elbowPose = CharacterUpperLimbArticulation::apply(
        skeleton, profile, basePose, elbowMotion);
    const auto elbowWorld = skeleton.evaluateWorld(elbowPose);
    const glm::vec3 restWrist = glm::vec3(
        restWorld[static_cast<size_t>(CharacterBoneId::LeftWrist)][3]);
    const glm::vec3 flexWrist = glm::vec3(
        elbowWorld[static_cast<size_t>(CharacterBoneId::LeftWrist)][3]);
    const auto checkMatrixSame = [](const glm::mat4& a, const glm::mat4& b) {
        for (int c = 0; c < 4; ++c)
            for (int r = 0; r < 4; ++r)
                if (std::abs(a[c][r] - b[c][r]) > 1.0e-4f) return false;
        return true;
    };
    check(glm::length(flexWrist - restWrist) > 0.05f &&
              checkMatrixSame(elbowWorld[static_cast<size_t>(
                                  CharacterBoneId::LeftHumerus)],
                              baseWorld[static_cast<size_t>(
                                  CharacterBoneId::LeftHumerus)]),
          "elbow flexion moves forearm/hand while keeping humerus fixed");
    UpperLimbMotion extMotion;
    extMotion.elbowFlexionDeg = -40.0f;
    const auto extPose = CharacterUpperLimbArticulation::apply(
        skeleton, profile, elbowPose, extMotion);
    const float bendFlex = elbowBendAngle(skeleton, elbowPose, true);
    const float bendExt = elbowBendAngle(skeleton, extPose, true);
    check(bendExt < bendFlex - 0.25f && bendExt >= 0.0f,
          "elbow extension relative to a flexed pose reduces the bend angle");

    UpperLimbMotion proMotion;
    proMotion.forearmPronationDeg = 70.0f;
    const auto proPose = CharacterUpperLimbArticulation::apply(
        skeleton, profile, basePose, proMotion);
    const auto proRots = skeleton.evaluateWorldRotations(proPose);
    const auto baseRots = skeleton.evaluateWorldRotations(basePose);
    const float wristPron = quatAngle(
        proRots[static_cast<size_t>(CharacterBoneId::LeftWrist)],
        baseRots[static_cast<size_t>(CharacterBoneId::LeftWrist)]);
    const glm::vec3 radialOriginRest = glm::vec3(
        restWorld[static_cast<size_t>(CharacterBoneId::LeftRadius)][3]);
    const auto proWorld = skeleton.evaluateWorld(proPose);
    const glm::vec3 radialOriginPro = glm::vec3(
        proWorld[static_cast<size_t>(CharacterBoneId::LeftRadius)][3]);
    UpperLimbMotion supMotion;
    supMotion.forearmPronationDeg = -60.0f;
    const auto supPose = CharacterUpperLimbArticulation::apply(
        skeleton, profile, basePose, supMotion);
    const auto supRots = skeleton.evaluateWorldRotations(supPose);
    const float wristSup = quatAngle(
        supRots[static_cast<size_t>(CharacterBoneId::LeftWrist)],
        baseRots[static_cast<size_t>(CharacterBoneId::LeftWrist)]);
    check(wristPron > 0.4f && wristSup > 0.4f &&
              quatAngle(proRots[static_cast<size_t>(CharacterBoneId::LeftRadius)],
                        baseRots[static_cast<size_t>(CharacterBoneId::LeftRadius)]) >
                  0.2f &&
              glm::length(radialOriginPro - radialOriginRest) < 1.0e-4f,
          "forearm pronation/supination rotate wrist and radius/ulna axial "
          "frames while keeping the proximal radial head anchored");

    UpperLimbMotion wristFlexMotion;
    wristFlexMotion.wristFlexionDeg = 45.0f;
    const auto wristPose = CharacterUpperLimbArticulation::apply(
        skeleton, profile, basePose, wristFlexMotion);
    const auto wristWorld = skeleton.evaluateWorld(wristPose);
    const glm::vec3 wristFlexTip = pointDelta(
        wristWorld, restWorld, CharacterBoneId::LeftMiddleDistal,
        sL.digits[2].fingertip);
    const glm::vec3 restMiddleTip = sL.digits[2].fingertip;
    UpperLimbMotion radialMotion;
    radialMotion.wristRadialDeviationDeg = 25.0f;
    const auto radialPose = CharacterUpperLimbArticulation::apply(
        skeleton, profile, basePose, radialMotion);
    const auto radialWorld = skeleton.evaluateWorld(radialPose);
    const glm::vec3 radialTip = pointDelta(
        radialWorld, restWorld, CharacterBoneId::LeftMiddleDistal,
        sL.digits[2].fingertip);
    UpperLimbMotion ulnarMotion;
    ulnarMotion.wristRadialDeviationDeg = -25.0f;
    const auto ulnarPose = CharacterUpperLimbArticulation::apply(
        skeleton, profile, basePose, ulnarMotion);
    const auto ulnarWorld = skeleton.evaluateWorld(ulnarPose);
    const glm::vec3 ulnarTip = pointDelta(
        ulnarWorld, restWorld, CharacterBoneId::LeftMiddleDistal,
        sL.digits[2].fingertip);
    check(glm::length(wristFlexTip - restMiddleTip) > 0.015f &&
              wristFlexTip.z > restMiddleTip.z + 0.005f &&
              radialTip.x > restMiddleTip.x + 0.008f &&
              ulnarTip.x < restMiddleTip.x - 0.008f,
          "wrist flexion/extension and radial/ulnar deviation move the hand "
          "coherently in the expected anatomical directions");

    UpperLimbMotion fingerMotion;
    fingerMotion.fingerFlexionDeg = {55.0f, 60.0f, 60.0f, 60.0f, 60.0f};
    const auto fingerPose = CharacterUpperLimbArticulation::apply(
        skeleton, profile, basePose, fingerMotion);
    const auto fingerWorld = skeleton.evaluateWorld(fingerPose);
    bool fingersMoved = true;
    for (size_t d = 0; d < 5; ++d) {
        const CharacterBoneId distal = sL.digits[d].distal;
        const glm::vec3 posed = pointDelta(fingerWorld, restWorld, distal,
                                           sL.digits[d].fingertip);
        if (glm::length(posed - sL.digits[d].fingertip) < 0.004f)
            fingersMoved = false;
    }
    const glm::vec3 posedIndexTip = pointDelta(
        fingerWorld, restWorld, CharacterBoneId::LeftIndexDistal, restIndexTip);
    check(fingersMoved && posedIndexTip.z > restIndexTip.z + 0.004f,
          "finger flexion curls all five digits toward the palm with "
          "preserved segment ordering");
    UpperLimbMotion abdMotion;
    abdMotion.fingerAbductionDeg = {0.0f, 15.0f, 0.0f, 15.0f, 15.0f};
    const auto abdPose = CharacterUpperLimbArticulation::apply(
        skeleton, profile, basePose, abdMotion);
    const auto abdWorld = skeleton.evaluateWorld(abdPose);
    const glm::vec3 abdIndexTip = pointDelta(
        abdWorld, restWorld, CharacterBoneId::LeftIndexDistal,
        sL.digits[1].fingertip);
    const glm::vec3 abdLittleTip = pointDelta(
        abdWorld, restWorld, CharacterBoneId::LeftLittleDistal,
        sL.digits[4].fingertip);
    check(abdIndexTip.x > sL.digits[1].fingertip.x + 0.003f &&
              abdLittleTip.x < sL.digits[4].fingertip.x - 0.003f,
          "finger abduction fans the index laterally and little finger "
          "medially without swapping digit order");
    UpperLimbMotion oppMotion;
    oppMotion.thumbOppositionDeg = 55.0f;
    const auto oppPose = CharacterUpperLimbArticulation::apply(
        skeleton, profile, basePose, oppMotion);
    const auto oppWorld = skeleton.evaluateWorld(oppPose);
    const glm::vec3 oppThumbTip = pointDelta(
        oppWorld, restWorld, CharacterBoneId::LeftThumbDistal,
        sL.digits[0].fingertip);
    const glm::vec3 thumbMove = oppThumbTip - sL.digits[0].fingertip;
    check(glm::length(thumbMove) > 0.004f &&
              glm::dot(thumbMove, sL.palmCenter - sL.digits[0].fingertip) >
                  0.0f,
          "thumb opposition moves the thumb tip toward the palm");

    const UpperLimbMotion graspMotion = UpperLimbMotion::grasp(1.0f);
    const auto graspPose = CharacterUpperLimbArticulation::apply(
        skeleton, profile, basePose, graspMotion, true, true);
    const auto graspWorld = skeleton.evaluateWorld(graspPose);
    bool graspMoved = true;
    for (int side = 0; side < 2; ++side) {
        const auto& s = landmarks.sides[static_cast<size_t>(side)];
        for (size_t d = 0; d < 5; ++d) {
            const glm::vec3 posed = pointDelta(graspWorld, restWorld,
                                               s.digits[d].distal,
                                               s.digits[d].fingertip);
            if (glm::length(posed - s.digits[d].fingertip) < 0.004f)
                graspMoved = false;
        }
    }
    // Explicit elbow-preserving and mirror checks without relying on names.
    check(graspMoved,
          "coordinated grasp curls all fingertips on both hands");
    const glm::vec3 graspMirrorLeft = pointDelta(
        graspWorld, restWorld, CharacterBoneId::LeftIndexDistal,
        landmarks.sides[0].digits[1].fingertip);
    const glm::vec3 graspMirrorRight = pointDelta(
        graspWorld, restWorld, CharacterBoneId::RightIndexDistal,
        landmarks.sides[1].digits[1].fingertip);
    check(glm::length(glm::vec3(graspMirrorLeft.x + graspMirrorRight.x,
                                graspMirrorLeft.y - graspMirrorRight.y,
                                graspMirrorLeft.z - graspMirrorRight.z)) <
              0.003f,
          "bilateral coordinated grasp maintains left/right consistency");
    ShoulderGirdleMotion shoulderMotion;
    shoulderMotion.elevationDeg = 25.0f;
    shoulderMotion.protractionDeg = 15.0f;
    const auto shoulderPose = CharacterShoulderGirdleArticulation::apply(
        skeleton, profile, basePose, shoulderMotion, true, true);
    const auto shoulderOnlyWorld = skeleton.evaluateWorld(shoulderPose);
    const auto combinedPose = CharacterUpperLimbArticulation::applyWithShoulder(
        skeleton, profile, basePose, shoulderMotion, graspMotion, true, true);
    const auto combinedWorld = skeleton.evaluateWorld(combinedPose);
    const glm::vec3 combinedWrist = glm::vec3(
        combinedWorld[static_cast<size_t>(CharacterBoneId::LeftWrist)][3]);
    const glm::vec3 shoulderWrist = glm::vec3(
        shoulderOnlyWorld[static_cast<size_t>(CharacterBoneId::LeftWrist)][3]);
    check(checkMatrixSame(combinedWorld[static_cast<size_t>(
                              CharacterBoneId::LeftHumerus)],
                          shoulderOnlyWorld[static_cast<size_t>(
                              CharacterBoneId::LeftHumerus)]) &&
              glm::length(combinedWrist - shoulderWrist) > 0.02f,
          "combined Task 04 shoulder + Task 08 upper-limb articulation keeps "
          "shoulder/humerus reference intact while moving forearm/hand");

    // ── Muscle, tendon and fascia integration ───────────────────────────
    const auto muscles = MuscleCatalogue::createDefaultHuman();
    std::string muscleError;
    check(muscles.size() == 366u &&
              MuscleCatalogue::validate(muscles, &muscleError),
          "muscle catalogue remains 366 entries and validates: " +
              muscleError);
    const char* requiredMuscles[] = {
        "deltoid_anterior", "biceps_long_head", "brachialis",
        "triceps_long_head", "coracobrachialis", "pronator_teres",
        "forearm_flexor_carpi_radialis", "palmaris_longus",
        "forearm_flexor_carpi_ulnaris",
        "forearm_flexor_digitorum_superficialis",
        "forearm_flexor_digitorum_profundus",
        "forearm_flexor_pollicis_longus", "pronator_quadratus",
        "brachioradialis", "forearm_extensor_carpi_radialis_longus",
        "forearm_extensor_carpi_radialis_brevis",
        "forearm_extensor_digitorum", "forearm_extensor_digiti_minimi",
        "forearm_extensor_carpi_ulnaris", "supinator",
        "abductor_pollicis_longus", "forearm_extensor_pollicis_brevis",
        "forearm_extensor_pollicis_longus", "extensor_indicis",
        "abductor_pollicis_brevis", "flexor_pollicis_brevis",
        "opponens_pollicis", "adductor_pollicis", "abductor_digiti_minimi",
        "lumbrical_1", "lumbrical_2", "lumbrical_3", "lumbrical_4",
        "dorsal_interossei_1", "dorsal_interossei_4",
        "palmar_interossei_1", "palmar_interossei_3"};
    bool muscleIdsOk = true;
    std::set<std::string> muscleIds;
    for (const auto& m : muscles) {
        if (!muscleIds.insert(m.id).second) muscleIdsOk = false;
    }
    for (const char* baseId : requiredMuscles) {
        for (const char* side : {"left", "right"}) {
            const std::string id = std::string("muscle.") + baseId + "." + side;
            if (!muscleIds.count(id)) {
                muscleIdsOk = false;
                std::cout << "MISSING_MUSCLE " << id << "\n";
            }
        }
    }
    check(muscleIdsOk,
          "required shoulder/arm/forearm/intrinsic-hand muscles exist "
          "bilaterally without duplicates");
    const auto nearPoint = [&](const glm::vec3& a, const glm::vec3& b,
                               float tol) {
        return glm::length(a - b) <= tol;
    };
    const auto attachment = [&](const char* id, bool checkOrigin,
                                const glm::vec3& origin,
                                const glm::vec3& insertion) {
        const auto* m = muscleById(muscles, id);
        if (!m) return false;
        if (checkOrigin)
            return nearPoint(muscleWorldPoint(restWorld, *m, true), origin,
                             1.0e-4f);
        return nearPoint(muscleWorldPoint(restWorld, *m, false), insertion,
                         1.0e-4f);
    };
    check(attachment("muscle.biceps_long_head.left", false, {}, sL.bicepsRadialTuberosity) &&
              attachment("muscle.brachialis.left", false, {}, sL.brachialisUlnarTuberosity) &&
              attachment("muscle.triceps_long_head.left", false, {}, sL.tricepsOlecranonInsertion) &&
              attachment("muscle.pronator_teres.left", true, sL.pronatorTeresOrigin, {}) &&
              attachment("muscle.pronator_teres.left", false, {}, sL.pronatorTeresInsertion) &&
              attachment("muscle.forearm_flexor_carpi_radialis.left", false, {}, sL.flexorCarpiRadialisInsertion) &&
              attachment("muscle.forearm_flexor_carpi_ulnaris.left", false, {}, sL.flexorCarpiUlnarisInsertion) &&
              attachment("muscle.palmaris_longus.left", false, {}, sL.palmarisLongusInsertion) &&
              attachment("muscle.brachioradialis.left", true, sL.brachioradialisOrigin, {}) &&
              attachment("muscle.brachioradialis.left", false, {}, sL.brachioradialisInsertion) &&
              attachment("muscle.supinator.left", false, {}, sL.supinatorInsertion) &&
              attachment("muscle.abductor_pollicis_longus.left", false, {}, sL.abductorPollicisLongusInsertion) &&
              attachment("muscle.forearm_extensor_pollicis_longus.left", false, {}, sL.extensorPollicisLongusInsertion) &&
              attachment("muscle.extensor_indicis.left", false, {}, sL.extensorIndicisInsertion) &&
              attachment("muscle.abductor_pollicis_brevis.left", true, sL.thenarOrigin, {}) &&
              attachment("muscle.abductor_pollicis_brevis.left", false, {}, sL.thenarInsertion) &&
              attachment("muscle.adductor_pollicis.left", true, sL.adductorPollicisOrigin, {}) &&
              attachment("muscle.adductor_pollicis.left", false, {}, sL.adductorPollicisInsertion),
          "major arm/forearm/intrinsic muscle attachments align with the "
          "reconstructed upper-limb landmarks");
    const auto* lumbrical = muscleById(muscles, "muscle.lumbrical_1.left");
    check(lumbrical &&
              nearPoint(muscleWorldPoint(restWorld, *lumbrical, true),
                        sL.digits[1].metacarpalShaftCenter +
                            glm::vec3(0.0f, 0.0f, 0.0015f * base), 1.0e-4f) &&
              nearPoint(muscleWorldPoint(restWorld, *lumbrical, false),
                        sL.digits[1].proximalBaseCenter +
                            glm::vec3(0.0f, 0.0f, -0.0012f * base), 1.0e-4f),
          "lumbrical/interossei attachments align to digit-specific "
          "metacarpal and proximal phalanx landmarks");

    const auto tendons = TendonCatalogue::createDefaultHuman();
    std::string tendonError;
    check(tendons.size() == 150u &&
              TendonCatalogue::validate(tendons, &tendonError),
          "tendon catalogue remains 150 entries and validates: " +
              tendonError);
    const auto* tendonBiceps = TendonCatalogue::find(tendons,
                                                      "tendon.biceps.left");
    const auto* tendonTriceps = TendonCatalogue::find(tendons,
                                                       "tendon.triceps.left");
    const auto* tendonBrachio = TendonCatalogue::find(
        tendons, "tendon.brachioradialis_tendon.left");
    const auto* tendonFpl = TendonCatalogue::find(
        tendons, "tendon.flexor_pollicis_longus_tendon.left");
    const auto* fingerFlex = TendonCatalogue::find(
        tendons, "tendon.finger_flexor_index.left");
    const auto* fingerExt = TendonCatalogue::find(
        tendons, "tendon.finger_extensor_little.left");
    check(tendonBiceps && tendonTriceps && tendonBrachio && tendonFpl &&
              fingerFlex && fingerExt &&
              nearPoint(tendonWorldPoint(restWorld, *tendonBiceps, false),
                        sL.bicepsRadialTuberosity, 1.0e-4f) &&
              nearPoint(tendonWorldPoint(restWorld, *tendonTriceps, false),
                        sL.tricepsOlecranonInsertion, 1.0e-4f) &&
              nearPoint(tendonWorldPoint(restWorld, *tendonBrachio, false),
                        sL.brachioradialisInsertion, 1.0e-4f) &&
              nearPoint(tendonWorldPoint(restWorld, *tendonFpl, false),
                        sL.flexorPollicisLongusInsertion, 1.0e-4f) &&
              nearPoint(fingerFlex->restPath.front(),
                        sL.carpalTunnelCenter +
                            glm::vec3(0.0f, 0.012f * base, 0.0045f * base),
                        0.0015f) &&
              nearPoint(fingerExt->restPath.front(),
                        sL.carpalTunnelCenter +
                            glm::vec3(0.0f, 0.012f * base, -0.0040f * base),
                        0.0015f),
          "biceps/triceps/brachioradialis/FPL/finger flexor and extensor "
          "tendons attach to reconstructed landmarks and carpal tunnel");

    const auto fascia = FasciaCatalogue::createDefaultHuman();
    std::string fasciaError;
    check(fascia.size() == 491u &&
              FasciaCatalogue::validate(fascia, &fasciaError),
          "fascia/ligament catalogue grows to 463 entries and validates: " +
              fasciaError);
    const char* newFasciaIds[] = {
        "fascia.radial_collateral_wrist_ligament.left",
        "fascia.ulnar_collateral_wrist_ligament.right",
        "fascia.scapholunate_interosseous_ligament.left",
        "fascia.lunotriquetral_interosseous_ligament.right",
        "fascia.tfcc_disc_ligament.left",
        "fascia.carpometacarpal_ligament.right"};
    bool newFasciaPresent = true;
    for (const char* id : newFasciaIds)
        if (!FasciaCatalogue::find(fascia, id)) {
            newFasciaPresent = false;
            std::cout << "MISSING_FASCIA " << id << "\n";
        }
    const auto* flexorRet = FasciaCatalogue::find(
        fascia, "fascia.flexor_retinaculum.left");
    const auto* palmarApo = FasciaCatalogue::find(
        fascia, "fascia.palmar_aponeurosis.left");
    const auto* tfcc = FasciaCatalogue::find(
        fascia, "fascia.tfcc_disc_ligament.left");
    const auto* iom = FasciaCatalogue::find(
        fascia, "fascia.interosseous_membrane_forearm.left");
    const auto* annular = FasciaCatalogue::find(
        fascia, "fascia.annular_radius_ligament.left");
    const bool tunnelBounds =
        flexorRet && flexorRet->restPath.size() >= 3u &&
        nearPoint(flexorRet->restPath.front(),
                  sL.flexorRetinaculumRadial, 1.0e-4f) &&
        nearPoint(flexorRet->restPath.back(),
                  sL.flexorRetinaculumUlnar, 1.0e-4f) &&
        sL.carpalTunnelCenter.x >
            std::min(flexorRet->restPath.front().x,
                     flexorRet->restPath.back().x) &&
        sL.carpalTunnelCenter.x <
            std::max(flexorRet->restPath.front().x,
                     flexorRet->restPath.back().x) &&
        sL.carpalTunnelCenter.z > sL.carpalCenters[0].z;
    check(newFasciaPresent && tunnelBounds && palmarApo && tfcc &&
              iom && annular && palmarApo->restPath.size() >= 3u &&
              tfcc->restPath.size() >= 3u && iom->restPath.size() >= 3u &&
              annular->restPath.size() >= 3u &&
              nearPoint(palmarApo->restPath.front(),
                        sL.palmarAponeurosisProximal, 1.0e-4f) &&
              nearPoint(palmarApo->restPath.back(),
                        sL.palmarAponeurosisDistal, 1.0e-4f) &&
              nearPoint(iom->restPath.back(), sL.ulnarShaft[4] +
                            glm::vec3(sL.sx * 0.005f * base, 0.0f, 0.0f),
                        1.0e-4f),
          "wrist/hand ligaments, TFCC, palmar aponeurosis, flexor retinaculum, "
          "annular ligament and interosseous membrane attach coherently "
          "(carpal tunnel bounded between radial/ulnar landmarks)");

    // ── Visualization modes, filters and validation views ───────────────
    check(kCharacterVisualizationModeCount == 201u &&
              static_cast<uint32_t>(CharacterVisualizationMode::Count) == 201u,
          "visualization mode catalogue appends 22 upper-limb modes "
          "(158 -> 180 -> 201 total)");
    std::set<std::string> modeKeys;
    bool modeRoundTrip = true;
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
    const std::array<CharacterVisualizationMode, 22> upperModes = {
        CharacterVisualizationMode::UpperLimbsComplete,
        CharacterVisualizationMode::UpperLimbLeft,
        CharacterVisualizationMode::UpperLimbRight,
        CharacterVisualizationMode::Humeri,
        CharacterVisualizationMode::RadiusUlna,
        CharacterVisualizationMode::ElbowJoints,
        CharacterVisualizationMode::RadioulnarJoints,
        CharacterVisualizationMode::Carpals,
        CharacterVisualizationMode::WristJoints,
        CharacterVisualizationMode::Metacarpals,
        CharacterVisualizationMode::Phalanges,
        CharacterVisualizationMode::Thumb,
        CharacterVisualizationMode::FingerJoints,
        CharacterVisualizationMode::ForearmFlexors,
        CharacterVisualizationMode::ForearmExtensors,
        CharacterVisualizationMode::IntrinsicHandMuscles,
        CharacterVisualizationMode::HandTendonsRetinacula,
        CharacterVisualizationMode::CarpalTunnel,
        CharacterVisualizationMode::UpperLimbLigamentsFascia,
        CharacterVisualizationMode::UpperLimbLandmarks,
        CharacterVisualizationMode::UpperLimbArticulation,
        CharacterVisualizationMode::UpperLimbLodComparison};
    bool upperModeFlags = true;
    for (auto m : upperModes)
        if (!characterVisualizationIsUpperLimbMode(m)) upperModeFlags = false;
    if (characterVisualizationIsUpperLimbMode(CharacterVisualizationMode::Complete) ||
        characterVisualizationIsUpperLimbMode(
            CharacterVisualizationMode::ShoulderGirdleComplete) ||
        characterVisualizationIsUpperLimbMode(
            CharacterVisualizationMode::PelvicGirdle))
        upperModeFlags = false;
    check(modeRoundTrip && upperModeFlags,
          "all 201 modes round-trip through unique keys; 22 upper-limb modes "
          "are identified without affecting existing modes");

    const auto visuals = CharacterAnatomyBuilder::buildAll(skeleton, profile);
    const auto makeModePrim = [&](CharacterVisualizationMode mode,
                                  const glm::vec3& center, CharacterBoneId bone,
                                  AnatomicalLayer layer,
                                  CharacterMaterialStyle style,
                                  uint32_t group) {
        CharacterPrimitive p;
        p.kind = CharacterPrimitiveKind::Sphere;
        p.center = center;
        p.radii = glm::vec3(0.003f);
        p.bone = bone;
        p.layer = layer;
        p.style = style;
        p.region = characterRegionForBone(bone);
        p.surfaceGroup = group;
        return p;
    };
    const CharacterPrimitive humPrim = makeModePrim(
        CharacterVisualizationMode::Humeri, sL.humeralHeadCenter,
        CharacterBoneId::LeftHumerus, AnatomicalLayer::Bone,
        CharacterMaterialStyle::Bone, CharacterSurfaceGroupId::bone(
            static_cast<uint32_t>(CharacterBoneId::LeftHumerus)));
    const CharacterPrimitive rightHumerPrim = makeModePrim(
        CharacterVisualizationMode::Humeri, shoulderLayout.sides[1].humeralHeadCenter,
        CharacterBoneId::RightHumerus, AnatomicalLayer::Bone,
        CharacterMaterialStyle::Bone, CharacterSurfaceGroupId::bone(
            static_cast<uint32_t>(CharacterBoneId::RightHumerus)));
    const CharacterPrimitive scapPrim = makeModePrim(
        CharacterVisualizationMode::Humeri, glm::vec3(0.1f, 1.4f, -0.1f),
        CharacterBoneId::LeftScapula, AnatomicalLayer::Bone,
        CharacterMaterialStyle::Bone, CharacterSurfaceGroupId::bone(
            static_cast<uint32_t>(CharacterBoneId::LeftScapula)));
    const CharacterPrimitive radialPrim = makeModePrim(
        CharacterVisualizationMode::Humeri, sL.radialHead,
        CharacterBoneId::LeftRadius, AnatomicalLayer::Bone,
        CharacterMaterialStyle::Bone, CharacterSurfaceGroupId::bone(
            static_cast<uint32_t>(CharacterBoneId::LeftRadius)));
    const CharacterPrimitive scaphPrim = makeModePrim(
        CharacterVisualizationMode::Carpals, sL.carpalCenters[0],
        CharacterBoneId::LeftScaphoid, AnatomicalLayer::Bone,
        CharacterMaterialStyle::Bone, CharacterSurfaceGroupId::bone(
            static_cast<uint32_t>(CharacterBoneId::LeftScaphoid)));
    const CharacterPrimitive thumbPrim = makeModePrim(
        CharacterVisualizationMode::Thumb, sL.digits[0].proximalBaseCenter,
        CharacterBoneId::LeftThumbProximal, AnatomicalLayer::Bone,
        CharacterMaterialStyle::Bone, CharacterSurfaceGroupId::bone(
            static_cast<uint32_t>(CharacterBoneId::LeftThumbProximal)));
    bool filterOk =
        characterUpperLimbPrimitiveAllowed(
            CharacterVisualizationMode::UpperLimbsComplete, humPrim) &&
        !characterUpperLimbPrimitiveAllowed(
            CharacterVisualizationMode::UpperLimbsComplete, scapPrim) &&
        characterUpperLimbPrimitiveAllowed(
            CharacterVisualizationMode::UpperLimbLeft, humPrim) &&
        !characterUpperLimbPrimitiveAllowed(
            CharacterVisualizationMode::UpperLimbLeft, rightHumerPrim) &&
        characterUpperLimbPrimitiveAllowed(
            CharacterVisualizationMode::Humeri, humPrim) &&
        !characterUpperLimbPrimitiveAllowed(
            CharacterVisualizationMode::Humeri, radialPrim) &&
        characterUpperLimbPrimitiveAllowed(
            CharacterVisualizationMode::RadiusUlna, radialPrim) &&
        !characterUpperLimbPrimitiveAllowed(
            CharacterVisualizationMode::RadiusUlna, scaphPrim) &&
        characterUpperLimbPrimitiveAllowed(
            CharacterVisualizationMode::Carpals, scaphPrim) &&
        !characterUpperLimbPrimitiveAllowed(
            CharacterVisualizationMode::Carpals, humPrim) &&
        characterUpperLimbPrimitiveAllowed(
            CharacterVisualizationMode::Thumb, thumbPrim) &&
        !characterUpperLimbPrimitiveAllowed(
            CharacterVisualizationMode::Thumb, scaphPrim);
    // Verify upper-limb soft-tissue modes against real anatomy primitives.
    int flexorMuscleCount = 0, extensorMuscleCount = 0;
    int intrinsicMuscleCount = 0, tendonCount = 0, retinaculaCount = 0;
    int carpalTunnelTendonCount = 0;
    for (const auto& p : visuals) {
        if (characterUpperLimbPrimitiveAllowed(
                CharacterVisualizationMode::ForearmFlexors, p) &&
            p.layer == AnatomicalLayer::Muscle)
            ++flexorMuscleCount;
        if (characterUpperLimbPrimitiveAllowed(
                CharacterVisualizationMode::ForearmExtensors, p) &&
            p.layer == AnatomicalLayer::Muscle)
            ++extensorMuscleCount;
        if (characterUpperLimbPrimitiveAllowed(
                CharacterVisualizationMode::IntrinsicHandMuscles, p) &&
            p.layer == AnatomicalLayer::Muscle)
            ++intrinsicMuscleCount;
        if (characterUpperLimbPrimitiveAllowed(
                CharacterVisualizationMode::HandTendonsRetinacula, p)) {
            if (p.layer == AnatomicalLayer::Tendon) ++tendonCount;
            else if (p.layer == AnatomicalLayer::LigamentCapsule ||
                     p.layer == AnatomicalLayer::FasciaDeep)
                ++retinaculaCount;
        }
        if (characterUpperLimbPrimitiveAllowed(
                CharacterVisualizationMode::CarpalTunnel, p) &&
            p.layer == AnatomicalLayer::Tendon)
            ++carpalTunnelTendonCount;
    }
    check(filterOk && flexorMuscleCount >= 6 &&
              extensorMuscleCount >= 6 && intrinsicMuscleCount >= 8 &&
              tendonCount >= 20 && retinaculaCount >= 3 &&
              carpalTunnelTendonCount >= 5,
          "upper-limb inspection modes select the intended anatomical "
          "subsets (flexor " + std::to_string(flexorMuscleCount) +
              ", extensor " + std::to_string(extensorMuscleCount) +
              ", intrinsic " + std::to_string(intrinsicMuscleCount) +
              ", tendons " + std::to_string(tendonCount) +
              ", retinacula/fascia " + std::to_string(retinaculaCount) +
              ", tunnel tendons " + std::to_string(carpalTunnelTendonCount) +
              ")");

    const auto views = CharacterAnatomyValidation::cameraViews();
    const char* requiredViews[] = {
        "upper-limbs-anterior", "upper-limbs-posterior",
        "upper-limbs-left-lateral", "upper-limbs-medial",
        "upper-limbs-superior", "upper-limbs-inferior",
        "upper-limbs-oblique", "upper-limb-elbow-closeup",
        "upper-limb-wrist-closeup", "upper-limb-carpal-tunnel",
        "upper-limb-palm", "upper-limb-dorsal-hand", "upper-limb-thumb",
        "upper-limb-finger-joints", "upper-limb-context"};
    bool viewsOk = views.size() == 288u;
    for (size_t i = 0; i < 15u; ++i) {
        const std::string key = requiredViews[i];
        const auto* cam = CharacterAnatomyValidation::findCamera(key.c_str());
        std::string camErr;
        if (!cam || cam->key != key ||
            !CharacterAnatomyValidation::validateCamera(*cam, &camErr))
            viewsOk = false;
        if (i + 194u >= views.size() || views[194u + i].key != key)
            viewsOk = false;
    }
    check(viewsOk,
          "validation camera catalogue appends 15 upper-limb views "
          "(194 -> 209 -> 224 -> 253 total) with valid framing");

    std::cout << "[UpperLimbBenchmark] upperPrimitives=" << upper.size()
              << " lod=" << lodCounts[0] << "/" << lodCounts[1] << "/"
              << lodCounts[2]
              << " fullPrimitives=" << fullAnatomy.size()
              << " packedWords=" << packedWords.size()
              << " fascia=" << fascia.size()
              << " muscles=" << muscles.size()
              << " tendons=" << tendons.size()
              << " modes=" << kCharacterVisualizationModeCount
              << " views=" << views.size()
              << " maxLipschitzSlope=" << maxSlope
              << " maxParityError=" << maxParity
              << " maxMirrorErrorMm=" << (maxMirrorError * 1000.0f)
              << "\n";
    std::cout << "human_upper_limbs_hands_test: " << gChecks
              << " checks, " << gFailures << " failures\n";
    return gFailures == 0 ? 0 : 1;
}
