// Task 04 complete anatomical shoulder girdle CPU contract and benchmark.
// Covers bilateral S-curved clavicles, 3D scapulae with fossae/spine, acromion,
// coracoid, concave glenoid and unchanged humeral-head relationship, SC/AC/GH
// joints and cartilages, scapulothoracic gliding, shoulder ligaments, muscle
// integration, articulation helper, LOD/budgets, numerical/CPU-GPU parity,
// visualization filters and profile/serialization behaviour.
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <iostream>
#include <map>
#include <set>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/quaternion.hpp>

#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/CharacterShoulderGirdleArticulation.hpp"
#include "src/core/character/CharacterShoulderGirdleLandmarks.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/character/CharacterVisualizationMode.hpp"
#include "src/core/character/FasciaCatalogue.hpp"
#include "src/core/character/MuscleCatalogue.hpp"
#include "src/core/character/ShoulderGirdleMotion.hpp"
#include "src/core/character/SkeletalProfilePreset.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "src/geometry/character/CharacterAnatomyBuilder.hpp"
#include "src/geometry/character/CharacterShoulderGirdleGeometry.hpp"
#include "src/geometry/character/CharacterShoulderInspectionFilter.hpp"
#include "src/geometry/character/CharacterSdfModel.hpp"
#include "src/geometry/character/CharacterSkeletalGeometry.hpp"
#include "src/geometry/character/CharacterSurfaceGroup.hpp"

static int gChecks = 0;
static int gFailures = 0;
static void check(bool ok, const std::string& what) {
    ++gChecks;
    if (!ok) {
        ++gFailures;
        if (gFailures <= 180) std::cout << "FAIL: " << what << "\n";
    }
}
static bool finiteVec3(const glm::vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}
static bool finitePrimitive(const CharacterPrimitive& p) {
    if (!finiteVec3(p.center) || !std::isfinite(p.radii.x) ||
        p.radii.x <= 0.0f || !std::isfinite(p.radii.y) || p.radii.y <= 0.0f ||
        !std::isfinite(p.radii.z) || p.radii.z <= 0.0f ||
        !std::isfinite(p.blendRadius) || !std::isfinite(p.bevel) ||
        !std::isfinite(p.rotation.w) || !std::isfinite(p.rotation.x) ||
        !std::isfinite(p.rotation.y) || !std::isfinite(p.rotation.z))
        return false;
    if (std::abs(glm::length(p.rotation) - 1.0f) > 1.0e-3f) return false;
    for (const CharacterSweepSample& s : p.sweep) {
        if (!finiteVec3(s.position) || !finiteVec3(s.normal) ||
            !std::isfinite(s.radii.x) || s.radii.x <= 0.0f ||
            !std::isfinite(s.radii.y) || s.radii.y <= 0.0f)
            return false;
    }
    return true;
}
struct Bounds {
    bool any = false;
    glm::vec3 mn{1e9f}, mx{-1e9f};
    void add(const glm::vec3& p) {
        any = true;
        mn = glm::min(mn, p);
        mx = glm::max(mx, p);
    }
    glm::vec3 center() const { return any ? 0.5f * (mn + mx) : glm::vec3(0); }
    glm::vec3 size() const { return any ? mx - mn : glm::vec3(0); }
};
static Bounds primitiveBounds(const CharacterPrimitive& p) {
    Bounds b;
    if (p.kind == CharacterPrimitiveKind::SweptTube && !p.sweep.empty()) {
        for (const auto& s : p.sweep) {
            const glm::vec3 w = p.center + p.rotation * s.position;
            const float e = std::max(s.radii.x, s.radii.y);
            b.add(w - glm::vec3(e));
            b.add(w + glm::vec3(e));
        }
    } else if (p.kind == CharacterPrimitiveKind::TaperedCapsule) {
        const glm::vec3 axis = p.rotation * glm::vec3(0, 1, 0);
        const float r = std::max(p.radii.x, p.radii.y);
        const glm::vec3 h = glm::abs(axis) * p.radii.z + glm::vec3(r);
        b.add(p.center - h);
        b.add(p.center + h);
    } else {
        const glm::vec3 h = glm::abs(p.rotation * p.radii);
        b.add(p.center - h);
        b.add(p.center + h);
    }
    return b;
}
static Bounds boundsOf(const std::vector<CharacterPrimitive>& prims,
                       const std::function<bool(const CharacterPrimitive&)>& fn) {
    Bounds b;
    for (const auto& p : prims) {
        if (!fn(p)) continue;
        const Bounds pb = primitiveBounds(p);
        if (pb.any) { b.add(pb.mn); b.add(pb.mx); }
    }
    return b;
}
static int countWhere(const std::vector<CharacterPrimitive>& prims,
                      const std::function<bool(const CharacterPrimitive&)>& fn) {
    int n = 0;
    for (const auto& p : prims) if (fn(p)) ++n;
    return n;
}
static std::vector<CharacterPrimitive> filterShoulder(
    const std::vector<CharacterPrimitive>& all) {
    std::vector<CharacterPrimitive> out;
    for (const auto& p : all)
        if (p.layer == AnatomicalLayer::Bone &&
            characterBoneIsShoulderGirdleBone(p.bone) &&
            (CharacterShoulderGirdleGeometry::isShoulderGirdlePrimitive(p) ||
             CharacterShoulderGirdleGeometry::isJointSoftTissuePart(p) ||
             CharacterShoulderGirdleGeometry::isGlenoidPart(p)))
            out.push_back(p);
    return out;
}
static std::vector<CharacterPrimitive> filterBoneStyle(
    const std::vector<CharacterPrimitive>& all,
    const std::function<bool(const CharacterPrimitive&)>& fn) {
    std::vector<CharacterPrimitive> out;
    for (const auto& p : all)
        if (p.style == CharacterMaterialStyle::Bone && fn(p)) out.push_back(p);
    return out;
}
static std::vector<CharacterPrimitive> filterBoneLayerAllStyles(
    const std::vector<CharacterPrimitive>& all,
    const std::function<bool(const CharacterPrimitive&)>& fn) {
    std::vector<CharacterPrimitive> out;
    for (const auto& p : all)
        if (p.layer == AnatomicalLayer::Bone && fn(p)) out.push_back(p);
    return out;
}
static std::vector<CharacterPrimitive> onBoneStyle(
    const std::vector<CharacterPrimitive>& all, CharacterBoneId bone,
    CharacterMaterialStyle style = CharacterMaterialStyle::Bone) {
    std::vector<CharacterPrimitive> out;
    for (const auto& p : all)
        if (p.bone == bone && p.layer == AnatomicalLayer::Bone &&
            p.style == style)
            out.push_back(p);
    return out;
}
static CharacterSdfModel modelOf(const std::vector<CharacterPrimitive>& v,
                                 const CharacterAnatomyProfile& profile) {
    CharacterSdfModel m;
    m.build(v, profile.morphology.effectiveSurfaceBlendScale());
    return m;
}
static bool samePrimitives(const std::vector<CharacterPrimitive>& a,
                           const std::vector<CharacterPrimitive>& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        const auto& x = a[i];
        const auto& y = b[i];
        if (x.kind != y.kind || x.bone != y.bone || x.style != y.style ||
            x.layer != y.layer || x.subtractive != y.subtractive ||
            x.surfaceSubId != y.surfaceSubId ||
            glm::length(x.center - y.center) > 1.0e-6f ||
            glm::length(x.radii - y.radii) > 1.0e-6f ||
            std::abs(x.rotation.w - y.rotation.w) > 1.0e-5f ||
            std::abs(x.rotation.x - y.rotation.x) > 1.0e-5f ||
            std::abs(x.rotation.y - y.rotation.y) > 1.0e-5f ||
            std::abs(x.rotation.z - y.rotation.z) > 1.0e-5f ||
            x.sweep.size() != y.sweep.size())
            return false;
        for (size_t k = 0; k < x.sweep.size(); ++k) {
            if (glm::length(x.sweep[k].position - y.sweep[k].position) >
                    1.0e-6f ||
                glm::length(x.sweep[k].radii - y.sweep[k].radii) > 1.0e-6f)
                return false;
        }
    }
    return true;
}
static glm::vec3 boneRest(const std::array<glm::mat4, kCharacterBoneCount>& rw,
                          CharacterBoneId b) {
    return glm::vec3(rw[static_cast<size_t>(b)][3]);
}
int main() {
    using Clock = std::chrono::steady_clock;
    const auto ms = [](Clock::time_point t0) {
        return std::chrono::duration<double, std::milli>(
                   Clock::now() - t0).count();
    };
    CharacterAnatomyProfile profile = CharacterAnatomyProfile::defaultHuman();
    profile.microMotionEnabled = false;
    CharacterSkeleton skeleton(profile.skeletal, profile.proportions.height);
    const auto restWorld = skeleton.restWorld();
    const auto layout = CharacterShoulderGirdleLandmarks::build(skeleton, profile);
    const auto tGeo0 = Clock::now();
    const auto allPrims = CharacterSkeletalGeometry::build(skeleton, profile);
    const double geoMs = ms(tGeo0);
    const auto shoulder = filterShoulder(allPrims);
    const auto modelShoulder = modelOf(shoulder, profile);
    const auto modelClavAll = modelOf(
        filterBoneStyle(allPrims, [](const CharacterPrimitive& p) {
            return characterBoneIsClavicle(p.bone); }), profile);
    const auto modelScap = modelOf(
        filterBoneStyle(allPrims, [](const CharacterPrimitive& p) {
            return characterBoneIsScapula(p.bone); }), profile);
    const auto modelThorax = modelOf(
        filterBoneStyle(allPrims, [](const CharacterPrimitive& p) {
            return p.bone == CharacterBoneId::Sternum ||
                   (p.bone >= CharacterBoneId::LeftRib1 &&
                    p.bone <= CharacterBoneId::RightRib12); }), profile);
    std::vector<CharacterPrimitive> humerusPrims;
    for (const auto& p : allPrims)
        if (p.layer == AnatomicalLayer::Bone &&
            (p.bone == CharacterBoneId::LeftHumerus ||
             p.bone == CharacterBoneId::RightHumerus))
            humerusPrims.push_back(p);
    const auto modelHumerus = modelOf(humerusPrims, profile);
    const auto modelBodyBone = modelOf(
        filterBoneStyle(allPrims, [](const CharacterPrimitive&) { return true; }),
        profile);
    const uint64_t boneMask = anatomicalLayerBit(AnatomicalLayer::Bone);

    // ── Inventory / landmark API ───────────────────────────────────────
    const std::array<CharacterBoneId, 7> pelvicLike = {
        CharacterBoneId::LeftClavicle, CharacterBoneId::RightClavicle,
        CharacterBoneId::LeftScapula, CharacterBoneId::RightScapula,
        CharacterBoneId::Pelvis, CharacterBoneId::LeftHumerus,
        CharacterBoneId::RightHumerus};
    (void)pelvicLike;
    bool boneRules = characterBoneIsClavicle(CharacterBoneId::LeftClavicle) &&
        characterBoneIsClavicle(CharacterBoneId::RightClavicle) &&
        characterBoneIsScapula(CharacterBoneId::LeftScapula) &&
        characterBoneIsScapula(CharacterBoneId::RightScapula) &&
        characterBoneIsShoulderGirdleBone(CharacterBoneId::LeftScapula) &&
        !characterBoneIsShoulderGirdleBone(CharacterBoneId::LeftHumerus) &&
        !characterBoneIsShoulderGirdleBone(CharacterBoneId::Sternum) &&
        characterShoulderBoneSide(CharacterBoneId::LeftClavicle) == 1 &&
        characterShoulderBoneSide(CharacterBoneId::RightScapula) == -1 &&
        characterShoulderBoneSide(CharacterBoneId::Sternum) == 0;
    check(boneRules, "bilateral clavicle/scapula predicates and side helpers");

    std::set<uint32_t> boneIds;
    bool finiteAll = true;
    for (const auto& p : shoulder) {
        if (!finitePrimitive(p)) finiteAll = false;
        boneIds.insert(static_cast<uint32_t>(p.bone));
    }
    check(finiteAll && shoulder.size() >= 80 &&
              boneIds.count(static_cast<uint32_t>(CharacterBoneId::LeftClavicle)) &&
              boneIds.count(static_cast<uint32_t>(CharacterBoneId::LeftScapula)),
          "finite shoulder primitives cover bilateral clavicle and scapula "
          "IDs (" + std::to_string(shoulder.size()) + " primitives)");

    bool landmarksFinite = true;
    for (const auto& s : layout.sides) {
        const glm::vec3* pts[] = {
            &s.sternalEnd, &s.sternalFacet, &s.acromialEnd, &s.acromialFacet,
            &s.clavicleMidShaft, &s.conoidTubercle, &s.trapezoidLineMid,
            &s.subclavianGrooveCenter, &s.costoclavicularImpression,
            &s.scJointCenter, &s.acJointCenter, &s.superiorAngle,
            &s.inferiorAngle, &s.scapularBodyCenter, &s.subscapularFossaCenter,
            &s.supraspinousFossaCenter, &s.infraspinousFossaCenter,
            &s.spineMid, &s.acromionCenter, &s.acromionTip, &s.coracoidBase,
            &s.coracoidTip, &s.glenoidCenter, &s.glenoidOuterCenter,
            &s.glenoidNeck, &s.humeralHeadCenter, &s.ghJointCenter,
            &s.glenoidNormal, &s.scapulothoracicContactPoint};
        for (const glm::vec3* p : pts)
            if (!finiteVec3(*p)) landmarksFinite = false;
        if (s.clavicleArcLength < 0.12f) landmarksFinite = false;
    }
    check(landmarksFinite, "shoulder landmark layout is finite with valid lengths");

    const auto& L = layout.sides[0];
    const auto& R = layout.sides[1];
    auto mirrored = [](const glm::vec3& p) { return glm::vec3(-p.x, p.y, p.z); };
    const bool mirrorOk =
        glm::length(mirrored(L.sternalEnd) - R.sternalEnd) < 1e-4f &&
        glm::length(mirrored(L.acromialEnd) - R.acromialEnd) < 1e-4f &&
        glm::length(mirrored(L.acromionCenter) - R.acromionCenter) < 1e-4f &&
        glm::length(mirrored(L.acromionTip) - R.acromionTip) < 1e-4f &&
        glm::length(mirrored(L.coracoidTip) - R.coracoidTip) < 1e-4f &&
        glm::length(mirrored(L.glenoidCenter) - R.glenoidCenter) < 1e-4f &&
        glm::length(mirrored(L.inferiorAngle) - R.inferiorAngle) < 1e-4f;
    check(mirrorOk, "left/right shoulder landmarks mirror within 0.1 mm");

    std::set<std::string> keys;
    bool keysOk = true;
    for (const auto& k : CharacterShoulderGirdleLandmarks::landmarkKeys()) {
        glm::vec3 p(0.0f);
        if (!CharacterShoulderGirdleLandmarks::landmarkPoint(layout, k.c_str(), p) ||
            !finiteVec3(p) || !keys.insert(k).second)
            keysOk = false;
    }
    glm::vec3 unknown(0.0f);
    keysOk &= !CharacterShoulderGirdleLandmarks::landmarkPoint(
                  layout, "bogus", unknown) &&
        keys.size() == CharacterShoulderGirdleLandmarks::landmarkKeys().size();
    check(keysOk,
          "stable shoulder landmark query API resolves every key uniquely "
          "and rejects unknown keys");

    // Clavicle S-shape, widths, curvature, medial/lateral orientation.
    {
        const glm::vec3 chord = L.acromialEnd - L.sternalEnd;
        const glm::vec3 chordN = glm::normalize(chord);
        float maxPos = 0.0f, minNeg = 0.0f;
        for (const glm::vec3& p : L.clavicleShaft) {
            const glm::vec3 rel = p - L.sternalEnd;
            const float side = glm::dot(rel - chordN * glm::dot(rel, chordN),
                                        glm::vec3(0.0f, 0.0f, 1.0f));
            maxPos = std::max(maxPos, side);
            minNeg = std::min(minNeg, side);
        }
        const bool clavOk =
            L.clavicleArcLength > 0.14f && L.clavicleArcLength < 0.21f &&
            L.clavicleSagitta > 0.006f && maxPos > 0.008f &&
            minNeg < -0.003f &&
            L.acromialEnd.x > L.sternalEnd.x + 0.08f &&
            L.sternalEnd.y < L.acromialEnd.y &&
            L.clavicleWidth[0] > L.clavicleWidth[3] * 1.15f &&
            L.clavicleThickness[0] > L.clavicleThickness[6] * 1.4f &&
            L.conoidTubercle.z < L.clavicleMidShaft.z &&
            L.trapezoidLineMid.z < L.clavicleMidShaft.z &&
            L.superiorSurfaceMid.y > L.clavicleMidShaft.y &&
            L.inferiorSurfaceMid.y < L.clavicleMidShaft.y &&
            L.subclavianGrooveCenter.y < L.clavicleMidShaft.y &&
            L.costoclavicularImpression.y < L.clavicleMidShaft.y &&
            glm::length(L.firstRibShaftContact - L.costoclavicularImpression) <
                0.09f && L.firstRibShaftContact.y < L.sternalEnd.y;
        check(clavOk, "clavicle has S-shaped medial-anterior/lateral-posterior "
                      "curvature, enlarged sternal end, flattened acromial end "
                      "and posterolateral conoid/trapezoid landmarks");
    }

    // Scapula 3D shape, borders, spine, fossae, acromion, coracoid, glenoid.
    for (int si = 0; si < 2; ++si) {
        const auto& s = layout.sides[static_cast<size_t>(si)];
        const bool left = s.left;
        const auto clavModel = left ? modelOf(onBoneStyle(allPrims,
            CharacterBoneId::LeftClavicle), profile) : modelOf(onBoneStyle(allPrims,
            CharacterBoneId::RightClavicle), profile);
        const auto scapModel = left ? modelOf(onBoneStyle(allPrims,
            CharacterBoneId::LeftScapula), profile) : modelOf(onBoneStyle(allPrims,
            CharacterBoneId::RightScapula), profile);
        const auto humModel = left ? modelOf(onBoneStyle(allPrims,
            CharacterBoneId::LeftHumerus), profile) : modelOf(onBoneStyle(allPrims,
            CharacterBoneId::RightHumerus), profile);
        const auto clavAll = left ? modelOf(filterBoneLayerAllStyles(allPrims,
            [](const CharacterPrimitive& p) {
                return p.bone == CharacterBoneId::LeftClavicle; }), profile)
            : modelOf(filterBoneLayerAllStyles(allPrims, [](const CharacterPrimitive& p) {
                return p.bone == CharacterBoneId::RightClavicle; }), profile);
        const auto scapAll = left ? modelOf(filterBoneLayerAllStyles(allPrims,
            [](const CharacterPrimitive& p) {
                return p.bone == CharacterBoneId::LeftScapula; }), profile)
            : modelOf(filterBoneLayerAllStyles(allPrims, [](const CharacterPrimitive& p) {
                return p.bone == CharacterBoneId::RightScapula; }), profile);

        const bool clavSdfOk =
            clavModel.evaluate(s.sternalEnd, boneMask) < -0.002f &&
            clavModel.evaluate(s.clavicleMidShaft, boneMask) < -0.001f &&
            clavModel.evaluate(s.acromialEnd, boneMask) < -0.001f &&
            clavModel.evaluate(s.conoidTubercle, boneMask) < 0.0f &&
            clavModel.evaluate(s.trapezoidLineMid, boneMask) < 0.0f &&
            scapAll.evaluate(s.sternalEnd, boneMask) > 0.004f; // no cross-bone bridge
        check(clavSdfOk, std::string(left ? "left" : "right") +
              " clavicle shaft/extremities/conoid/trapezoid evaluate on bone");

        const int cutsPerBone = countWhere(allPrims,
            [&](const CharacterPrimitive& p) {
                return p.subtractive && p.bone == s.clavicle; });
        const bool grooveOk =
            countWhere(allPrims, [&](const CharacterPrimitive& p) {
                return p.bone == s.clavicle &&
                       p.surfaceSubId == static_cast<uint32_t>(
                           ShoulderPart::ClavicleGrooveCut) && p.subtractive;
            }) == 1 &&
            countWhere(allPrims, [&](const CharacterPrimitive& p) {
                return p.bone == s.clavicle &&
                       p.surfaceSubId == static_cast<uint32_t>(
                           ShoulderPart::ClavicleCostoclavicularCut) && p.subtractive;
            }) == 1 && cutsPerBone <= 8;
        check(grooveOk, std::string(left ? "left" : "right") +
              " clavicle subclavian groove and costoclavicular impression use "
              "localized subtractive depressions within the 8-cut budget");

        const bool bodyOk =
            scapModel.evaluate(s.scapularBodyCenter, boneMask) < -0.0005f &&
            scapModel.evaluate(s.medialBorderMid, boneMask) < 0.005f &&
            scapModel.evaluate(s.lateralBorderMid, boneMask) < 0.005f &&
            scapModel.evaluate(s.inferiorAngle, boneMask) < 0.004f &&
            scapModel.evaluate(s.superiorAngle, boneMask) < 0.004f &&
            scapModel.evaluate(s.spineMid, boneMask) < 0.0f &&
            scapModel.evaluate(s.acromionCenter, boneMask) < 0.0f &&
            scapModel.evaluate(s.coracoidTip, boneMask) < 0.0f &&
            scapModel.evaluate(s.subscapularFossaCenter, boneMask) > 0.0008f &&
            scapModel.evaluate(s.infraspinousFossaCenter, boneMask) > 0.0008f &&
            scapModel.evaluate(s.supraspinousFossaCenter, boneMask) > 0.0008f &&
            s.supraspinousFossaCenter.y > s.spineMid.y &&
            s.spineMid.y > s.infraspinousFossaCenter.y &&
            s.spineMid.z < s.posteriorSurfaceCenter.z &&
            s.spineMid.z < s.supraspinousFossaCenter.z &&
            s.spineMid.z < s.infraspinousFossaCenter.z;
        check(bodyOk, std::string(left ? "left" : "right") +
              " scapula has 3D body/borders/angles, spine posterior to both "
              "fossae and shallow anterior/posterior fossa depressions");

        const bool fossaParts =
            countWhere(allPrims, [&](const CharacterPrimitive& p) {
                return p.bone == s.scapula && p.subtractive &&
                       p.surfaceSubId == static_cast<uint32_t>(
                           ShoulderPart::SubscapularFossaCut); }) == 1 &&
            countWhere(allPrims, [&](const CharacterPrimitive& p) {
                return p.bone == s.scapula && p.subtractive &&
                       p.surfaceSubId == static_cast<uint32_t>(
                           ShoulderPart::InfraspinousFossaCut); }) == 1 &&
            countWhere(allPrims, [&](const CharacterPrimitive& p) {
                return p.bone == s.scapula && p.subtractive &&
                       p.surfaceSubId == static_cast<uint32_t>(
                           ShoulderPart::SupraspinousFossaCut); }) == 1 &&
            countWhere(allPrims, [&](const CharacterPrimitive& p) {
                return p.bone == s.scapula && p.subtractive &&
                       p.surfaceSubId == static_cast<uint32_t>(
                           ShoulderPart::SuprascapularNotchCut); }) == 1 &&
            countWhere(allPrims, [&](const CharacterPrimitive& p) {
                return p.subtractive && p.bone == s.scapula; }) <= 8;
        check(fossaParts, std::string(left ? "left" : "right") +
              " scapula fossa and suprascapular notch cuts exist within the "
              "8-cut GPU budget");

        const bool notchesOpen =
            scapModel.evaluate(s.suprascapularNotch, boneMask) > 0.0005f &&
            scapModel.evaluate(s.spinoglenoidNotch, boneMask) > 0.0005f &&
            scapModel.evaluate(s.superiorBorderMid, boneMask) < 0.004f &&
            scapModel.evaluate(s.superiorBorderLateral, boneMask) < 0.004f;
        check(notchesOpen, std::string(left ? "left" : "right") +
              " suprascapular and spinoglenoid notches are open while the "
              "surrounding superior border remains intact");

        const bool distinctProcesses =
            glm::length(s.acromionCenter - s.coracoidTip) > 0.035f &&
            scapModel.evaluate(glm::mix(s.acromionTip, s.coracoidTip, 0.5f),
                               boneMask) > 0.001f &&
            CharacterShoulderGirdleGeometry::isAcromionPart(
                *std::find_if(shoulder.begin(), shoulder.end(),
                    [&](const CharacterPrimitive& p) {
                        return p.bone == s.scapula &&
                               p.surfaceSubId == static_cast<uint32_t>(
                                   ShoulderPart::Acromion); })) &&
            countWhere(shoulder, [&](const CharacterPrimitive& p) {
                return p.bone == s.scapula &&
                       static_cast<ShoulderPart>(p.surfaceSubId) ==
                           ShoulderPart::Coracoid; }) == 1 &&
            countWhere(shoulder, [&](const CharacterPrimitive& p) {
                return p.bone == s.scapula &&
                       CharacterShoulderGirdleGeometry::isCoracoidPart(p); }) >= 3;
        check(distinctProcesses, std::string(left ? "left" : "right") +
              " acromion and coracoid are distinct 3D processes with open space "
              "between them");

        const Bounds scapBounds = boundsOf(shoulder,
            [&](const CharacterPrimitive& p) {
                return p.bone == s.scapula &&
                       p.style == CharacterMaterialStyle::Bone &&
                       !p.subtractive &&
                       CharacterShoulderGirdleGeometry::isScapulaPrimitive(p);
            });
        const auto bodyIt = std::find_if(shoulder.begin(), shoulder.end(),
            [&](const CharacterPrimitive& p) {
                return p.bone == s.scapula &&
                       p.kind == CharacterPrimitiveKind::SweptTube &&
                       p.surfaceSubId == static_cast<uint32_t>(
                           ShoulderPart::ScapularBody);
            });
        float bodyWidth = 0.0f, bodyThickness = 0.0f;
        if (bodyIt != shoulder.end()) {
            for (const auto& sample : bodyIt->sweep) {
                bodyWidth = std::max(bodyWidth, sample.radii.x);
                bodyThickness = std::max(bodyThickness, sample.radii.y);
            }
        }
        const bool shapeOk =
            scapBounds.size().x > 0.09f && scapBounds.size().y > 0.14f &&
            scapBounds.size().z > 0.05f &&
            bodyIt != shoulder.end() && bodyWidth > 0.03f &&
            bodyThickness > 0.003f && bodyThickness < bodyWidth * 0.5f &&
            scapModel.evaluate(s.scapularBodyCenter, boneMask) < -0.0005f &&
            scapModel.evaluate(s.scapularBodyCenter +
                               glm::vec3(0.0f, 0.0f, 0.025f), boneMask) > 0.005f &&
            scapModel.evaluate(s.scapularBodyCenter -
                               glm::vec3(0.0f, 0.0f, 0.025f), boneMask) > 0.005f;
        check(shapeOk, std::string(left ? "left" : "right") +
              " scapula is a genuinely three-dimensional swept body, not a "
              "flat plate");

        // ── Glenoid/humeral relationship ────────────────────────────────
        const glm::vec3 shRest = boneRest(restWorld, left ?
            CharacterBoneId::LeftShoulder : CharacterBoneId::RightShoulder);
        const float sx = s.sx;
        const glm::vec3 expectedHead = shRest +
            glm::vec3(-sx * 0.004f, -0.008f, 0.0f);
        const bool headUnchanged =
            glm::length(s.humeralHeadCenter - expectedHead) < 1.0e-6f &&
            glm::length(s.glenoidSocketCenter - s.humeralHeadCenter) < 1.0e-6f;
        check(headUnchanged, std::string(left ? "left" : "right") +
              " glenoid socket is centred on the unchanged humeral-head centre");

        const float headR = s.humeralHeadRadius;
        const glm::vec3 n = s.glenoidNormal;
        const glm::vec3 hc = s.humeralHeadCenter;
        const float cavityAtSocket =
            scapModel.evaluate(hc, boneMask);
        const float surfaceAtFossa =
            scapModel.evaluate(s.glenoidCenter, boneMask);
        const float deepBone =
            scapModel.evaluate(hc - n * (headR + s.ghJointGap + 0.006f),
                               boneMask);
        const float boneGap =
            scapModel.evaluate(s.ghJointCenter, boneMask);
        const float humGap =
            humModel.evaluate(s.ghJointCenter, boneMask);
        const float humCentre =
            humModel.evaluate(hc, boneMask);
        const bool glenoidOk =
            std::abs(surfaceAtFossa) < 0.002f &&
            cavityAtSocket > 0.005f && boneGap > 0.0008f &&
            humGap > 0.0008f && humCentre < -0.015f &&
            deepBone < -0.003f &&
            s.ghJointGap > 0.0015f && s.ghJointGap < 0.006f &&
            boneGap > s.ghJointGap * 0.35f &&
            humGap > s.ghJointGap * 0.35f &&
            glm::dot(n, glm::normalize(s.glenoidCenter - hc)) < -0.97f &&
            glm::length(s.glenoidCenter - hc) > headR + 0.001f &&
            glm::dot(s.glenoidSuperiorRim - s.glenoidCenter, s.glenoidUp) > 0.01f &&
            glm::dot(s.glenoidInferiorRim - s.glenoidCenter, s.glenoidUp) < -0.01f &&
            glm::dot(s.glenoidAnteriorRim - s.glenoidCenter, s.glenoidSide) > 0.008f &&
            glm::dot(s.glenoidPosteriorRim - s.glenoidCenter, s.glenoidSide) < -0.008f &&
            scapModel.evaluate(s.glenoidSuperiorRim, boneMask) < 0.004f &&
            scapModel.evaluate(s.glenoidInferiorRim, boneMask) < 0.004f &&
            scapModel.evaluate(s.glenoidAnteriorRim, boneMask) < 0.004f &&
            scapModel.evaluate(s.glenoidPosteriorRim, boneMask) < 0.004f &&
            scapModel.evaluate(s.supraglenoidTubercle, boneMask) < 0.003f &&
            scapModel.evaluate(s.infraglenoidTubercle, boneMask) < 0.003f;
        check(glenoidOk, std::string(left ? "left" : "right") +
              " glenoid is a concave socket opening toward the unchanged "
              "humeral head with joint space, rim, cavity depth and tubercles");

        const bool glenoidParts =
            countWhere(allPrims, [&](const CharacterPrimitive& p) {
                return p.bone == s.scapula && p.subtractive &&
                       p.surfaceSubId == static_cast<uint32_t>(
                           ShoulderPart::GlenoidCut); }) == 1 &&
            countWhere(allPrims, [&](const CharacterPrimitive& p) {
                return p.bone == s.scapula &&
                       CharacterShoulderGirdleGeometry::isGlenoidPart(p); }) >= 12 &&
            countWhere(allPrims, [&](const CharacterPrimitive& p) {
                return p.bone == s.scapula &&
                       p.style == CharacterMaterialStyle::Cartilage &&
                       p.surfaceSubId == static_cast<uint32_t>(
                           ShoulderPart::GlenoidLabrum); }) >= 4;
        check(glenoidParts, std::string(left ? "left" : "right") +
              " glenoid cavity cut, rim/tubercles, cartilage and distinct "
              "labrum primitives are present");

        // ── SC / AC joints ─────────────────────────────────────────────
        const float manubriumGap =
            modelThorax.evaluate(s.scJointCenter, boneMask);
        const float clavScGap =
            clavModel.evaluate(s.scJointCenter, boneMask);
        const float scCartilage =
            clavAll.evaluate(s.scDiscCenter, boneMask);
        const bool scOk =
            manubriumGap > 0.0003f && clavScGap > 0.0003f &&
            scCartilage < -0.002f &&
            manubriumGap < 0.02f && clavScGap < 0.02f &&
            glm::length(s.scJointCenter - s.scManubriumFacet) < 0.015f &&
            countWhere(allPrims, [&](const CharacterPrimitive& p) {
                return p.bone == s.clavicle &&
                       p.surfaceSubId == static_cast<uint32_t>(
                           ShoulderPart::SternoclavicularDisc); }) == 1;
        check(scOk, std::string(left ? "left" : "right") +
              " sternoclavicular joint separates manubrium and clavicle with "
              "fibrocartilage disc/cartilage contact");

        const float acScapGap =
            scapModel.evaluate(s.acJointCenter, boneMask);
        const float acClavGap =
            clavModel.evaluate(s.acJointCenter, boneMask);
        const float acCartilage =
            clavAll.evaluate(s.acDiscCenter, boneMask);
        const bool acOk =
            acScapGap > 0.0003f && acClavGap > 0.0003f &&
            acCartilage < -0.001f &&
            acScapGap < 0.015f && acClavGap < 0.015f &&
            glm::length(s.acromionFacet - s.acromialFacet) < 0.018f &&
            countWhere(allPrims, [&](const CharacterPrimitive& p) {
                return p.bone == s.scapula &&
                       p.surfaceSubId == static_cast<uint32_t>(
                           ShoulderPart::AcromioclavicularCartilage); }) >= 1;
        check(acOk, std::string(left ? "left" : "right") +
              " acromioclavicular joint separates acromion and clavicle with "
              "cartilage/disc contact");

        // ── Scapulothoracic gliding relationship ───────────────────────
        const float thoraxAtScap =
            modelThorax.evaluate(s.scapulothoracicContactPoint, boneMask);
        const float scapAtThorax =
            scapModel.evaluate(s.scapulothoracicThoracicPoint, boneMask);
        const float gapAtAnterior =
            modelThorax.evaluate(s.anteriorSurfaceCenter, boneMask);
        const bool scapThorOk =
            s.scapulothoracicGap > 0.02f &&
            thoraxAtScap > 0.01f && scapAtThorax > 0.01f &&
            gapAtAnterior > 0.01f &&
            modelScap.evaluate(s.scapularBodyCenter, boneMask) < -0.0005f &&
            std::abs(layout.manubriumTop - 1.39418f) < 0.02f &&
            layout.manubriumHalfW > 0.015f && layout.manubriumHalfW < 0.04f;
        check(scapThorOk, std::string(left ? "left" : "right") +
              " scapula glides posterior to the thoracic wall with open "
              "clearance and no artificial scapulothoracic connection");
    }

    auto dummy = glm::vec3(0.0f);
    (void)dummy;

    // ── Ligaments / connective tissue ───────────────────────────────────
    const auto fascia = FasciaCatalogue::createDefaultHuman();
    std::string error;
    check(FasciaCatalogue::validate(fascia, &error) && fascia.size() == 451u,
          "fascia/ligament catalogue validates with 451 structures");
    const char* shoulderLigIds[] = {
        "fascia.sternoclavicular_anterior_ligament.left",
        "fascia.sternoclavicular_posterior_ligament.left",
        "fascia.interclavicular_ligament.left",
        "fascia.costoclavicular_ligament.left",
        "fascia.acromioclavicular_ligament.left",
        "fascia.acromioclavicular_inferior_ligament.left",
        "fascia.coracoclavicular_conoid.left",
        "fascia.coracoclavicular_trapezoid.left",
        "fascia.coracoacromial_ligament.left",
        "fascia.coracohumeral_ligament.left",
        "fascia.glenohumeral_superior_ligament.left",
        "fascia.glenohumeral_middle_ligament.left",
        "fascia.glenohumeral_inferior_ligament.left",
        "fascia.shoulder_capsule.left",
        "fascia.superior_transverse_scapular_ligament.left"};
    bool ligPresent = true;
    for (const char* id : shoulderLigIds)
        if (!FasciaCatalogue::find(fascia, id)) ligPresent = false;
    check(ligPresent && FasciaCatalogue::find(fascia,
              "fascia.coracoclavicular_conoid.right") &&
          FasciaCatalogue::find(fascia, "fascia.shoulder_capsule.right") &&
          FasciaCatalogue::find(fascia,
              "fascia.superior_transverse_scapular_ligament.right"),
          "bilateral shoulder ligaments and distinct conoid/trapezoid/AC/GH "
          "complexes exist with stable catalogue IDs");

    bool ligAttached = true;
    float worstLig = -1.0e9f;
    bool ligMirrored = true;
    bool ligJointClear = true;
    bool ccDistinct = true;
    for (const auto& f : fascia) {
        const bool shoulderLig =
            f.id.find("shoulder_capsule") != std::string::npos ||
            f.id.find("acromioclavicular") != std::string::npos ||
            f.id.find("coracoclavicular") != std::string::npos ||
            f.id.find("coracoacromial") != std::string::npos ||
            f.id.find("coracohumeral") != std::string::npos ||
            f.id.find("glenohumeral") != std::string::npos ||
            f.id.find("sternoclavicular") != std::string::npos ||
            f.id.find("costoclavicular") != std::string::npos ||
            f.id.find("interclavicular") != std::string::npos ||
            f.id.find("superior_transverse_scapular") != std::string::npos;
        if (!shoulderLig || f.layer != AnatomicalLayer::LigamentCapsule) continue;
        const glm::vec3 a = glm::vec3(
            restWorld[static_cast<size_t>(f.boneA)] * glm::vec4(f.pointALocal, 1.f));
        const glm::vec3 b = glm::vec3(
            restWorld[static_cast<size_t>(f.boneB)] * glm::vec4(f.pointBLocal, 1.f));
        const float da = modelBodyBone.evaluate(a, boneMask);
        const float db = modelBodyBone.evaluate(b, boneMask);
        worstLig = std::max(worstLig, std::max(da, db));
        if (da > 0.003f || db > 0.003f) ligAttached = false;
        if (f.restPath.size() < 3u) ligAttached = false;
        const bool ghLig = f.id.find("shoulder_capsule") != std::string::npos ||
            f.id.find("coracohumeral") != std::string::npos ||
            f.id.find("glenohumeral") != std::string::npos;
        const bool acLig = f.id.find("acromioclavicular") != std::string::npos;
        const bool scLig = f.id.find("sternoclavicular") != std::string::npos;
        for (const auto& s : layout.sides) {
            for (size_t i = 1; i + 1u < f.restPath.size(); ++i) {
                const glm::vec3& p = f.restPath[i];
                if (ghLig && glm::length(p - s.ghJointCenter) <
                                  f.width * 0.5f + 0.001f)
                    ligJointClear = false;
                if (acLig && glm::length(p - s.acJointCenter) <
                                 f.width * 0.5f + 0.0005f)
                    ligJointClear = false;
                if (scLig && glm::length(p - s.scJointCenter) <
                                 f.width * 0.5f + 0.0005f)
                    ligJointClear = false;
            }
        }
        // Bilateral mirroring of left/right shoulder ligament pairs.
        if (f.id.size() > 5u &&
            f.id.compare(f.id.size() - 5u, 5u, ".left") == 0) {
            std::string rid = f.id.substr(0, f.id.size() - 5u) + ".right";
            const auto* r = FasciaCatalogue::find(fascia, rid.c_str());
            if (!r || r->restPath.size() != f.restPath.size()) ligMirrored = false;
            else for (size_t i = 0; i < f.restPath.size(); ++i) {
                if (glm::length(glm::vec3(-f.restPath[i].x, f.restPath[i].y,
                                          f.restPath[i].z) - r->restPath[i]) > 1e-4f)
                    ligMirrored = false;
            }
        }
    }
    const auto* conoid = FasciaCatalogue::find(
        fascia, "fascia.coracoclavicular_conoid.left");
    const auto* trapezoid = FasciaCatalogue::find(
        fascia, "fascia.coracoclavicular_trapezoid.left");
    const auto* acLig = FasciaCatalogue::find(
        fascia, "fascia.acromioclavicular_ligament.left");
    if (!conoid || !trapezoid || !acLig ||
        conoid->restPath == trapezoid->restPath ||
        conoid->restPath.size() < 3 || trapezoid->restPath.size() < 3 ||
        glm::length(conoid->restPath.back() - trapezoid->restPath.back()) < 0.01f)
        ccDistinct = false;
    check(ligAttached && worstLig < 0.003f,
          "all shoulder ligament endpoints attach to reconstructed bones "
          "(worst SDF " + std::to_string(worstLig) + ")");
    check(ligMirrored, "bilateral shoulder ligaments mirror left/right paths and metadata");
    check(ligJointClear,
          "shoulder ligament paths stay clear of GH/AC/SC joint spaces");
    check(ccDistinct,
          "conoid and trapezoid ligaments have distinct coracoclavicular "
          "attachments and trajectories (not one capsule)");

    // ── Muscle integration ─────────────────────────────────────────────
    const auto muscles = MuscleCatalogue::createDefaultHuman();
    check(MuscleCatalogue::validate(muscles, &error) && muscles.size() == 366u,
          "muscle catalogue validates with 366 definitions");
    const char* requiredMuscles[] = {
        "trapezius", "levator_scapulae", "rhomboid_minor", "rhomboid_major",
        "serratus_anterior", "pectoralis_minor", "subclavius",
        "deltoid_anterior", "deltoid_lateral", "deltoid_posterior",
        "supraspinatus", "infraspinatus", "teres_minor", "subscapularis",
        "pectoralis_major", "pectoralis_major_clavicular", "latissimus_dorsi",
        "teres_major", "coracobrachialis", "biceps_long_head",
        "biceps_short_head"};
    bool musclePresent = true, rcComplete = true, muscleDistinct = true;
    bool muscleEndpointsOk = true;
    bool muscleMirrorOk = true;
    int rcCount = 0;
    std::set<std::string> rcPaths;
    for (const char* base : requiredMuscles) {
        const std::string lid = std::string("muscle.") + base + ".left";
        const std::string rid = std::string("muscle.") + base + ".right";
        const auto* lm = MuscleCatalogue::find(muscles, lid.c_str());
        const auto* rm = MuscleCatalogue::find(muscles, rid.c_str());
        if (!lm || !rm) { musclePresent = false; continue; }
        if (lm->compartment != rm->compartment ||
            lm->originBone == lm->insertionBone)
            muscleDistinct = false;
        const bool rc = lm->compartment == MuscleCompartment::RotatorCuff;
        if (rc) {
            ++rcCount;
            if (rm->compartment != MuscleCompartment::RotatorCuff) rcComplete = false;
        }
        // Shoulder-girdle bone attachments are checked explicitly against the
        // reconstructed bones; axial origins may sit on periosteal surfaces.
        auto endpointSdf = [&](const MuscleDefinition& m,
                               CharacterBoneId bone, const glm::vec3& local) {
            const glm::vec3 p = glm::vec3(
                restWorld[static_cast<size_t>(bone)] * glm::vec4(local, 1.f));
            return modelShoulder.evaluate(p, boneMask) >= 0.0f
                ? modelShoulder.evaluate(p, boneMask)
                : glm::min(0.0f, modelShoulder.evaluate(p, boneMask));
        };
        (void)endpointSdf;
        for (const MuscleDefinition* m : {lm, rm}) {
            const auto sideIdx = m == lm ? 0 : 1;
            const auto& s = layout.sides[static_cast<size_t>(sideIdx)];
            const glm::vec3 org = glm::vec3(
                restWorld[static_cast<size_t>(m->originBone)] *
                glm::vec4(m->originLocal, 1.f));
            const glm::vec3 ins = glm::vec3(
                restWorld[static_cast<size_t>(m->insertionBone)] *
                glm::vec4(m->insertionLocal, 1.f));
            auto isShoulderBone = [](CharacterBoneId b) {
                return characterBoneIsShoulderGirdleBone(b) ||
                       b == CharacterBoneId::Sternum ||
                       b == CharacterBoneId::LeftRib1 ||
                       b == CharacterBoneId::RightRib1;
            };
            if (isShoulderBone(m->originBone)) {
                // Use per-bone SDF for attachment contact.
                std::vector<CharacterPrimitive> bp;
                for (const auto& p : allPrims)
                    if (p.bone == m->originBone &&
                        p.layer == AnatomicalLayer::Bone) bp.push_back(p);
                CharacterSdfModel bm;
                bm.build(bp, profile.morphology.effectiveSurfaceBlendScale());
                if (bm.evaluate(org, boneMask) > 0.003f) muscleEndpointsOk = false;
            }
            if (isShoulderBone(m->insertionBone) ||
                m->insertionBone == CharacterBoneId::LeftHumerus ||
                m->insertionBone == CharacterBoneId::RightHumerus) {
                std::vector<CharacterPrimitive> bp;
                for (const auto& p : allPrims)
                    if (p.bone == m->insertionBone &&
                        p.layer == AnatomicalLayer::Bone) bp.push_back(p);
                CharacterSdfModel bm;
                bm.build(bp, profile.morphology.effectiveSurfaceBlendScale());
                if (bm.evaluate(ins, boneMask) > 0.003f) muscleEndpointsOk = false;
            }
            if (std::string(base) == "supraspinatus" ||
                std::string(base) == "infraspinatus" ||
                std::string(base) == "teres_minor" ||
                std::string(base) == "subscapularis") {
                if (glm::length(org - (std::string(base) == "supraspinatus"
                        ? s.supraspinatusOrigin :
                        std::string(base) == "infraspinatus"
                        ? s.infraspinatusOrigin :
                        std::string(base) == "teres_minor"
                        ? s.teresMinorOrigin : s.subscapularisOrigin)) > 0.01f)
                    rcComplete = false;
            }
            if (m->restPath.size() < 7u || m->bellyProfile.size() < 5u ||
                !std::isfinite(m->baseRadius) || m->baseRadius <= 0.0f)
                muscleDistinct = false;
            if (std::abs(m->restPath.front().x - org.x) > 1e-4f ||
                std::abs(m->restPath.back().x - ins.x) > 1e-4f ||
                glm::length(m->restPath.back() - ins) > 1e-4f)
                muscleEndpointsOk = false;
            if (m->proximalTendonFraction < 0.0f ||
                m->proximalTendonFraction > 0.5f ||
                m->distalTendonFraction < 0.0f ||
                m->distalTendonFraction > 0.5f)
                muscleEndpointsOk = false;
            if (rc) rcPaths.insert(std::to_string(m->restPath[3].x) + "," +
                std::to_string(m->restPath[3].y) + "," +
                std::to_string(m->restPath[3].z));
        }
    }
    muscleMirrorOk = true;
    for (const char* base : requiredMuscles) {
        const std::string lid = std::string("muscle.") + base + ".left";
        const std::string rid = std::string("muscle.") + base + ".right";
        const auto* lm = MuscleCatalogue::find(muscles, lid.c_str());
        const auto* rm = MuscleCatalogue::find(muscles, rid.c_str());
        if (!lm || !rm || lm->restPath.size() != rm->restPath.size()) {
            muscleMirrorOk = false;
            continue;
        }
        for (size_t i = 0; i < lm->restPath.size(); ++i) {
            if (glm::length(glm::vec3(-lm->restPath[i].x, lm->restPath[i].y,
                                      lm->restPath[i].z) - rm->restPath[i]) > 2e-3f)
                muscleMirrorOk = false;
        }
    }
    check(musclePresent && muscleDistinct,
          "all required shoulder-girdle muscles exist bilaterally with unique "
          "multi-waypoint routes and valid metadata");
    check(muscleEndpointsOk,
          "shoulder-girdle muscle origins/insertions attach to reconstructed "
          "clavicle/scapula/rib/manubrium/coracoid/humerus SDF surfaces");
    check(muscleMirrorOk,
          "bilateral shoulder-girdle muscle paths mirror left/right with "
          "preserved attachment semantics");
    check(rcCount == 4 && rcComplete && rcPaths.size() == 8 && rcCount == 4,
          "rotator cuff is four distinct named bilateral muscles "
          "(supraspinatus/infraspinatus/teres minor/subscapularis) in the "
          "RotatorCuff compartment");

    // ── Scapulothoracic relationship / texture cases ────────────────────
    check(layout.sides[0].scapulothoracicGap > 0.02f &&
              layout.sides[1].scapulothoracicGap > 0.02f &&
              std::abs(modelThorax.evaluate(
                  layout.sides[0].scapulothoracicContactPoint, boneMask)) > 0.01f,
          "bilateral scapulothoracic gliding gap is open (no solid synovial "
          "connection)");

    // ── Numerical / BVH / CPU-GPU parity ───────────────────────────────
    const auto modelAll = modelOf(shoulder, profile);
    bool finiteSdf = true;
    for (int iy = 0; iy < 26; ++iy)
        for (int iz = 0; iz < 5; ++iz) {
            const glm::vec3 p(-0.20f + 0.42f * (iz / 4.0f),
                              1.28f + 0.20f * (iy / 25.0f),
                              -0.13f + 0.26f * ((iy + iz) % 5) / 4.0f);
            if (!std::isfinite(modelAll.evaluate(p, boneMask))) finiteSdf = false;
        }
    const glm::vec3 stepDir = glm::normalize(glm::vec3(0.25f, 0.90f, 0.35f));
    const float step = 0.0015f;
    bool lipschitzOk = true;
    float maxSlope = 0.0f;
    for (int iy = 0; iy < 30; ++iy)
        for (int iz = 0; iz < 6; ++iz) {
            const glm::vec3 p(-0.18f + 0.38f * (iz / 5.0f),
                              1.29f + 0.18f * (iy / 29.0f),
                              -0.11f + 0.22f * ((iy + 2 * iz) % 6) / 5.0f);
            const float f0 = modelAll.evaluate(p, boneMask);
            const float f1 = modelAll.evaluate(p + stepDir * step, boneMask);
            const float slope = std::abs(f1 - f0) / step;
            maxSlope = std::max(maxSlope, slope);
            if (slope > 1.15f + 2.0e-5f / step) lipschitzOk = false;
        }
    bool normalsOk = true;
    for (const auto& s : layout.sides) {
        for (const glm::vec3& q : {s.acromionCenter, s.coracoidTip,
                                   s.glenoidCenter + s.glenoidNormal * 0.008f,
                                   s.scapularBodyCenter, s.clavicleMidShaft}) {
            const glm::vec3 p = q + glm::vec3(0.0f, 0.0f, 0.035f);
            glm::vec3 n(0.0f);
            if (!modelAll.evaluateNormal(p, n, boneMask) || !finiteVec3(n) ||
                std::abs(glm::length(n) - 1.0f) > 1.0e-3f)
                normalsOk = false;
        }
    }
    const glm::vec3 outHi = modelAll.boundsMax() + glm::vec3(0.05f);
    const glm::vec3 outLo = modelAll.boundsMin() - glm::vec3(0.05f);
    bool bvhOk = finiteVec3(modelAll.boundsMin()) &&
        finiteVec3(modelAll.boundsMax()) &&
        modelAll.evaluate(outHi, boneMask) > 0.0f &&
        modelAll.evaluate(outLo, boneMask) > 0.0f &&
        modelAll.evaluate(glm::vec3(0.0f, 1.55f, 0.30f), boneMask) > 0.0f &&
        modelAll.primitiveNodeCount() > 0 && modelAll.groupNodeCount() > 0;
    check(finiteSdf && lipschitzOk && normalsOk && bvhOk,
          "shoulder SDF is finite, sampled 1-Lipschitz (max slope " +
              std::to_string(maxSlope) + " vs 1.15), with finite unit normals "
              "and conservative BVH bounds/roots");

    std::vector<glm::vec4> words;
    CharacterSdfPackedField field;
    modelAll.packGpuWords(words, field);
    float maxParity = 0.0f;
    const std::array<glm::vec3, 14> parityPoints = {
        layout.sides[0].sternalEnd, layout.sides[0].acromialEnd,
        layout.sides[0].clavicleMidShaft, layout.sides[0].acromionCenter,
        layout.sides[0].coracoidTip, layout.sides[0].glenoidCenter,
        layout.sides[0].ghJointCenter, layout.sides[0].scapularBodyCenter,
        layout.sides[0].suprascapularNotch, layout.sides[1].spineMid,
        layout.sides[1].inferiorAngle, layout.sides[1].scJointCenter,
        layout.sides[1].acJointCenter, layout.sides[1].supraglenoidTubercle};
    for (const glm::vec3& p : parityPoints) {
        const float cpu = modelAll.evaluate(p, boneMask);
        const float gpu = CharacterSdfModel::evaluatePackedWords(
            words, field, p, boneMask);
        maxParity = std::max(maxParity, std::abs(cpu - gpu));
    }
    check(maxParity <= 1.0e-4f && field.valid &&
              words.size() <= 262144u && modelAll.primitiveCount() ==
                  shoulder.size(),
          "CPU and packed-GPU shoulder SDF evaluate identically and fit the "
          "4 MiB packed-word budget (max error " +
              std::to_string(maxParity) + ", words " +
              std::to_string(words.size()) + ")");

    // ── LOD topology ───────────────────────────────────────────────────
    bool lodOk = true;
    std::array<int, 3> lodCounts{};
    for (int li = 0; li < 3; ++li) {
        CharacterAnatomyProfile lp = profile;
        lp.anatomyDetail = li == 0 ? 0.25f : (li == 1 ? 0.50f : 1.0f);
        CharacterSkeleton ls(lp.skeletal, lp.proportions.height);
        const auto lpPrims = CharacterSkeletalGeometry::build(ls, lp);
        const auto lsh = filterShoulder(lpPrims);
        lodCounts[static_cast<size_t>(li)] = static_cast<int>(lsh.size());
        const auto ll = CharacterShoulderGirdleLandmarks::build(ls, lp);
        const auto lm = modelOf(lsh, lp);
        for (const auto& s : ll.sides) {
            if (countWhere(lsh, [&](const CharacterPrimitive& p) {
                    return p.bone == s.clavicle; }) <= 0) lodOk = false;
            if (countWhere(lsh, [&](const CharacterPrimitive& p) {
                    return p.bone == s.scapula; }) <= 0) lodOk = false;
            if (countWhere(lsh, [&](const CharacterPrimitive& p) {
                    return p.bone == s.scapula &&
                           static_cast<ShoulderPart>(p.surfaceSubId) ==
                               ShoulderPart::Acromion; }) <= 0) lodOk = false;
            if (countWhere(lsh, [&](const CharacterPrimitive& p) {
                    return p.bone == s.scapula &&
                           CharacterShoulderGirdleGeometry::isCoracoidPart(p);
                }) <= 0) lodOk = false;
            if (countWhere(lsh, [&](const CharacterPrimitive& p) {
                    return p.bone == s.scapula && p.subtractive &&
                           p.surfaceSubId == static_cast<uint32_t>(
                               ShoulderPart::GlenoidCut); }) != 1) lodOk = false;
            if (!(lm.evaluate(s.glenoidCenter + s.glenoidNormal * 0.010f,
                              boneMask) > 0.004f) ||
                !(lm.evaluate(s.humeralHeadCenter, boneMask) > 0.004f) ||
                !(lm.evaluate(s.scapularBodyCenter, boneMask) < 0.0f) ||
                !(lm.evaluate(s.clavicleMidShaft, boneMask) < 0.0f))
                lodOk = false;
            const int shoulderCuts = countWhere(lpPrims,
                [&](const CharacterPrimitive& p) {
                    return p.subtractive && p.bone == s.scapula; });
            if (shoulderCuts > 8) lodOk = false;
            if (countWhere(lsh, [&](const CharacterPrimitive& p) {
                    return p.bone == s.scapula &&
                           p.kind == CharacterPrimitiveKind::SweptTube &&
                           p.surfaceSubId == static_cast<uint32_t>(
                               ShoulderPart::ScapularBody); }) <= 0)
                lodOk = false;
        }
        if (!lm.valid()) lodOk = false;
    }
    check(lodOk && lodCounts[0] <= lodCounts[2] && lodCounts[2] > lodCounts[0],
          "low/medium/high LOD preserve bilateral clavicles/scapulae, "
          "acromion, coracoid, glenoid cavity/joint space, swept body and cut "
          "budgets (" + std::to_string(lodCounts[0]) + "/" +
              std::to_string(lodCounts[1]) + "/" +
              std::to_string(lodCounts[2]) + ")");

    // ── Articulation helper ────────────────────────────────────────────
    auto alignError = [&](const SkeletonPose& pose) {
        const auto world = skeleton.evaluateWorld(pose);
        const auto rw = skeleton.restWorld();
        float maxErr = 0.0f;
        for (int si = 0; si < 2; ++si) {
            const auto& s = layout.sides[static_cast<size_t>(si)];
            const CharacterBoneId scap = s.scapula;
            const CharacterBoneId shoulder = si == 0
                ? CharacterBoneId::LeftShoulder
                : CharacterBoneId::RightShoulder;
            const glm::mat4 scapDelta =
                world[static_cast<size_t>(scap)] *
                glm::inverse(rw[static_cast<size_t>(scap)]);
            const glm::vec3 target = glm::vec3(scapDelta *
                glm::vec4(s.glenoidSocketCenter, 1.0f));
            const glm::vec3 localHead = glm::vec3(
                glm::inverse(rw[static_cast<size_t>(shoulder)]) *
                glm::vec4(s.humeralHeadCenter, 1.0f));
            const glm::vec3 actual = glm::vec3(
                world[static_cast<size_t>(shoulder)] *
                glm::vec4(localHead, 1.0f));
            maxErr = std::max(maxErr, glm::length(actual - target));
        }
        return maxErr;
    };
    auto applyMotion = [&](const ShoulderGirdleMotion& m) {
        return CharacterShoulderGirdleArticulation::apply(
            skeleton, profile, SkeletonPose{}, m, true, true);
    };
    {
        SkeletonPose neutral;
        SkeletonPose expected;
        expected.localRotations[static_cast<size_t>(CharacterBoneId::LeftShoulder)] =
            glm::angleAxis(0.08f, glm::vec3(0.0f, 0.0f, 1.0f));
        SkeletonPose withBase = CharacterShoulderGirdleArticulation::apply(
            skeleton, profile, expected, ShoulderGirdleMotion{}, true, true);
        const bool neutralOk =
            CharacterShoulderGirdleArticulation::apply(
                skeleton, profile, neutral, ShoulderGirdleMotion{}, true, true)
                .localRotations.size() == neutral.localRotations.size() &&
            alignError(withBase) < 2.0e-4f;
        check(neutralOk,
              "neutral shoulder articulation preserves the base pose while "
              "keeping both humeral heads aligned to their glenoid sockets");

        ShoulderGirdleMotion elev;
        elev.elevationDeg = 25.0f;
        const SkeletonPose pe = applyMotion(elev);
        const auto we = skeleton.evaluateWorld(pe);
        const auto wr = skeleton.restWorld();
        const float elevGlenoidDelta =
            glm::vec3(we[static_cast<size_t>(CharacterBoneId::LeftScapula)] *
                      glm::inverse(wr[static_cast<size_t>(
                          CharacterBoneId::LeftScapula)]) *
                      glm::vec4(layout.sides[0].glenoidSocketCenter, 1.f)).y -
            layout.sides[0].glenoidSocketCenter.y;
        ShoulderGirdleMotion dep;
        dep.elevationDeg = -20.0f;
        const SkeletonPose pd = applyMotion(dep);
        const auto wd = skeleton.evaluateWorld(pd);
        const float depGlenoidDelta =
            glm::vec3(wd[static_cast<size_t>(CharacterBoneId::LeftScapula)] *
                      glm::inverse(wr[static_cast<size_t>(
                          CharacterBoneId::LeftScapula)]) *
                      glm::vec4(layout.sides[0].glenoidSocketCenter, 1.f)).y -
            layout.sides[0].glenoidSocketCenter.y;
        const bool elevOk =
            elevGlenoidDelta > 0.005f && depGlenoidDelta < -0.003f &&
            alignError(pe) < 2.0e-4f && alignError(pd) < 2.0e-4f &&
            glm::length(pe.localOffsets[static_cast<size_t>(
                CharacterBoneId::LeftShoulder)]) > 0.001f;
        check(elevOk,
              "shoulder elevation/depression articulate clavicle+scapula with "
              "opposite vertical glenoid motion and preserved GH alignment");

        ShoulderGirdleMotion protr;
        protr.protractionDeg = 25.0f;
        const SkeletonPose pp = applyMotion(protr);
        const auto wp = skeleton.evaluateWorld(pp);
        const glm::vec3 acromionRest = layout.sides[0].acromionBase;
        const glm::vec3 acromionPosed = glm::vec3(
            wp[static_cast<size_t>(CharacterBoneId::LeftScapula)] *
            glm::inverse(wr[static_cast<size_t>(
                CharacterBoneId::LeftScapula)]) *
            glm::vec4(acromionRest, 1.0f));
        ShoulderGirdleMotion retr;
        retr.protractionDeg = -20.0f;
        const SkeletonPose pr = applyMotion(retr);
        const auto wret = skeleton.evaluateWorld(pr);
        const glm::vec3 acromionRet = glm::vec3(
            wret[static_cast<size_t>(CharacterBoneId::LeftScapula)] *
            glm::inverse(wr[static_cast<size_t>(
                CharacterBoneId::LeftScapula)]) *
            glm::vec4(acromionRest, 1.0f));
        const bool protractOk =
            (acromionPosed.z > acromionRest.z + 0.004f ||
             acromionPosed.x > acromionRest.x + 0.004f) &&
            (acromionRet.z < acromionRest.z - 0.003f ||
             acromionRet.x < acromionRest.x - 0.003f) &&
            alignError(pp) < 2.0e-4f && alignError(pr) < 2.0e-4f;
        check(protractOk,
              "shoulder protraction/retraction move the scapula/clavicle "
              "oppositely while preserving GH alignment");

        ShoulderGirdleMotion srot;
        srot.upwardRotationDeg = 25.0f;
        const SkeletonPose psr = applyMotion(srot);
        const auto wsr = skeleton.evaluateWorld(psr);
        const glm::vec3 infRest = layout.sides[0].inferiorAngle;
        const glm::vec3 infPosed = glm::vec3(
            wsr[static_cast<size_t>(CharacterBoneId::LeftScapula)] *
            glm::inverse(wr[static_cast<size_t>(
                CharacterBoneId::LeftScapula)]) *
            glm::vec4(infRest, 1.0f));
        check(glm::length(infPosed - infRest) > 0.01f &&
                  alignError(psr) < 2.0e-4f,
              "scapular upward rotation moves the inferior angle/glenoid "
              "complex with preserved GH alignment");

        auto wristPos = [&](const SkeletonPose& p) {
            const auto w = skeleton.evaluateWorld(p);
            return skeleton.boneWorldPosition(w, CharacterBoneId::LeftWrist);
        };
        const glm::vec3 baseWrist = wristPos(SkeletonPose{});
        ShoulderGirdleMotion flex;
        flex.flexionDeg = 60.0f;
        const SkeletonPose pf = applyMotion(flex);
        ShoulderGirdleMotion ext;
        ext.flexionDeg = -40.0f;
        const SkeletonPose pxe = applyMotion(ext);
        ShoulderGirdleMotion abd;
        abd.abductionDeg = 70.0f;
        const SkeletonPose pab = applyMotion(abd);
        ShoulderGirdleMotion add;
        add.abductionDeg = -20.0f;
        const SkeletonPose pad = applyMotion(add);
        const glm::vec3 wf = wristPos(pf), wx = wristPos(pxe);
        const glm::vec3 wab = wristPos(pab), wad = wristPos(pad);
        const bool ghOk =
            wf.z > baseWrist.z + 0.08f && wx.z < baseWrist.z - 0.03f &&
            wab.x > baseWrist.x + 0.08f && wab.y > baseWrist.y + 0.02f &&
            wad.x < baseWrist.x - 0.02f &&
            alignError(pf) < 2.0e-4f && alignError(pxe) < 2.0e-4f &&
            alignError(pab) < 2.0e-4f && alignError(pad) < 2.0e-4f;
        check(ghOk,
              "glenohumeral flexion/extension and abduction/adduction move "
              "the arm in the expected directions with preserved GH alignment");

        ShoulderGirdleMotion ir, er;
        ir.internalRotationDeg = 45.0f;
        er.internalRotationDeg = -45.0f;
        const SkeletonPose pir = applyMotion(ir);
        const SkeletonPose per = applyMotion(er);
        const auto wir = skeleton.evaluateWorld(pir);
        const auto wer = skeleton.evaluateWorld(per);
        const auto rotIRAll = skeleton.evaluateWorldRotations(pir);
        const auto rotERAll = skeleton.evaluateWorldRotations(per);
        const auto rotBaseAll = skeleton.evaluateWorldRotations(SkeletonPose{});
        const glm::quat rotIR =
            rotIRAll[static_cast<size_t>(CharacterBoneId::LeftShoulder)];
        const glm::quat rotER =
            rotERAll[static_cast<size_t>(CharacterBoneId::LeftShoulder)];
        const glm::quat rotBase =
            rotBaseAll[static_cast<size_t>(CharacterBoneId::LeftShoulder)];
        auto angleBetween = [](const glm::quat& a, const glm::quat& b) {
            return 2.0f * std::acos(std::clamp(std::abs(glm::dot(
                glm::normalize(a), glm::normalize(b))), 0.0f, 1.0f));
        };
        (void)wir; (void)wer;
        check(angleBetween(rotIR, rotBase) > 0.35f &&
                  angleBetween(rotER, rotBase) > 0.35f &&
                  std::abs(angleBetween(rotIR, rotBase) -
                           angleBetween(rotER, rotBase)) < 0.08f &&
                  alignError(pir) < 2.0e-4f && alignError(per) < 2.0e-4f,
              "glenohumeral internal/external rotation produce opposite "
              "axial rotation magnitudes with preserved GH alignment");

        ShoulderGirdleMotion combined;
        combined.elevationDeg = 20.0f;
        combined.protractionDeg = 15.0f;
        combined.upwardRotationDeg = 15.0f;
        combined.flexionDeg = 50.0f;
        combined.abductionDeg = 40.0f;
        combined.internalRotationDeg = 20.0f;
        const SkeletonPose pc = applyMotion(combined);
        const glm::vec3 wc = wristPos(pc);
        const auto wcw = skeleton.evaluateWorld(pc);
        const glm::vec3 glenoidPosed = glm::vec3(
            wcw[static_cast<size_t>(CharacterBoneId::LeftScapula)] *
            glm::inverse(wr[static_cast<size_t>(
                CharacterBoneId::LeftScapula)]) *
            glm::vec4(layout.sides[0].glenoidSocketCenter, 1.0f));
        const bool combinedOk =
            glm::length(wc - baseWrist) > 0.03f &&
            glm::length(glenoidPosed - layout.sides[0].glenoidSocketCenter) >
                0.005f &&
            alignError(pc) < 2.0e-4f;
        check(combinedOk,
              "combined scapular/glenohumeral motion composes both joint "
              "contributions and preserves GH alignment");

        // Scapular gliding remains open under elevation/protraction.
        const float thoraxClearElev = modelThorax.evaluate(
            glm::vec3(wcw[static_cast<size_t>(CharacterBoneId::LeftScapula)] *
                      glm::inverse(wr[static_cast<size_t>(
                          CharacterBoneId::LeftScapula)]) *
                      glm::vec4(layout.sides[0].scapulothoracicContactPoint,
                                1.0f)), boneMask);
        check(thoraxClearElev > 0.005f,
              "scapulothoracic gliding clearance remains positive under "
              "combined shoulder motion");
    }

    const auto allAnatomy = CharacterAnatomyBuilder::buildAll(skeleton, profile);
    // ── Visualization modes/filters ────────────────────────────────────
    check(kCharacterVisualizationModeCount == 158u, 
          "visualization mode catalogue grows to 158 modes");
    std::set<std::string> modeKeys;
    bool shoulderModesRoundTrip = true;
    for (size_t i = 0; i < kCharacterVisualizationModeCount; ++i) {
        const auto m = static_cast<CharacterVisualizationMode>(i);
        const char* k = characterVisualizationModeKey(m);
        if (!k || !*k) shoulderModesRoundTrip = false;
        else modeKeys.insert(k);
        CharacterVisualizationMode parsed = CharacterVisualizationMode::Complete;
        if (!characterVisualizationModeFromKey(k, parsed) || parsed != m)
            shoulderModesRoundTrip = false;
    }
    check(shoulderModesRoundTrip && modeKeys.size() == kCharacterVisualizationModeCount,
          "all 158 visualization modes have unique round-tripping keys");
    bool filterOk = true;
    const auto countAllowed = [&](CharacterVisualizationMode mode,
                                 const std::function<bool(const CharacterPrimitive&)>& fn) {
        int n = 0;
        for (const auto& p : allAnatomy)
            if (characterShoulderPrimitiveAllowed(mode, p) && fn(p)) ++n;
        return n;
    };
    const int nClav = countWhere(allAnatomy, [](const CharacterPrimitive& p) {
        return p.layer == AnatomicalLayer::Bone && characterBoneIsClavicle(p.bone); });
    const int nScap = countWhere(allAnatomy, [](const CharacterPrimitive& p) {
        return p.layer == AnatomicalLayer::Bone && characterBoneIsScapula(p.bone); });
    filterOk &= characterShoulderPrimitiveAllowed(
        CharacterVisualizationMode::Complete,
        *std::find_if(allPrims.begin(), allPrims.end(),
            [](const CharacterPrimitive& p) {
                return p.bone == CharacterBoneId::LeftFemur; })) &&
        countAllowed(CharacterVisualizationMode::Clavicles,
            [](const CharacterPrimitive& p) {
                return characterBoneIsClavicle(p.bone); }) == nClav &&
        countAllowed(CharacterVisualizationMode::Scapulae,
            [](const CharacterPrimitive& p) {
                return characterBoneIsScapula(p.bone); }) == nScap &&
        countAllowed(CharacterVisualizationMode::ShoulderLeft,
            [](const CharacterPrimitive& p) {
                return characterShoulderBoneSide(p.bone) < 0; }) == 0 &&
        countAllowed(CharacterVisualizationMode::ShoulderRight,
            [](const CharacterPrimitive& p) {
                return characterShoulderBoneSide(p.bone) > 0; }) == 0 &&
        countAllowed(CharacterVisualizationMode::ScapularAnterior,
            [](const CharacterPrimitive& p) {
                return p.surfaceSubId == static_cast<uint32_t>(
                    ShoulderPart::SubscapularFossaCut); }) == 2 &&
        countAllowed(CharacterVisualizationMode::ScapularAnterior,
            [](const CharacterPrimitive& p) {
                return p.surfaceSubId == static_cast<uint32_t>(
                    ShoulderPart::SupraspinousFossaCut); }) == 0 &&
        countAllowed(CharacterVisualizationMode::ScapularPosterior,
            [](const CharacterPrimitive& p) {
                return p.surfaceSubId == static_cast<uint32_t>(
                    ShoulderPart::InfraspinousFossaCut); }) == 2 &&
        countAllowed(CharacterVisualizationMode::ScapularPosterior,
            [](const CharacterPrimitive& p) {
                return p.surfaceSubId == static_cast<uint32_t>(
                    ShoulderPart::SubscapularFossaCut); }) == 0 &&
        countAllowed(CharacterVisualizationMode::ScapularSpine,
            [](const CharacterPrimitive& p) {
                return p.surfaceSubId == static_cast<uint32_t>(
                    ShoulderPart::ScapularSpine); }) >= 2 &&
        countAllowed(CharacterVisualizationMode::Acromion,
            [](const CharacterPrimitive& p) {
                return p.surfaceSubId == static_cast<uint32_t>(
                    ShoulderPart::Acromion); }) >= 2 &&
        countAllowed(CharacterVisualizationMode::Coracoid,
            [](const CharacterPrimitive& p) {
                return CharacterShoulderGirdleGeometry::isCoracoidPart(p); }) >= 6 &&
        countAllowed(CharacterVisualizationMode::Glenoid,
            [](const CharacterPrimitive& p) {
                return CharacterShoulderGirdleGeometry::isGlenoidPart(p); }) >= 12 &&
        countAllowed(CharacterVisualizationMode::SternoclavicularJoints,
            [](const CharacterPrimitive& p) {
                return p.layer == AnatomicalLayer::LigamentCapsule; }) >= 2 &&
        countAllowed(CharacterVisualizationMode::AcromioclavicularJoints,
            [](const CharacterPrimitive& p) {
                return p.layer == AnatomicalLayer::LigamentCapsule; }) >= 2 &&
        countAllowed(CharacterVisualizationMode::GlenohumeralJoints,
            [](const CharacterPrimitive& p) {
                return p.layer == AnatomicalLayer::LigamentCapsule; }) >= 2 &&
        countAllowed(CharacterVisualizationMode::CoracoclavicularLigaments,
            [](const CharacterPrimitive& p) {
                return p.layer == AnatomicalLayer::LigamentCapsule; }) == 4 &&
        countAllowed(CharacterVisualizationMode::GlenohumeralLigaments,
            [](const CharacterPrimitive& p) {
                return p.layer == AnatomicalLayer::LigamentCapsule; }) >= 10 &&
        countAllowed(CharacterVisualizationMode::ShoulderRotatorCuff,
            [](const CharacterPrimitive& p) {
                return p.layer == AnatomicalLayer::Muscle; }) == 8 &&
        countAllowed(CharacterVisualizationMode::Scapulothoracic,
            [](const CharacterPrimitive& p) {
                return p.bone == CharacterBoneId::LeftClavicle; }) == 0 &&
        countAllowed(CharacterVisualizationMode::ShoulderLodComparison,
            [](const CharacterPrimitive& p) {
                return p.bone == CharacterBoneId::Sternum; }) == 0 &&
        characterVisualizationIsShoulderMode(
            CharacterVisualizationMode::ShoulderRotatorCuff) &&
        !characterVisualizationIsShoulderMode(
            CharacterVisualizationMode::PelvicGirdle);
    check(filterOk,
          "shoulder inspection modes filter bones, fossae, processes, joints, "
          "ligaments, rotator cuff and context consistently");

    bool layerMasksOk =
        characterVisualizationLayerMask(CharacterVisualizationMode::Clavicles) ==
            anatomicalLayerBit(AnatomicalLayer::Bone) &&
        characterVisualizationLayerMask(
            CharacterVisualizationMode::SternoclavicularJoints) ==
            (anatomicalLayerBit(AnatomicalLayer::Bone) |
             anatomicalLayerBit(AnatomicalLayer::LigamentCapsule)) &&
        characterVisualizationLayerMask(
            CharacterVisualizationMode::CoracoclavicularLigaments) ==
            anatomicalLayerBit(AnatomicalLayer::LigamentCapsule) &&
        characterVisualizationLayerMask(
            CharacterVisualizationMode::ShoulderRotatorCuff) ==
            (anatomicalLayerBit(AnatomicalLayer::Bone) |
             anatomicalLayerBit(AnatomicalLayer::Muscle));
    check(layerMasksOk, "shoulder modes expose expected bone/ligament/muscle layer masks");

    // ── Profiles / determinism / serialization ─────────────────────────
    const auto primsA = CharacterSkeletalGeometry::build(skeleton, profile);
    const auto primsB = CharacterSkeletalGeometry::build(skeleton, profile);
    check(samePrimitives(filterShoulder(primsA), filterShoulder(primsB)),
          "repeated shoulder geometry builds are bit-identical");
    bool profileOk = true;
    float maleWidth = 0.0f, femaleWidth = 0.0f;
    for (int presetIndex = 1; presetIndex <= 2; ++presetIndex) {
        CharacterAnatomyProfile p = CharacterAnatomyProfile::defaultHuman();
        p.microMotionEnabled = false;
        p.applySkeletalPreset(static_cast<SkeletalProfilePreset>(presetIndex));
        CharacterSkeleton s(p.skeletal, p.proportions.height);
        const auto l = CharacterShoulderGirdleLandmarks::build(s, p);
        const auto prims = filterShoulder(CharacterSkeletalGeometry::build(s, p));
        const Bounds b = boundsOf(prims, [](const CharacterPrimitive& q) {
            return q.layer == AnatomicalLayer::Bone &&
                   CharacterShoulderGirdleGeometry::isShoulderGirdlePrimitive(q);
        });
        if (!(b.size().x > 0.28f && b.size().y > 0.16f &&
              b.size().z > 0.16f && l.sides[0].clavicleArcLength > 0.12f &&
              l.sides[0].clavicleArcLength < 0.24f))
            profileOk = false;
        if (presetIndex == 1) maleWidth = b.size().x;
        else femaleWidth = b.size().x;
        // Every profile keeps open glenohumeral joint and both TCs.
        auto model = modelOf(prims, p);
        for (const auto& side : l.sides) {
            if (!(model.evaluate(side.glenoidCenter +
                                 side.glenoidNormal * 0.012f, boneMask) > 0.002f) ||
                !(model.evaluate(side.clavicleMidShaft, boneMask) < -0.0005f))
                profileOk = false;
        }
    }
    CharacterAnatomyProfile custom = profile;
    custom.skeletal.shoulderBreadthScale = 1.08f;
    custom.skeletal.clavicleLengthScale = 1.07f;
    custom.skeletal.asymmetry = 0.4f;
    custom.skeletal.robusticity = 1.10f;
    CharacterSkeleton cs(custom.skeletal, custom.proportions.height);
    const auto cl = CharacterShoulderGirdleLandmarks::build(cs, custom);
    const auto cp = filterShoulder(CharacterSkeletalGeometry::build(cs, custom));
    const auto cm = modelOf(cp, custom);
    const bool customOk =
        glm::length(cl.sides[0].acromionCenter - cl.sides[1].acromionCenter) !=
            glm::length(layout.sides[0].acromionCenter -
                        layout.sides[1].acromionCenter) ||
        std::abs(std::abs(cl.sides[0].acromionCenter.x) -
                 std::abs(cl.sides[1].acromionCenter.x)) > 1e-4f;
    bool customValid = customOk && cm.valid() &&
        glm::length(cl.sides[0].clavicleShaft[3] -
                    layout.sides[0].clavicleShaft[3]) > 0.002f;
    for (const auto& side : cl.sides) {
        if (!(cm.evaluate(side.glenoidCenter + side.glenoidNormal * 0.012f,
                          boneMask) > 0.002f))
            customValid = false;
    }
    check(profileOk && maleWidth > femaleWidth - 0.02f && customValid,
          "male/female/custom shoulder profiles build valid deterministic "
          "geometry with bounded width/clavicle/asymmetry variation");
    const auto json = custom.toJson();
    CharacterAnatomyProfile round = CharacterAnatomyProfile::defaultHuman();
    std::string parseError;
    const bool roundOk = round.fromJson(json, &parseError) &&
        round.contentHash() == custom.contentHash() &&
        std::abs(round.skeletal.shoulderBreadthScale - 1.08f) < 1e-5f &&
        std::abs(round.skeletal.clavicleLengthScale - 1.07f) < 1e-5f &&
        std::abs(round.skeletal.asymmetry - 0.4f) < 1e-5f;
    CharacterSkeleton rs(round.skeletal, round.proportions.height);
    const auto rl = CharacterShoulderGirdleLandmarks::build(rs, round);
    const bool roundGeo =
        glm::length(rl.sides[0].acromionCenter - cl.sides[0].acromionCenter) <
            1e-5f &&
        glm::length(rl.sides[0].conoidTubercle - cl.sides[0].conoidTubercle) <
            1e-5f;
    check(roundOk && roundGeo,
          "shoulder profile serialization round-trips JSON/content hash and "
          "reconstructs identical landmarks deterministically");

    // ── Full-anatomy budget & benchmark summary ────────────────────────
    std::vector<glm::vec4> fullWords;
    CharacterSdfPackedField fullField;
    {
        CharacterSdfModel fullModel;
        fullModel.build(allAnatomy, profile.morphology.effectiveSurfaceBlendScale());
        fullModel.packGpuWords(fullWords, fullField);
    }
    check(allAnatomy.size() <= 5500u &&
              fullWords.size() <= 262144u && fullField.valid,
          "full-character anatomy stays within the 5,500-primitive and 4 MiB "
          "packed-word budgets (" + std::to_string(allAnatomy.size()) +
              " primitives, " + std::to_string(fullWords.size()) + " words)");

    const int clavCount = countWhere(shoulder, [](const CharacterPrimitive& p) {
        return characterBoneIsClavicle(p.bone); });
    const int scapCount = countWhere(shoulder, [](const CharacterPrimitive& p) {
        return characterBoneIsScapula(p.bone); });
    std::cout << "[ShoulderGirdleBenchmark] shoulderPrimitives="
              << shoulder.size() << " claviclePrimitives=" << clavCount
              << " scapulaPrimitives=" << scapCount
              << " skeletalPrimitives=" << allPrims.size()
              << " fullPrimitives=" << allAnatomy.size()
              << " fasciaCatalogue=" << fascia.size()
              << " muscleCatalogue=" << muscles.size()
              << " shoulderWords=" << words.size()
              << " fullWords=" << fullWords.size()
              << " geometryBuildMs=" << geoMs
              << " maxLipschitzSlope=" << maxSlope
              << " maxParityError=" << maxParity << "\n";
    std::cout << "human_shoulder_girdle_test: " << gChecks << " checks, "
              << gFailures << " failures\n";
    return gFailures == 0 ? 0 : 1;
}
