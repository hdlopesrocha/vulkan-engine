// CPU contract, anthropometric measurement and performance test for the
// complete human skeletal reconstruction, male/female/custom morphology
// profiles, dentition, cranial/brain anatomy, visualization modes and
// validation catalogue. No Vulkan device, window or app is used.
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <set>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/character/AnatomicalLandmarkCatalogue.hpp"
#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CharacterAnatomyValidation.hpp"
#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/CharacterDefinition.hpp"
#include "src/core/character/CharacterDentalProfile.hpp"
#include "src/core/character/CharacterRegion.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/character/CharacterVisualizationMode.hpp"
#include "src/core/character/FacialAction.hpp"
#include "src/geometry/character/CharacterSurfaceGroup.hpp"
#include "src/core/character/DentalToothId.hpp"
#include "src/core/character/MuscleCatalogue.hpp"
#include "src/core/character/SkeletalMorphology.hpp"
#include "src/core/io/DocumentJson.hpp"
#include "src/geometry/character/CharacterAnatomyBuilder.hpp"
#include "src/geometry/character/CharacterBrainGeometry.hpp"
#include "src/geometry/character/CharacterDentitionGeometry.hpp"
#include "src/geometry/character/CharacterGeometryLibrary.hpp"
#include "src/geometry/character/CharacterGeometryTemplate.hpp"
#include "src/geometry/character/CharacterSdfModel.hpp"
#include "src/geometry/character/CharacterSkeletalGeometry.hpp"
#include "src/geometry/character/CharacterSkullFrame.hpp"
#include "src/world/characters/CharacterInstance.hpp"

namespace {

int gChecks = 0;
int gFailures = 0;

void check(bool condition, const std::string& what) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        if (gFailures <= 120) std::cout << "FAIL: " << what << "\n";
    }
}

bool nearf(float a, float b, float eps = 1.0e-4f) {
    return std::isfinite(a) && std::isfinite(b) && std::abs(a - b) <= eps;
}

bool finiteVec3(const glm::vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

bool finitePrimitive(const CharacterPrimitive& p) {
    if (!finiteVec3(p.center) || !finiteVec3(p.radii) ||
        !std::isfinite(p.rotation.w) || !std::isfinite(p.rotation.x) ||
        !std::isfinite(p.rotation.y) || !std::isfinite(p.rotation.z) ||
        !std::isfinite(p.blendRadius) || !std::isfinite(p.bevel))
        return false;
    for (const CharacterSweepSample& s : p.sweep)
        if (!finiteVec3(s.position) || !std::isfinite(s.radii.x) ||
            !std::isfinite(s.radii.y) || !finiteVec3(s.normal))
            return false;
    return true;
}

struct Bounds {
    glm::vec3 mn{1.0e30f};
    glm::vec3 mx{-1.0e30f};
    bool any = false;
    void add(const glm::vec3& a, const glm::vec3& b) {
        mn = glm::min(mn, a);
        mx = glm::max(mx, b);
        any = true;
    }
    glm::vec3 size() const { return any ? mx - mn : glm::vec3(0.0f); }
    glm::vec3 center() const { return any ? 0.5f * (mn + mx) : glm::vec3(0.0f); }
};

template <typename Pred>
Bounds boundsOf(const std::vector<CharacterPrimitive>& primitives,
                Pred pred) {
    Bounds b;
    for (const CharacterPrimitive& p : primitives) {
        if (!pred(p)) continue;
        glm::vec3 a, c;
        CharacterGeometryTemplate::computePrimitiveBounds(p, a, c);
        b.add(a, c);
    }
    return b;
}

template <typename Pred>
int countWhere(const std::vector<CharacterPrimitive>& primitives, Pred pred) {
    int n = 0;
    for (const CharacterPrimitive& p : primitives)
        if (pred(p)) ++n;
    return n;
}

bool samePrimitives(const std::vector<CharacterPrimitive>& a,
                    const std::vector<CharacterPrimitive>& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (a[i].kind != b[i].kind || a[i].style != b[i].style ||
            a[i].layer != b[i].layer || a[i].bone != b[i].bone ||
            a[i].region != b[i].region ||
            glm::length(a[i].center - b[i].center) > 1.0e-6f ||
            glm::length(a[i].radii - b[i].radii) > 1.0e-6f ||
            a[i].surfaceGroup != b[i].surfaceGroup ||
            a[i].sweep.size() != b[i].sweep.size())
            return false;
    }
    return true;
}

CharacterAnatomyProfile profileFor(SkeletalProfilePreset preset,
                                   float statureOverride = -1.0f) {
    CharacterAnatomyProfile p = CharacterAnatomyProfile::defaultHuman();
    p.applySkeletalPreset(preset);
    if (statureOverride > 0.0f) p.proportions.height = statureOverride;
    p.sanitize();
    return p;
}

CharacterSkeleton skeletonFor(const CharacterAnatomyProfile& p) {
    return CharacterSkeleton(p.skeletal, p.proportions.height);
}

bool isCranialVaultBone(CharacterBoneId b) {
    return b == CharacterBoneId::Frontal ||
           b == CharacterBoneId::LeftParietal ||
           b == CharacterBoneId::RightParietal ||
           b == CharacterBoneId::Occipital ||
           b == CharacterBoneId::LeftTemporal ||
           b == CharacterBoneId::RightTemporal ||
           b == CharacterBoneId::Sphenoid ||
           b == CharacterBoneId::Ethmoid;
}

bool isVertebraBone(CharacterBoneId b) {
    const uint32_t v = static_cast<uint32_t>(b);
    return (v >= static_cast<uint32_t>(CharacterBoneId::Cervical1) &&
            v <= static_cast<uint32_t>(CharacterBoneId::Thoracic3)) ||
           (v >= static_cast<uint32_t>(CharacterBoneId::Coccyx) &&
            v <= static_cast<uint32_t>(CharacterBoneId::Lumbar5)) ||
           b == CharacterBoneId::Lumbar1 || b == CharacterBoneId::Lumbar2 ||
           b == CharacterBoneId::Lumbar3 || b == CharacterBoneId::Sacrum;
}

bool isRibBone(CharacterBoneId b) {
    return b == CharacterBoneId::LeftRibsUpper ||
           b == CharacterBoneId::LeftRibsLower ||
           b == CharacterBoneId::RightRibsUpper ||
           b == CharacterBoneId::RightRibsLower ||
           (static_cast<uint32_t>(b) >=
                static_cast<uint32_t>(CharacterBoneId::LeftRib1) &&
            static_cast<uint32_t>(b) <=
                static_cast<uint32_t>(CharacterBoneId::RightRib12));
}

void testProfilesAndSerialization() {
    CharacterAnatomyProfile base = CharacterAnatomyProfile::defaultHuman();
    std::string error;
    check(base.validate(&error), "default profile validates: " + error);
    check(base.skeletal.preset == SkeletalProfilePreset::Custom &&
              base.dental.permanentDentition &&
              base.dental.thirdMolarsPresent &&
              base.dental.visibleTeethMask == 0xFFFFFFFFu,
          "default skeletal/dental profile is neutral custom + complete adult "
          "permanent dentition");
    const geojson::Value json = base.toJson();
    CharacterAnatomyProfile reloaded;
    check(reloaded.fromJson(json, &error) &&
              reloaded.contentHash() == base.contentHash(),
          "skeletal/dental JSON round-trip and content hash: " + error);

    // Old documents without skeletal/dental blocks migrate to neutral defaults.
    geojson::Value legacy = json;
    auto eraseMember = [](geojson::Value& object, const char* key) {
        object.object.erase(std::remove_if(
            object.object.begin(), object.object.end(),
            [&](const auto& entry) { return entry.first == key; }),
            object.object.end());
    };
    eraseMember(legacy, "skeletal");
    eraseMember(legacy, "dental");
    CharacterAnatomyProfile migrated;
    check(migrated.fromJson(legacy, &error) &&
              migrated.skeletal.sameAs(base.skeletal) &&
              migrated.contentHash() == base.contentHash(),
          "legacy profile without skeletal/dental blocks defaults cleanly");

    CharacterAnatomyProfile male = profileFor(SkeletalProfilePreset::Male);
    CharacterAnatomyProfile female = profileFor(SkeletalProfilePreset::Female);
    check(male.validate(&error) && female.validate(&error),
          "male/female skeletal presets validate: " + error);
    check(male.skeletal.preset == SkeletalProfilePreset::Male &&
              female.skeletal.preset == SkeletalProfilePreset::Female &&
              nearf(male.proportions.height, 1.76f) &&
              nearf(female.proportions.height, 1.62f),
          "male/female presets use independently calibrated reference statures");
    check(male.contentHash() != female.contentHash() &&
              male.contentHash() != base.contentHash(),
          "male/female/custom profiles have distinct content hashes");
    check(male.skeletal.shoulderBreadthScale >
                  female.skeletal.shoulderBreadthScale &&
              male.skeletal.robusticity > female.skeletal.robusticity &&
              male.skeletal.pelvicWidthScale <
                  female.skeletal.pelvicWidthScale &&
              female.skeletal.subpubicAngleDeg >
                  male.skeletal.subpubicAngleDeg &&
              female.skeletal.pelvicInletTransverseScale >
                  male.skeletal.pelvicInletTransverseScale &&
              female.skeletal.iliacFlareDeg > male.skeletal.iliacFlareDeg &&
              male.skeletal.sacrumLengthScale >
                  female.skeletal.sacrumLengthScale &&
              female.skeletal.sacrumWidthScale >
                  male.skeletal.sacrumWidthScale,
          "male/female presets encode expected population-level dimorphism");
    check(male.skeletal.foreheadSlopeDeg < female.skeletal.foreheadSlopeDeg &&
              male.skeletal.browRidgeScale > female.skeletal.browRidgeScale &&
              male.skeletal.femoralHeadScale > female.skeletal.femoralHeadScale,
          "cranial brow/forehead and femoral head dimorphism present");
    // Same-stature comparison stays valid for both profiles.
    CharacterAnatomyProfile sameMale = male;
    CharacterAnatomyProfile sameFemale = female;
    sameMale.proportions.height = 1.75f;
    sameFemale.proportions.height = 1.75f;
    check(sameMale.validate(&error) && sameFemale.validate(&error),
          "male/female profiles validate at equal stature");
    check(sameMale.skeletal.shoulderJointWidthM(1.75f) >
              sameFemale.skeletal.shoulderJointWidthM(1.75f) &&
              sameFemale.skeletal.acetabularSpacingM(1.75f) >
                  sameMale.skeletal.acetabularSpacingM(1.75f) &&
              sameFemale.skeletal.pelvicInletTransverseM(1.75f) >
                  sameMale.skeletal.pelvicInletTransverseM(1.75f),
          "same-stature male/female girdle and pelvic metrics remain distinct");

    // Reference measurement ranges and sex differences.
    for (const CharacterAnatomyProfile* p : {&male, &female, &base}) {
        const float h = p->proportions.height;
        const SkeletalMorphology& sk = p->skeletal;
        const glm::vec3 brain = sk.brainDimensionsM(h);
        const glm::vec3 ext = sk.externalHeadDimensionsM(h);
        const glm::vec3 neuro = sk.neurocraniumDimensionsM(h);
        const glm::vec3 cavity = sk.cranialCavityDimensionsM(h);
        check(brain.x >= 0.130f && brain.x <= 0.145f &&
                  brain.z >= 0.156f && brain.z <= 0.181f &&
                  brain.y >= 0.088f && brain.y <= 0.110f,
              "brain reference envelope within adult population ranges");
        const float volume = sk.brainVolumeLitres(h);
        check(volume > 0.95f && volume < 1.45f,
              "brain reference volume approximately adult (~1.2 L)");
        check(ext.x > 0.12f && ext.x < 0.18f && ext.y > 0.19f &&
                  ext.y < 0.27f && ext.z > 0.16f && ext.z < 0.23f,
              "external head reference dimensions in adult range");
        check(neuro.x > ext.x * 0.80f && neuro.y < ext.y &&
                  neuro.z < ext.z && neuro.x > cavity.x &&
                  neuro.y > cavity.y && neuro.z > cavity.z &&
                  cavity.x > brain.x && cavity.y > brain.y &&
                  cavity.z > brain.z,
              "cranial cavity lies inside neurocranium and contains the brain");
        check(sk.subpubicAngleDeg >= 55.0f && sk.subpubicAngleDeg <= 110.0f &&
                  sk.iliacFlareDeg >= 4.0f && sk.iliacFlareDeg <= 28.0f &&
                  sk.femoralNeckAngleDeg >= 110.0f &&
                  sk.femoralNeckAngleDeg <= 140.0f,
              "pelvic/cranial angular profile ranges valid");
        check(sk.pelvicInletApM(h) > 0.08f && sk.pelvicInletApM(h) < 0.18f &&
                  sk.pelvicInletTransverseM(h) > 0.09f &&
                  sk.pelvicInletTransverseM(h) < 0.19f &&
                  sk.ischialTuberositySpacingM(h) > 0.07f &&
                  sk.ischialTuberositySpacingM(h) < 0.15f,
              "pelvic inlet and ischial measurements in adult range");
    }
    check(female.skeletal.subpubicAngleDeg >
              male.skeletal.subpubicAngleDeg + 15.0f &&
              female.skeletal.iliacFlareDeg > male.skeletal.iliacFlareDeg &&
              female.skeletal.pelvicInletApScale >
                  male.skeletal.pelvicInletApScale &&
              female.skeletal.ischialTuberositySpacingScale >
                  male.skeletal.ischialTuberositySpacingScale &&
              female.skeletal.sacrumTiltDeg < male.skeletal.sacrumTiltDeg,
          "female gynecoid vs male android pelvic morphology clearly calibrated");

    // Individual variation, asymmetry, age and dental profile controls.
    CharacterAnatomyProfile edited = base;
    edited.skeletal.robusticity = 1.15f;
    edited.skeletal.humerusLengthScale = 1.08f;
    edited.skeletal.tibiaLengthScale = 0.94f;
    edited.skeletal.asymmetry = 0.5f;
    edited.skeletal.ageYears = 72.0f;
    edited.dental.thirdMolarsPresent = false;
    edited.dental.archWidthScale = 1.1f;
    edited.dental.toothSizeScale = 0.9f;
    edited.dental.overjetMm = 3.5f;
    edited.dental.overbiteMm = 3.0f;
    edited.dental.visibleTeethMask &= ~(1u << static_cast<uint32_t>(
        DentalToothId::UpperLeftFirstMolar));
    check(edited.validate(&error), "edited morphology/dental profile validates");
    CharacterAnatomyProfile editedRound;
    check(editedRound.fromJson(edited.toJson(), &error) &&
              editedRound.skeletal.sameAs(edited.skeletal) &&
              editedRound.dental.thirdMolarsPresent == false &&
              editedRound.dental.visibleTeethMask ==
                  edited.dental.visibleTeethMask &&
              editedRound.contentHash() == edited.contentHash(),
          "edited profile serialization round-trip and hash");
    check(!edited.dental.toothVisible(DentalToothId::UpperLeftFirstMolar) &&
              !edited.dental.toothVisible(DentalToothId::UpperRightThirdMolar) &&
              edited.dental.toothVisible(DentalToothId::UpperRightFirstMolar),
          "dental visibility mask and third molar absence suppress teeth");
    CharacterAnatomyProfile bad = base;
    bad.skeletal.robusticity = 4.0f;
    check(!bad.validate(), "out-of-range skeletal morphology rejected");
    bad = base;
    bad.dental.archWidthScale = 3.0f;
    check(!bad.validate(), "out-of-range dental profile rejected");
    check(base.skeletal.sameAs(base.skeletal) &&
              !base.skeletal.sameAs(male.skeletal),
          "skeletal morphology identity comparison");
}

void testSkeletonInventoryAndMorphology() {
    CharacterAnatomyProfile male = profileFor(SkeletalProfilePreset::Male);
    CharacterAnatomyProfile female = profileFor(SkeletalProfilePreset::Female);
    CharacterAnatomyProfile neutral = CharacterAnatomyProfile::defaultHuman();
    CharacterSkeleton sk = skeletonFor(neutral);
    CharacterSkeleton skMale = skeletonFor(male);
    CharacterSkeleton skFemale = skeletonFor(female);
    check(sk.boneCount() == kCharacterBoneCount &&
              kCharacterBoneCount == 237 && kCharacterLegacyBoneCount == 18,
          "skeleton preserves 18 legacy bones and appends complete 237-id "
          "anatomical inventory");
    check(static_cast<uint32_t>(CharacterBoneId::LeftShoulder) == 6 &&
              static_cast<uint32_t>(CharacterBoneId::RightAnkle) == 17 &&
              static_cast<uint32_t>(CharacterBoneId::Count) == 237,
          "legacy bone enum values unchanged and appended count stable");
    bool treeValid = true;
    std::set<std::string> keys;
    for (size_t i = 0; i < sk.boneCount(); ++i) {
        const SkeletonBone& b = sk.boneAt(i);
        if (static_cast<size_t>(b.id) != i) treeValid = false;
        if (b.parent < 0) {
            if (b.id != CharacterBoneId::Root) treeValid = false;
        } else if (b.parent >= static_cast<int>(i)) {
            treeValid = false;
        }
        if (!finiteVec3(b.restLocalTranslation) ||
            !std::isfinite(b.restLocalRotation.w))
            treeValid = false;
        keys.insert(characterBoneKey(b.id));
    }
    check(treeValid && keys.size() == kCharacterBoneCount,
          "skeleton parent indices form a strict topological tree and keys are "
          "unique");
    auto parentIs = [&](const CharacterSkeleton& s, CharacterBoneId child,
                        CharacterBoneId parent) {
        const SkeletonBone* b = s.bone(child);
        const SkeletonBone* p = s.bone(parent);
        return b && p && b->parent == s.indexOf(parent) &&
               s.boneAt(static_cast<size_t>(b->parent)).id == parent;
    };
    check(parentIs(sk, CharacterBoneId::Cervical4, CharacterBoneId::Cervical3) &&
              parentIs(sk, CharacterBoneId::Cervical7, CharacterBoneId::Cervical6) &&
              parentIs(sk, CharacterBoneId::Thoracic12, CharacterBoneId::Thoracic11) &&
              parentIs(sk, CharacterBoneId::Lumbar5, CharacterBoneId::Lumbar4) &&
              parentIs(sk, CharacterBoneId::Coccyx, CharacterBoneId::Sacrum) &&
              parentIs(sk, CharacterBoneId::LeftRib7, CharacterBoneId::Thoracic7) &&
              parentIs(sk, CharacterBoneId::RightRib12, CharacterBoneId::Thoracic12) &&
              parentIs(sk, CharacterBoneId::LeftParietal, CharacterBoneId::Skull) &&
              parentIs(sk, CharacterBoneId::LeftMalleus, CharacterBoneId::LeftTemporal) &&
              parentIs(sk, CharacterBoneId::LeftIlium, CharacterBoneId::Pelvis) &&
              parentIs(sk, CharacterBoneId::LeftHamate, CharacterBoneId::LeftCarpals) &&
              parentIs(sk, CharacterBoneId::LeftTalus, CharacterBoneId::LeftTarsals) &&
              parentIs(sk, CharacterBoneId::LeftThumbDistal, CharacterBoneId::LeftThumbProximal),
          "complete appended axial/rib/cranial/pelvic/hand/foot hierarchy");
    check(sk.bone(CharacterBoneId::Cervical4)->joint.type ==
              JointType::Vertebral &&
              sk.bone(CharacterBoneId::LeftRib1)->joint.type ==
                  JointType::Gliding &&
              sk.bone(CharacterBoneId::Mandible)->joint.type ==
                  JointType::Hinge &&
              sk.bone(CharacterBoneId::LeftScaphoid)->joint.type ==
                  JointType::Condyloid,
          "appended anatomical bones carry appropriate joint taxonomy");
    // Bone predicate coverage for appended identifiers.
    check(characterBoneIsLeft(CharacterBoneId::LeftRib1),
          "predicate LeftRib1 isLeft");
    check(characterBoneIsLeft(CharacterBoneId::LeftTalus),
          "predicate LeftTalus isLeft");
    check(characterBoneIsLeft(CharacterBoneId::LeftMalleus),
          "predicate LeftMalleus isLeft");
    check(!characterBoneIsLeft(CharacterBoneId::RightRib1) &&
              !characterBoneIsLeft(CharacterBoneId::Frontal) &&
              !characterBoneIsFinger(CharacterBoneId::LeftRib1) &&
              !characterBoneIsToe(CharacterBoneId::Coccyx),
          "appended bone negative side/digit predicates");
    check(characterRegionForBone(CharacterBoneId::LeftRib5) ==
              CharacterRegion::Thorax &&
              characterRegionForBone(CharacterBoneId::LeftTalus) ==
                  CharacterRegion::LeftFoot &&
              characterRegionForBone(CharacterBoneId::LeftMalleus) ==
                  CharacterRegion::Head,
          "appended bone region mapping");
    for (size_t i = 0; i < kCharacterBoneCount; ++i) {
        CharacterBoneId parsed = CharacterBoneId::Root;
        const auto b = static_cast<CharacterBoneId>(i);
        check(characterBoneFromKey(characterBoneKey(b), parsed) &&
                  parsed == b &&
                  std::string(characterBoneDisplayName(b)) != "Unknown",
              "stable key/display round-trip: " +
                  std::string(characterBoneKey(b)));
    }

    // Morphology calibrated skeleton positions.
    const float shoulderMale = std::abs(
        skMale.restWorld()[static_cast<size_t>(CharacterBoneId::LeftShoulder)][3].x -
        skMale.restWorld()[static_cast<size_t>(CharacterBoneId::RightShoulder)][3].x);
    const float shoulderFemale = std::abs(
        skFemale.restWorld()[static_cast<size_t>(CharacterBoneId::LeftShoulder)][3].x -
        skFemale.restWorld()[static_cast<size_t>(CharacterBoneId::RightShoulder)][3].x);
    check(shoulderMale > shoulderFemale &&
              nearf(shoulderMale, male.skeletal.shoulderJointWidthM(1.76f),
                    0.002f) &&
              nearf(shoulderFemale,
                    female.skeletal.shoulderJointWidthM(1.62f), 0.002f),
          "skeleton shoulder breadth follows centralized profile metric (m " +
              std::to_string(shoulderMale) + " vs " +
              std::to_string(male.skeletal.shoulderJointWidthM(1.76f)) +
              ", f " + std::to_string(shoulderFemale) + " vs " +
              std::to_string(female.skeletal.shoulderJointWidthM(1.62f)) + ")");
    const auto restM = skMale.restWorld();
    const auto restF = skFemale.restWorld();
    (void)restF;
    const float hipSpacingM = std::abs(
        restM[static_cast<size_t>(CharacterBoneId::LeftHip)][3].x -
        restM[static_cast<size_t>(CharacterBoneId::RightHip)][3].x);
    const float hipSpacingF = std::abs(
        restF[static_cast<size_t>(CharacterBoneId::LeftHip)][3].x -
        restF[static_cast<size_t>(CharacterBoneId::RightHip)][3].x);
    check(nearf(hipSpacingM, male.skeletal.acetabularSpacingM(1.76f), 0.002f) &&
              nearf(hipSpacingF, female.skeletal.acetabularSpacingM(1.62f),
                    0.002f),
          "skeleton hip joint spacing follows centralized acetabular metric");
    const float humMale = std::abs(
        restM[static_cast<size_t>(CharacterBoneId::LeftShoulder)][3].y -
        restM[static_cast<size_t>(CharacterBoneId::LeftElbow)][3].y);
    const float humFemale = std::abs(
        restF[static_cast<size_t>(CharacterBoneId::LeftShoulder)][3].y -
        restF[static_cast<size_t>(CharacterBoneId::LeftElbow)][3].y);
    check(nearf(humMale, male.skeletal.humerusLengthM(1.76f), 0.003f) &&
              nearf(humFemale, female.skeletal.humerusLengthM(1.62f), 0.003f),
          "skeleton limb segments follow centralized length metrics");
    // Neutral rest spine curvature and ordering.
    bool spineOrdered = true;
    float c7y = 0.0f, t1y = 0.0f, l5y = 0.0f;
    for (CharacterBoneId b : {CharacterBoneId::Cervical1,
                              CharacterBoneId::Cervical2,
                              CharacterBoneId::Cervical3,
                              CharacterBoneId::Cervical4,
                              CharacterBoneId::Cervical5,
                              CharacterBoneId::Cervical6,
                              CharacterBoneId::Cervical7,
                              CharacterBoneId::Thoracic1,
                              CharacterBoneId::Thoracic2,
                              CharacterBoneId::Thoracic3,
                              CharacterBoneId::Thoracic4,
                              CharacterBoneId::Thoracic5,
                              CharacterBoneId::Thoracic6,
                              CharacterBoneId::Thoracic7,
                              CharacterBoneId::Thoracic8,
                              CharacterBoneId::Thoracic9,
                              CharacterBoneId::Thoracic10,
                              CharacterBoneId::Thoracic11,
                              CharacterBoneId::Thoracic12,
                              CharacterBoneId::Lumbar1,
                              CharacterBoneId::Lumbar2,
                              CharacterBoneId::Lumbar3,
                              CharacterBoneId::Lumbar4,
                              CharacterBoneId::Lumbar5}) {
        static CharacterBoneId prev = CharacterBoneId::Root;
        const float y = sk.restWorld()[static_cast<size_t>(b)][3].y;
        if (b == CharacterBoneId::Cervical1) {
            prev = b;
            continue;
        }
        if (y >= sk.restWorld()[static_cast<size_t>(prev)][3].y)
            spineOrdered = false;
        prev = b;
        if (b == CharacterBoneId::Cervical7) c7y = y;
        if (b == CharacterBoneId::Thoracic1) t1y = y;
        if (b == CharacterBoneId::Lumbar5) l5y = y;
        if (b == CharacterBoneId::Cervical7) prev = b;
            (void)c7y;
        (void)t1y;
        (void)l5y;
    }
    check(spineOrdered, "vertebral column ordered C1 (superior) to L5 (inferior)");
    const auto sp = sk.restWorld();
    const float cervZ = sp[static_cast<size_t>(CharacterBoneId::Cervical4)][3].z;
    const float thorZ = sp[static_cast<size_t>(CharacterBoneId::Thoracic6)][3].z;
    const float lumbZ = sp[static_cast<size_t>(CharacterBoneId::Lumbar3)][3].z;
    check(cervZ > thorZ && lumbZ > thorZ,
          "neutral spine encodes cervical/lumbar lordosis vs thoracic kyphosis "
          "(z: cervical " + std::to_string(cervZ) + ", thoracic " +
              std::to_string(thorZ) + ", lumbar " + std::to_string(lumbZ) + ")");
    // Pose propagation through appended hierarchy.
    SkeletonPose pose;
    pose.localRotations[static_cast<size_t>(CharacterBoneId::Lumbar4)] =
        glm::angleAxis(glm::radians(8.0f), glm::vec3(1.0f, 0.0f, 0.0f));
    const auto posed = sk.evaluateWorld(pose);
    check(glm::length(sk.boneWorldPosition(posed, CharacterBoneId::Lumbar5) -
                      sk.boneWorldPosition(sp, CharacterBoneId::Lumbar5)) > 0.002f &&
              glm::length(sk.boneWorldPosition(posed, CharacterBoneId::Head) -
                          sk.boneWorldPosition(sp, CharacterBoneId::Head)) < 1.0e-5f,
          "appended lumbar hierarchy propagates pose to L5 without moving head");
    SkeletonPose spinePose;
    spinePose.localRotations[static_cast<size_t>(CharacterBoneId::Spine)] =
        glm::angleAxis(glm::radians(10.0f), glm::vec3(1.0f, 0.0f, 0.0f));
    const auto spineWorld = sk.evaluateWorld(spinePose);
    check(glm::length(sk.boneWorldPosition(spineWorld, CharacterBoneId::Head) -
                      sk.boneWorldPosition(sp, CharacterBoneId::Head)) > 0.03f &&
              glm::length(sk.boneWorldPosition(spineWorld,
                                               CharacterBoneId::Thoracic8) -
                          sk.boneWorldPosition(sp, CharacterBoneId::Thoracic8)) >
                  0.02f,
          "spine hierarchy propagates through appended thoracic column to head");
    // Landmarks follow morphology.
    const auto landmarksM =
        AnatomicalLandmarkCatalogue::createDefaultHuman(skMale);
    const auto lmRestM = skMale.restWorld();
    const auto lmRestF = skFemale.restWorld();
    auto lmWorld = [](const AnatomicalLandmark* l, const auto& world) {
        return glm::vec3(world[static_cast<size_t>(l->bone)] *
                         glm::vec4(l->localPosition, 1.0f));
    };
    const AnatomicalLandmark* hipL =
        AnatomicalLandmarkCatalogue::find(landmarksM, "landmark.hip.left");
    check(hipL != nullptr &&
              nearf(lmWorld(hipL, lmRestM).x,
                    std::abs(restM[static_cast<size_t>(CharacterBoneId::LeftHip)][3].x),
                    0.005f),
          "landmark catalogue follows morphed skeleton hip frame");
    (void)lmRestF;
}

void testCompleteSkeletalGeometry() {
    CharacterAnatomyProfile neutral = CharacterAnatomyProfile::defaultHuman();
    CharacterAnatomyProfile male = profileFor(SkeletalProfilePreset::Male);
    CharacterAnatomyProfile female = profileFor(SkeletalProfilePreset::Female);
    CharacterSkeleton sk = skeletonFor(neutral);
    CharacterSkeleton skMale = skeletonFor(male);
    CharacterSkeleton skFemale = skeletonFor(female);
    const auto bones = CharacterSkeletalGeometry::build(sk, neutral);
    const auto bonesMale = CharacterSkeletalGeometry::build(skMale, male);
    const auto bonesFemale = CharacterSkeletalGeometry::build(skFemale, female);
    bool allFinite = true;
    std::array<bool, kCharacterBoneCount> covered{};
    for (const CharacterPrimitive& p : bones) {
        if (!finitePrimitive(p)) allFinite = false;
        if (p.layer == AnatomicalLayer::Bone)
            covered[static_cast<size_t>(p.bone)] = true;
    }
    bool allCovered = true;
    std::string missing;
    for (size_t i = 0; i < kCharacterBoneCount; ++i) {
        if (!covered[i]) {
            allCovered = false;
            if (missing.empty()) missing = characterBoneKey(
                static_cast<CharacterBoneId>(i));
        }
    }
    check(allFinite, "complete skeletal geometry finite");
    check(allCovered,
          "every stable bone has bone-layer geometry (missing: " + missing + ")");

    // Skull/cranial/vault geometry measurements.
    const CharacterSkullFrame frame = CharacterSkullFrame::derive(sk, neutral);
    const Bounds vault = boundsOf(bones, [](const CharacterPrimitive& p) {
        return p.layer == AnatomicalLayer::Bone &&
               isCranialVaultBone(p.bone);
    });
    const glm::vec3 vaultSize = vault.size();
    const glm::vec3 neuro = neutral.skeletal.neurocraniumDimensionsM(1.75f);
    const glm::vec3 extHead = neutral.skeletal.externalHeadDimensionsM(1.75f);
    check(vault.any && vaultSize.x > neuro.x * 0.85f &&
              vaultSize.x < extHead.x * 1.12f &&
              vaultSize.y > neuro.y * 0.95f &&
              vaultSize.y < extHead.y * 0.85f &&
              vaultSize.z > neuro.z * 0.85f &&
              vaultSize.z < extHead.z * 1.12f,
          "cranial vault geometry proportions fit neurocranium/external head "
          "metrics (measured " + std::to_string(vaultSize.x) + " x " +
              std::to_string(vaultSize.y) + " x " +
              std::to_string(vaultSize.z) + ", neuro " +
              std::to_string(neuro.x) + " x " + std::to_string(neuro.y) +
              " x " + std::to_string(neuro.z) + ")");
    for (CharacterBoneId b : {CharacterBoneId::Frontal,
                              CharacterBoneId::LeftParietal,
                              CharacterBoneId::RightParietal,
                              CharacterBoneId::Occipital,
                              CharacterBoneId::LeftTemporal,
                              CharacterBoneId::RightTemporal,
                              CharacterBoneId::Sphenoid,
                              CharacterBoneId::Ethmoid,
                              CharacterBoneId::LeftZygomatic,
                              CharacterBoneId::RightZygomatic,
                              CharacterBoneId::LeftMaxilla,
                              CharacterBoneId::RightMaxilla,
                              CharacterBoneId::LeftNasal,
                              CharacterBoneId::RightNasal,
                              CharacterBoneId::LeftLacrimal,
                              CharacterBoneId::RightLacrimal,
                              CharacterBoneId::LeftPalatine,
                              CharacterBoneId::RightPalatine,
                              CharacterBoneId::LeftInferiorNasalConcha,
                              CharacterBoneId::RightInferiorNasalConcha,
                              CharacterBoneId::Vomer, CharacterBoneId::Mandible,
                              CharacterBoneId::Hyoid,
                              CharacterBoneId::LeftMalleus,
                              CharacterBoneId::LeftIncus,
                              CharacterBoneId::LeftStapes,
                              CharacterBoneId::RightMalleus,
                              CharacterBoneId::RightIncus,
                              CharacterBoneId::RightStapes}) {
        const int n = countWhere(bones, [&](const CharacterPrimitive& p) {
            return p.layer == AnatomicalLayer::Bone && p.bone == b;
        });
        check(n > 0, std::string("individual skull/face bone geometry: ") +
                         characterBoneKey(b));
    }
    const Bounds mandible = boundsOf(bones, [](const CharacterPrimitive& p) {
        return p.bone == CharacterBoneId::Mandible &&
               p.layer == AnatomicalLayer::Bone;
    });
    check(mandible.any && mandible.mx.y > frame.mandiblePivot.y - 0.01f &&
              mandible.mn.y < frame.chin.y &&
              mandible.mx.z > frame.chin.z - 0.02f,
          "mandible geometry spans TMJ pivot to chin");
    const Bounds orbitL = boundsOf(bones, [](const CharacterPrimitive& p) {
        return (p.bone == CharacterBoneId::Frontal ||
                p.bone == CharacterBoneId::LeftZygomatic ||
                p.bone == CharacterBoneId::LeftMaxilla ||
                p.bone == CharacterBoneId::Sphenoid) &&
               p.layer == AnatomicalLayer::Bone && p.center.x > 0.0f &&
               p.center.z > 0.03f;
    });
    check(orbitL.any && orbitL.mx.x > frame.orbitCenterLeft.x &&
              orbitL.mn.y < frame.orbitCenterLeft.y &&
              orbitL.mx.y > frame.orbitCenterLeft.y,
          "left orbital region framed by frontal/zygomatic/maxilla/sphenoid "
          "bones");

    // Vertebral column, discs and sacrum/coccyx.
    std::array<bool, kCharacterBoneCount> vertebrae{};
    for (const CharacterPrimitive& p : bones)
        if (p.layer == AnatomicalLayer::Bone && isVertebraBone(p.bone))
            vertebrae[static_cast<size_t>(p.bone)] = true;
    int vertebraCount = 0;
    for (CharacterBoneId b : {CharacterBoneId::Cervical1,
                              CharacterBoneId::Cervical2,
                              CharacterBoneId::Cervical3,
                              CharacterBoneId::Cervical4,
                              CharacterBoneId::Cervical5,
                              CharacterBoneId::Cervical6,
                              CharacterBoneId::Cervical7,
                              CharacterBoneId::Thoracic1,
                              CharacterBoneId::Thoracic2,
                              CharacterBoneId::Thoracic3,
                              CharacterBoneId::Thoracic4,
                              CharacterBoneId::Thoracic5,
                              CharacterBoneId::Thoracic6,
                              CharacterBoneId::Thoracic7,
                              CharacterBoneId::Thoracic8,
                              CharacterBoneId::Thoracic9,
                              CharacterBoneId::Thoracic10,
                              CharacterBoneId::Thoracic11,
                              CharacterBoneId::Thoracic12,
                              CharacterBoneId::Lumbar1,
                              CharacterBoneId::Lumbar2,
                              CharacterBoneId::Lumbar3,
                              CharacterBoneId::Lumbar4,
                              CharacterBoneId::Lumbar5,
                              CharacterBoneId::Sacrum,
                              CharacterBoneId::Coccyx}) {
        if (vertebrae[static_cast<size_t>(b)]) ++vertebraCount;
    }
    check(vertebraCount == 26,
          "complete vertebral column carries 7 cervical + 12 thoracic + 5 "
          "lumbar + sacrum + coccyx bone geometry (count " +
              std::to_string(vertebraCount) + ")");
    const int nucleusCount = countWhere(bones, [](const CharacterPrimitive& p) {
        return p.style == CharacterMaterialStyle::NucleusPulposus &&
               p.layer == AnatomicalLayer::Bone;
    });
    check(nucleusCount == 23,
          "23 intervertebral discs include annulus + nucleus pulposus from "
          "C2-C3 through L5-S1 (count " + std::to_string(nucleusCount) + ")");
    check(countWhere(bones, [](const CharacterPrimitive& p) {
              return p.style == CharacterMaterialStyle::NucleusPulposus &&
                     p.bone == CharacterBoneId::Cervical1;
          }) == 0,
          "no intervertebral disc at atlanto-occipital/atlanto-axial joint");
    const Bounds sacrum = boundsOf(bones, [](const CharacterPrimitive& p) {
        return p.bone == CharacterBoneId::Sacrum &&
               p.layer == AnatomicalLayer::Bone && !p.subtractive;
    });
    check(sacrum.any && sacrum.mx.x - sacrum.mn.x > 0.07f &&
              sacrum.mx.y - sacrum.mn.y > 0.07f &&
              sacrum.mn.z < frame.center.z,
          "sacrum geometry carries width/length/promontory/alar extent");
    const Bounds coccyx = boundsOf(bones, [](const CharacterPrimitive& p) {
        return p.bone == CharacterBoneId::Coccyx;
    });
    check(coccyx.any && coccyx.center().y < sacrum.mn.y + 0.03f,
          "coccyx descends inferiorly from sacral apex");

    // Rib cage: 24 individual ribs, costal cartilages, floating ribs, sternum.
    bool allRibs = true;
    for (int side = 0; side < 2; ++side)
        for (int i = 0; i < 12; ++i) {
            const auto b = static_cast<CharacterBoneId>(
                (side == 0 ? static_cast<uint32_t>(CharacterBoneId::LeftRib1)
                           : static_cast<uint32_t>(CharacterBoneId::RightRib1)) +
                static_cast<uint32_t>(i));
            if (countWhere(bones, [&](const CharacterPrimitive& p) {
                    return p.bone == b && p.layer == AnatomicalLayer::Bone;
                }) == 0)
                allRibs = false;
        }
    check(allRibs, "all 24 individual ribs carry bone geometry");
    const int costalCartilages = countWhere(bones, [](const CharacterPrimitive& p) {
        return p.style == CharacterMaterialStyle::Cartilage &&
               p.layer == AnatomicalLayer::Bone && isRibBone(p.bone) &&
               p.style == CharacterMaterialStyle::Cartilage &&
               (p.bone != CharacterBoneId::LeftRibsUpper &&
                p.bone != CharacterBoneId::LeftRibsLower &&
                p.bone != CharacterBoneId::RightRibsUpper &&
                p.bone != CharacterBoneId::RightRibsLower);
    });
    check(costalCartilages >= 20,
          "separate costal cartilages modeled for true/false ribs (" +
              std::to_string(costalCartilages) + ")");
    check(countWhere(bones, [](const CharacterPrimitive& p) {
              return p.style == CharacterMaterialStyle::Cartilage &&
                     (p.bone == CharacterBoneId::LeftRib11 ||
                      p.bone == CharacterBoneId::LeftRib12 ||
                      p.bone == CharacterBoneId::RightRib11 ||
                      p.bone == CharacterBoneId::RightRib12);
          }) == 0,
          "floating ribs 11-12 have no costal cartilage/sternal attachment");
    const CharacterBoneId thoracicIds[12] = {
        CharacterBoneId::Thoracic1, CharacterBoneId::Thoracic2,
        CharacterBoneId::Thoracic3, CharacterBoneId::Thoracic4,
        CharacterBoneId::Thoracic5, CharacterBoneId::Thoracic6,
        CharacterBoneId::Thoracic7, CharacterBoneId::Thoracic8,
        CharacterBoneId::Thoracic9, CharacterBoneId::Thoracic10,
        CharacterBoneId::Thoracic11, CharacterBoneId::Thoracic12};
    for (int i = 0; i < 12; ++i) {
        const auto left = static_cast<CharacterBoneId>(
            static_cast<uint32_t>(CharacterBoneId::LeftRib1) + i);
        const auto right = static_cast<CharacterBoneId>(
            static_cast<uint32_t>(CharacterBoneId::RightRib1) + i);
        const auto vert = thoracicIds[i];
        const glm::vec3 vp = glm::vec3(
            sk.restWorld()[static_cast<size_t>(vert)][3]);
        const glm::vec3 hp = glm::vec3(
            sk.restWorld()[static_cast<size_t>(left)][3]);
        const glm::vec3 rp = glm::vec3(
            sk.restWorld()[static_cast<size_t>(right)][3]);
        if (glm::length(hp - (vp + glm::vec3(0.022f, -0.006f, -0.020f))) >
                0.08f ||
            glm::length(rp - glm::vec3(-hp.x, hp.y, hp.z)) > 0.02f)
            check(false, "rib articulation alignment level " +
                             std::to_string(i + 1));
    }
    const Bounds sternum = boundsOf(bones, [](const CharacterPrimitive& p) {
        return p.bone == CharacterBoneId::Sternum &&
               p.layer == AnatomicalLayer::Bone;
    });
    check(sternum.any && sternum.mx.y - sternum.mn.y > 0.12f &&
              sternum.mx.z > 0.085f && sternum.mn.x < -0.015f,
          "sternum spans manubrium/body/xiphoid with width/depth");
    const Bounds ribCage = boundsOf(bones, [](const CharacterPrimitive& p) {
        return p.layer == AnatomicalLayer::Bone && isRibBone(p.bone) &&
               (p.bone >= CharacterBoneId::LeftRib1 &&
                p.bone <= CharacterBoneId::RightRib12);
    });
    const float thorW = neutral.skeletal.thoracicWidthM(1.75f);
    check(ribCage.any && ribCage.size().x > thorW * 0.75f &&
              ribCage.size().x < thorW * 1.25f && ribCage.size().y > 0.20f,
          "rib cage lateral/vertical dimensions follow thoracic profile");

    // Shoulder girdle structural alignment.
    for (int side = 0; side < 2; ++side) {
        const bool left = side == 0;
        const auto scap = left ? CharacterBoneId::LeftScapula
                               : CharacterBoneId::RightScapula;
        const auto clav = left ? CharacterBoneId::LeftClavicle
                               : CharacterBoneId::RightClavicle;
        const auto hum = left ? CharacterBoneId::LeftHumerus
                              : CharacterBoneId::RightHumerus;
        const auto shoulder = left ? CharacterBoneId::LeftShoulder
                                   : CharacterBoneId::RightShoulder;
        const glm::vec3 sj = glm::vec3(
            sk.restWorld()[static_cast<size_t>(shoulder)][3]);
        const Bounds hb = boundsOf(bones, [&](const CharacterPrimitive& p) {
            return p.bone == hum && p.layer == AnatomicalLayer::Bone;
        });
        const Bounds sb = boundsOf(bones, [&](const CharacterPrimitive& p) {
            return p.bone == scap && p.layer == AnatomicalLayer::Bone;
        });
        const Bounds cb = boundsOf(bones, [&](const CharacterPrimitive& p) {
            return p.bone == clav && p.layer == AnatomicalLayer::Bone;
        });
        check(hb.any && sb.any && cb.any &&
                  hb.mn.y < sj.y - 0.02f &&
                  std::abs(hb.center().x - sj.x) < 0.03f &&
                  sb.center().z < -0.03f &&
                  cb.size().x > 0.10f,
              std::string(left ? "left" : "right") +
                  " shoulder girdle has humeral head at glenohumeral joint, "
                  "posterior scapula and spanning clavicle");
    }
    auto humerusMaxRadius = [&](const std::vector<CharacterPrimitive>& list,
                                CharacterBoneId bone) {
        float r = 0.0f;
        for (const CharacterPrimitive& p : list) {
            if (p.bone != bone || p.layer != AnatomicalLayer::Bone) continue;
            r = std::max(r, std::max(p.radii.x, p.radii.y));
        }
        return r;
    };
    check(humerusMaxRadius(bonesMale, CharacterBoneId::LeftHumerus) >
              humerusMaxRadius(bonesFemale, CharacterBoneId::LeftHumerus) * 1.05f,
          "male bone robusticity produces thicker humeral geometry than female");

    // Pelvis morphology differences (measured from geometry + profile).
    auto pelvisBounds = [&](const std::vector<CharacterPrimitive>& list,
                            CharacterBoneId b) {
        return boundsOf(list, [&](const CharacterPrimitive& p) {
            return p.bone == b && p.layer == AnatomicalLayer::Bone;
        });
    };
    const Bounds iliumM = pelvisBounds(bonesMale, CharacterBoneId::LeftIlium);
    const Bounds iliumF = pelvisBounds(bonesFemale, CharacterBoneId::LeftIlium);
    const Bounds ischM = pelvisBounds(bonesMale, CharacterBoneId::RightIschium);
    const Bounds ischF = pelvisBounds(bonesFemale, CharacterBoneId::RightIschium);
    const Bounds sacM = pelvisBounds(bonesMale, CharacterBoneId::Sacrum);
    const Bounds sacF = pelvisBounds(bonesFemale, CharacterBoneId::Sacrum);
    check(iliumF.any && iliumM.any && ischM.any && ischF.any &&
              sacM.any && sacF.any,
          "male/female pelvis component geometry present");
    auto pelvisCheck = [&](const CharacterAnatomyProfile& p,
                           const CharacterSkeleton& s,
                           const std::vector<CharacterPrimitive>& list,
                           const Bounds& ilium, const Bounds& isch,
                           const Bounds& sac, const char* label) {
        const glm::vec3 in = {p.skeletal.pelvicInletTransverseM(
                                  p.proportions.height),
                              p.skeletal.pelvicInletApM(p.proportions.height),
                              0.0f};
        (void)s;
        check(in.x > 0.09f && in.y > 0.08f && isch.size().x > 0.02f &&
                  sac.size().x > 0.05f &&
                  ilium.size().x > 0.035f && ilium.size().y > 0.06f,
              std::string(label) +
                  " pelvis inlet/ischium/sacrum/ilium measured extents valid "
                  "(isch " + std::to_string(isch.size().x) + ", sac " +
                  std::to_string(sac.size().x) + ", ilium " +
                  std::to_string(ilium.size().x) + "x" +
                  std::to_string(ilium.size().y) + ")");
    };
    pelvisCheck(male, skMale, bonesMale, iliumM, ischM, sacM, "male");
    pelvisCheck(female, skFemale, bonesFemale, iliumF, ischF, sacF, "female");
    check(female.skeletal.ischialTuberositySpacingM(female.proportions.height) >
              male.skeletal.ischialTuberositySpacingM(male.proportions.height) &&
              female.skeletal.sacrumWidthM(female.proportions.height) >
                  male.skeletal.sacrumWidthM(male.proportions.height) * 1.03f &&
              sacF.size().x > sacM.size().x &&
              iliumF.size().x > iliumM.size().x * 0.98f &&
              female.skeletal.iliacFlareDeg > male.skeletal.iliacFlareDeg,
          "female pelvis shows wider ischial spacing, sacrum and iliac flare "
          "geometry than male at reference statures (sac " +
              std::to_string(sacM.size().x) + "/" +
              std::to_string(sacF.size().x) + " ilium " +
              std::to_string(iliumM.size().x) + "/" +
              std::to_string(iliumF.size().x) + " isch " +
              std::to_string(male.skeletal.ischialTuberositySpacingM(1.76f)) +
              "/" +
              std::to_string(female.skeletal.ischialTuberositySpacingM(1.62f)) +
              ")");

    // Long bones and hands/feet completeness.
    for (CharacterBoneId b : {CharacterBoneId::LeftHumerus,
                              CharacterBoneId::RightHumerus,
                              CharacterBoneId::LeftRadius,
                              CharacterBoneId::RightRadius,
                              CharacterBoneId::LeftUlna,
                              CharacterBoneId::RightUlna,
                              CharacterBoneId::LeftFemur,
                              CharacterBoneId::RightFemur,
                              CharacterBoneId::LeftPatella,
                              CharacterBoneId::RightPatella,
                              CharacterBoneId::LeftTibia,
                              CharacterBoneId::RightTibia,
                              CharacterBoneId::LeftFibula,
                              CharacterBoneId::RightFibula,
                              CharacterBoneId::LeftScaphoid,
                              CharacterBoneId::LeftLunate,
                              CharacterBoneId::LeftTriquetrum,
                              CharacterBoneId::LeftPisiform,
                              CharacterBoneId::LeftTrapezium,
                              CharacterBoneId::LeftTrapezoid,
                              CharacterBoneId::LeftCapitate,
                              CharacterBoneId::LeftHamate,
                              CharacterBoneId::RightScaphoid,
                              CharacterBoneId::RightHamate,
                              CharacterBoneId::LeftTalus,
                              CharacterBoneId::LeftCalcaneus,
                              CharacterBoneId::LeftNavicular,
                              CharacterBoneId::LeftCuboid,
                              CharacterBoneId::LeftMedialCuneiform,
                              CharacterBoneId::LeftIntermediateCuneiform,
                              CharacterBoneId::LeftLateralCuneiform,
                              CharacterBoneId::RightTalus,
                              CharacterBoneId::RightLateralCuneiform}) {
        check(countWhere(bones, [&](const CharacterPrimitive& p) {
                  return p.bone == b && p.layer == AnatomicalLayer::Bone;
              }) > 0,
              std::string("individual bone geometry present: ") +
                  characterBoneKey(b));
    }
    // Humerus geometry reaches from proximal head to distal condyles.
    const Bounds humerusL = boundsOf(bones, [](const CharacterPrimitive& p) {
        return p.bone == CharacterBoneId::LeftHumerus &&
               p.layer == AnatomicalLayer::Bone;
    });
    const float shoulderElbow =
        std::abs(glm::vec3(sk.restWorld()[static_cast<size_t>(
                    CharacterBoneId::LeftShoulder)][3]).y -
                 glm::vec3(sk.restWorld()[static_cast<size_t>(
                    CharacterBoneId::LeftElbow)][3]).y);
    check(humerusL.any && humerusL.size().y > shoulderElbow * 0.80f &&
              humerusL.size().y < shoulderElbow * 1.30f,
          "humerus geometry length approximates shoulder-elbow segment");
    // Thumb has 2 phalanges, other digits 3; feet have 7 tarsals each.
    check(characterBoneIsFinger(CharacterBoneId::LeftThumbProximal) &&
              characterBoneIsFinger(CharacterBoneId::LeftThumbDistal) &&
              countWhere(bones, [](const CharacterPrimitive& p) {
                  return p.bone == CharacterBoneId::LeftMetacarpal1;
              }) > 0 &&
              countWhere(bones, [](const CharacterPrimitive& p) {
                  return p.bone == CharacterBoneId::LeftHalluxDistal;
              }) > 0,
          "thumb/hallux two-phalanx chains and metacarpal/metatarsal geometry");
    // Muscle attachments follow morphed rest frames.
    CharacterSkeleton neutralSkeleton;
    const auto neutralRest = neutralSkeleton.restWorld();
    const auto muscleCatalogue = MuscleCatalogue::createDefaultHuman();
    check(muscleCatalogue.size() == 366,
          "muscle catalogue remains complete (366 muscles)");
    bool muscleRestFinite = true;
    for (const MuscleDefinition& m : muscleCatalogue) {
        if (m.restPath.size() < 2 || !finiteVec3(m.originLocal) ||
            !finiteVec3(m.insertionLocal))
            muscleRestFinite = false;
        const glm::vec3 o = glm::vec3(
            neutralRest[static_cast<size_t>(m.originBone)] *
            glm::vec4(m.originLocal, 1.0f));
        const glm::vec3 warped = male.skeletal.warpPoint(
            o, m.region, m.originBone, male.proportions.height);
        if (!finiteVec3(warped)) muscleRestFinite = false;
    }
    check(muscleRestFinite, "muscle attachment trajectories warp finitely");
    // Pose articulation: elbow flexion moves forearm geometry/humerus stays.
    CharacterAnatomyProfile poseProfile = neutral;
    auto restAll = CharacterAnatomyBuilder::buildAll(neutralSkeleton, poseProfile);
    SkeletonPose flex;
    flex.localRotations[static_cast<size_t>(CharacterBoneId::LeftElbow)] =
        glm::angleAxis(glm::radians(-70.0f), glm::vec3(1.0f, 0.0f, 0.0f));
    auto flexPrims = CharacterAnatomyBuilder::buildAll(neutralSkeleton,
                                                       poseProfile, flex);
    const Bounds humRest = boundsOf(restAll, [](const CharacterPrimitive& p) {
        return p.bone == CharacterBoneId::LeftHumerus &&
               p.layer == AnatomicalLayer::Bone;
    });
    const Bounds humFlex = boundsOf(flexPrims, [](const CharacterPrimitive& p) {
        return p.bone == CharacterBoneId::LeftHumerus &&
               p.layer == AnatomicalLayer::Bone;
    });
    const Bounds radRest = boundsOf(restAll, [](const CharacterPrimitive& p) {
        return (p.bone == CharacterBoneId::LeftRadius ||
                p.bone == CharacterBoneId::LeftUlna) &&
               p.layer == AnatomicalLayer::Bone;
    });
    const Bounds radFlex = boundsOf(flexPrims, [](const CharacterPrimitive& p) {
        return (p.bone == CharacterBoneId::LeftRadius ||
                p.bone == CharacterBoneId::LeftUlna) &&
               p.layer == AnatomicalLayer::Bone;
    });
    const bool upperSame = humRest.any && humFlex.any &&
        glm::length(humRest.center() - humFlex.center()) < 0.002f &&
        glm::length(humRest.size() - humFlex.size()) < 0.002f;
    const bool foreMoved = radRest.any && radFlex.any &&
        glm::length(radRest.center() - radFlex.center()) > 0.01f;
    check(upperSame && foreMoved,
          "elbow articulation preserves humerus while rotating radius/ulna/"
          "forearm geometry (upperSame " + std::to_string(upperSame) +
              ", foreMoved " + std::to_string(foreMoved) + ")");
}

void testDentitionSubsystem() {
    CharacterAnatomyProfile profile = CharacterAnatomyProfile::defaultHuman();
    CharacterSkeleton sk = skeletonFor(profile);
    auto layout = CharacterDentitionGeometry::layoutPermanent(sk, profile);
    check(layout.size() == 32 && kDentalToothCount == 32,
          "default permanent dentition carries all 32 teeth including third "
          "molars");
    int upper = 0, lower = 0, incisors = 0, canines = 0, premolars = 0,
        molars = 0;
    std::set<std::string> uniqueKeys;
    for (const CharacterToothPlacement& t : layout) {
        upper += t.upper ? 1 : 0;
        lower += t.upper ? 0 : 1;
        incisors += (t.type == DentalToothType::CentralIncisor ||
                     t.type == DentalToothType::LateralIncisor) ? 1 : 0;
        canines += t.type == DentalToothType::Canine ? 1 : 0;
        premolars += (t.type == DentalToothType::FirstPremolar ||
                      t.type == DentalToothType::SecondPremolar) ? 1 : 0;
        molars += (t.type == DentalToothType::FirstMolar ||
                   t.type == DentalToothType::SecondMolar ||
                   t.type == DentalToothType::ThirdMolar) ? 1 : 0;
        uniqueKeys.insert(dentalToothKey(t.id));
        check(finiteVec3(t.crownCenter) && finiteVec3(t.edgeCenter) &&
                  finiteVec3(t.rootApex) &&
                  t.rootApex.y != t.crownCenter.y &&
                  t.mesiodistalWidth > 0.004f &&
                  t.crownHeight > 0.005f && t.rootLength > 0.009f,
              std::string("tooth placement valid: ") +
                  dentalToothDisplayName(t.id));
    }
    check(upper == 16 && lower == 16 && incisors == 8 && canines == 4 &&
              premolars == 8 && molars == 12,
          "dental formula 2.1.2.3 x 4 quadrants (8 incisors, 4 canines, 8 "
          "premolars, 12 molars)");
    check(uniqueKeys.size() == 32 &&
              dentalToothFdiNumber(DentalToothId::UpperRightCentralIncisor) == 11 &&
              dentalToothFdiNumber(DentalToothId::LowerLeftThirdMolar) == 38 &&
              dentalToothFdiNumber(DentalToothId::LowerRightThirdMolar) == 48 &&
              dentalToothIsUpper(DentalToothId::UpperLeftCanine) &&
              dentalToothIsLeft(DentalToothId::LowerLeftFirstMolar) &&
              !dentalToothIsLeft(DentalToothId::LowerRightFirstMolar),
          "stable FDI-style tooth identifiers and quadrant metadata");
    for (size_t i = 0; i < kDentalToothCount; ++i) {
        DentalToothId parsed;
        const auto t = static_cast<DentalToothId>(i);
        check(dentalToothFromKey(dentalToothKey(t), parsed) && parsed == t,
              "tooth key round-trip");
    }

    const auto prims = CharacterDentitionGeometry::build(sk, profile);
    const int crownsUpper = countWhere(prims, [](const CharacterPrimitive& p) {
        return p.style == CharacterMaterialStyle::Teeth &&
               p.layer == AnatomicalLayer::TeethGums &&
               p.bone == CharacterBoneId::Skull;
    });
    const int crownsLower = countWhere(prims, [](const CharacterPrimitive& p) {
        return p.style == CharacterMaterialStyle::Teeth &&
               p.layer == AnatomicalLayer::TeethGums &&
               p.bone == CharacterBoneId::Mandible;
    });
    check(crownsUpper == 16 && crownsLower == 16,
          "16 maxillary + 16 mandibular individual crown primitives");
    check(countWhere(prims, [](const CharacterPrimitive& p) {
              return p.layer == AnatomicalLayer::DentalEnamel &&
                     p.style == CharacterMaterialStyle::DentalEnamel;
          }) == 60,
          "enamel cusp/incisal detail layer present per tooth class (60)");
    check(countWhere(prims, [](const CharacterPrimitive& p) {
              return p.layer == AnatomicalLayer::DentalDentin &&
                     p.style == CharacterMaterialStyle::DentalDentin;
          }) == 32,
          "dentin layer present for all 32 teeth");
    check(countWhere(prims, [](const CharacterPrimitive& p) {
              return p.layer == AnatomicalLayer::DentalPulp &&
                     p.style == CharacterMaterialStyle::DentalPulp;
          }) >= 32,
          "pulp chamber + root canal structures present");
    check(countWhere(prims, [](const CharacterPrimitive& p) {
              return p.layer == AnatomicalLayer::DentalCementum &&
                     p.style == CharacterMaterialStyle::DentalCementum;
          }) >= 32,
          "cementum root shells present");
    check(countWhere(prims, [](const CharacterPrimitive& p) {
              return p.layer == AnatomicalLayer::DentalLigament &&
                     p.style == CharacterMaterialStyle::PeriodontalLigament;
          }) >= 32,
          "periodontal ligament shells present");
    check(countWhere(prims, [](const CharacterPrimitive& p) {
              return p.style == CharacterMaterialStyle::Gums &&
                     !p.sweep.empty();
          }) == 2,
          "upper/lower gingival arches present");
    check(countWhere(prims, [](const CharacterPrimitive& p) {
              return p.style == CharacterMaterialStyle::AlveolarBone &&
                     p.layer == AnatomicalLayer::Bone;
          }) == 2,
          "upper/lower alveolar bone ridges present");

    // Distinct tooth type proportions and crown shapes.
    auto placementOf = [&](DentalToothId id) -> const CharacterToothPlacement* {
        for (const auto& t : layout)
            if (t.id == id) return &t;
        return nullptr;
    };
    const auto* cIncisor = placementOf(DentalToothId::UpperRightCentralIncisor);
    const auto* cCanine = placementOf(DentalToothId::UpperRightCanine);
    const auto* cPremolar = placementOf(DentalToothId::UpperRightFirstPremolar);
    const auto* cMolar = placementOf(DentalToothId::UpperRightFirstMolar);
    const auto* mIncisor = placementOf(DentalToothId::LowerRightCentralIncisor);
    const auto* mMolar = placementOf(DentalToothId::LowerRightFirstMolar);
    check(cIncisor && cCanine && cPremolar && cMolar && mIncisor && mMolar &&
              cCanine->rootLength > cIncisor->rootLength &&
              cMolar->mesiodistalWidth > cPremolar->mesiodistalWidth &&
              cPremolar->mesiodistalWidth > 0.0060f &&
              cMolar->buccolingualWidth >
                  cIncisor->buccolingualWidth * 1.30f &&
              cIncisor->buccolingualWidth < cPremolar->buccolingualWidth &&
              mIncisor->mesiodistalWidth < cIncisor->mesiodistalWidth &&
              mMolar->mesiodistalWidth > mIncisor->mesiodistalWidth,
          "incisor/canine/premolar/molar proportions are type-specific");
    check(cMolar->rootApex.y > cMolar->crownCenter.y &&
              mMolar->rootApex.y < mMolar->crownCenter.y &&
              cIncisor->edgeCenter.y < mIncisor->edgeCenter.y,
          "maxillary roots ascend, mandibular roots descend and upper incisors "
          "overbite toward the lower arch");

    // Arch curvature, spacing and occlusion measurements.
    float upperFrontZ = -1.0f, lowerFrontZ = -1.0f;
    float upperArchWidth = 0.0f, lowerArchWidth = 0.0f;
    for (const auto& t : layout) {
        if (t.type == DentalToothType::CentralIncisor) {
            if (t.upper) upperFrontZ = std::max(upperFrontZ, t.crownCenter.z);
            else lowerFrontZ = std::max(lowerFrontZ, t.crownCenter.z);
        }
        if (t.upper) upperArchWidth = std::max(upperArchWidth,
                                               std::abs(t.crownCenter.x));
        else lowerArchWidth = std::max(lowerArchWidth, std::abs(t.crownCenter.x));
    }
    check(upperFrontZ > lowerFrontZ + 0.001f,
          "positive overjet advances maxillary incisors labially");
    check(cIncisor && mIncisor &&
              cIncisor->edgeCenter.y < mIncisor->edgeCenter.y - 0.0005f,
          "positive overbite overlaps maxillary incisal edge over mandibular edge");
    check(upperArchWidth > lowerArchWidth,
          "maxillary arch wider than mandibular arch");
    float archMaxX = 0.0f, archFront = -1.0f, archBack = 1.0f;
    for (const auto& t : layout) {
        archMaxX = std::max(archMaxX, std::abs(t.crownCenter.x));
        archFront = std::max(archFront, t.crownCenter.z);
        archBack = std::min(archBack, t.crownCenter.z);
    }
    check(archMaxX > 0.020f && archMaxX < 0.040f &&
              archFront - archBack > 0.015f,
          "dental arch dimensions in human range and curved front-to-back");
    check(archFront < 0.075f,
          "teeth stay behind the lip plane without excessive protrusion");

    // Third molar absence, individual visibility, arch/tooth scale and primary.
    CharacterAnatomyProfile noThird = profile;
    noThird.dental.thirdMolarsPresent = false;
    noThird.sanitize();
    auto layoutNoThird =
        CharacterDentitionGeometry::layoutPermanent(sk, noThird);
    auto primsNoThird = CharacterDentitionGeometry::build(sk, noThird);
    check(layoutNoThird.size() == 28 &&
              countWhere(primsNoThird, [](const CharacterPrimitive& p) {
                  return p.style == CharacterMaterialStyle::Teeth;
              }) == 28,
          "absent third molars yield 28-tooth dentition with intact arch");
    bool thirdGone = true;
    for (const auto& t : layoutNoThird)
        if (t.type == DentalToothType::ThirdMolar) thirdGone = false;
    check(thirdGone, "no third-molar placements remain when suppressed");
    CharacterAnatomyProfile hidden = profile;
    hidden.dental.visibleTeethMask &=
        ~(1u << static_cast<uint32_t>(DentalToothId::LowerRightSecondMolar));
    hidden.sanitize();
    auto layoutHidden = CharacterDentitionGeometry::layoutPermanent(sk, hidden);
    auto primsHidden = CharacterDentitionGeometry::build(sk, hidden);
    check(layoutHidden.size() == 31 &&
              countWhere(primsHidden, [](const CharacterPrimitive& p) {
                  return p.style == CharacterMaterialStyle::Teeth;
              }) == 31,
          "individual tooth visibility mask hides a single tooth cleanly");
    CharacterAnatomyProfile wide = profile;
    wide.dental.archWidthScale = 1.12f;
    wide.dental.toothSizeScale = 1.10f;
    wide.sanitize();
    auto layoutWide = CharacterDentitionGeometry::layoutPermanent(sk, wide);
    float wideMaxX = 0.0f;
    for (const auto& t : layoutWide)
        wideMaxX = std::max(wideMaxX, std::abs(t.crownCenter.x));
    check(wideMaxX > archMaxX + 0.001f &&
              layoutWide[0].mesiodistalWidth >
                  layout[0].mesiodistalWidth * 1.05f,
          "dental arch width and tooth size variations scale the arch");
    CharacterAnatomyProfile primary = profile;
    primary.dental.permanentDentition = false;
    primary.dental.primaryDentition = true;
    primary.sanitize();
    const auto layoutPrimary =
        CharacterDentitionGeometry::layoutPermanent(sk, primary);
    (void)layoutPrimary;
    auto layoutsPrimary = CharacterDentitionGeometry::layoutPrimary(sk, primary);
    auto primsPrimary = CharacterDentitionGeometry::build(sk, primary);
    check(layoutsPrimary.size() == 20 &&
              countWhere(primsPrimary, [](const CharacterPrimitive& p) {
                  return p.style == CharacterMaterialStyle::Teeth;
              }) == 20,
          "optional primary dentition builds 20 deciduous teeth cleanly");

    // Jaw articulation preserves relative maxillary/mandibular positions.
    CharacterAnatomyProfile openProfile = profile;
    openProfile.face.setFacialAction(FacialAction::JawOpen, 1.0f);
    openProfile.sanitize();
    const auto openPrims = CharacterDentitionGeometry::build(sk, openProfile);
    check(openPrims.size() == prims.size(),
          "jaw open retains dentition primitive set");
    // Builder applies the mandible bone delta.
    CharacterSkeleton neutralSk;
    auto builtClosed = CharacterAnatomyBuilder::buildAll(neutralSk, profile);
    auto builtOpen =
        CharacterAnatomyBuilder::buildAll(neutralSk, openProfile);
    float maxUpperShift = 0.0f, maxLowerDrop = 0.0f;
    size_t io = 0, ic = 0;
    // Compare tooth crown primitives by order (same deterministic build).
    std::vector<glm::vec3> closedUpper, closedLower, openUpper, openLower;
    for (size_t i = 0; i < builtClosed.size() && i < builtOpen.size(); ++i) {
        const auto& a = builtClosed[i];
        const auto& b = builtOpen[i];
        if (a.style != CharacterMaterialStyle::Teeth) continue;
        if (a.bone == CharacterBoneId::Skull) {
            closedUpper.push_back(a.center);
            openUpper.push_back(b.center);
        } else if (a.bone == CharacterBoneId::Mandible) {
            closedLower.push_back(a.center);
            openLower.push_back(b.center);
        }
    }
    io = std::min(openUpper.size(), closedUpper.size());
    for (size_t i = 0; i < io; ++i)
        maxUpperShift = std::max(
            maxUpperShift, glm::length(openUpper[i] - closedUpper[i]));
    io = std::min(openLower.size(), closedLower.size());
    for (size_t i = 0; i < io; ++i)
        maxLowerDrop = std::max(
            maxLowerDrop, closedLower[i].y - openLower[i].y);
    check(closedUpper.size() == 16 && closedLower.size() == 16 &&
              maxUpperShift < 1.0e-5f && maxLowerDrop > 0.003f,
          "jaw articulation moves mandibular teeth and preserves maxillary "
          "dentition (drop " + std::to_string(maxLowerDrop) + ")");
    (void)ic; (void)io;
}

void testBrainCranialAnatomy() {
    for (int i = 0; i < 3; ++i) {
        const auto preset = static_cast<SkeletalProfilePreset>(i);
        CharacterAnatomyProfile p = profileFor(preset);
        CharacterSkeleton sk = skeletonFor(p);
        const CharacterSkullFrame frame = CharacterSkullFrame::derive(sk, p);
        const auto brain = CharacterBrainGeometry::build(sk, p);
        const Bounds bounds = boundsOf(brain, [](const CharacterPrimitive& q) {
            return q.layer == AnatomicalLayer::Brain &&
                   q.style == CharacterMaterialStyle::Brain;
        });
        const glm::vec3 dims = bounds.size();
        const glm::vec3 target = p.skeletal.brainDimensionsM(
            p.proportions.height);
        check(bounds.any && brain.size() >= 10,
              std::string("brain geometry present for profile ") +
                  skeletalProfilePresetKey(preset));
        check(dims.x > target.x * 0.78f && dims.x < target.x * 1.15f &&
                  dims.y > target.y * 0.70f && dims.y < target.y * 1.35f &&
                  dims.z > target.z * 0.78f && dims.z < target.z * 1.15f,
              std::string("brain measured extents match reference envelope for ") +
                  skeletalProfilePresetKey(preset) + " (" +
                  std::to_string(dims.x) + " x " + std::to_string(dims.y) +
                  " x " + std::to_string(dims.z) + ")");
        check(p.skeletal.brainVolumeLitres(p.proportions.height) > 0.95f &&
                  p.skeletal.brainVolumeLitres(p.proportions.height) < 1.45f,
              "brain volume in approximate adult range");
        const glm::vec3 cavity = p.skeletal.cranialCavityDimensionsM(
            p.proportions.height);
        const glm::vec3 half = 0.5f * cavity;
        check(bounds.mn.x >= frame.center.x - half.x - 0.001f &&
                  bounds.mx.x <= frame.center.x + half.x + 0.001f &&
                  bounds.mn.y >= frame.center.y - half.y - 0.004f &&
                  bounds.mx.y <= frame.center.y + half.y + 0.004f &&
                  bounds.mn.z >= frame.center.z - half.z - 0.001f &&
                  bounds.mx.z <= frame.center.z + half.z + 0.001f,
              std::string("brain enclosed within cranial cavity for ") +
                  skeletalProfilePresetKey(preset) + " (bounds y " +
                  std::to_string(bounds.mn.y) + ".." +
                  std::to_string(bounds.mx.y) + " cavity " +
                  std::to_string(frame.center.y - half.y) + ".." +
                  std::to_string(frame.center.y + half.y) + ")");
        // Hemisphere/cerebellum/brainstem structural separation.
        bool hasLeft = false, hasRight = false, hasCerebellum = false,
             hasBrainstem = false;
        glm::vec3 cerebSum(0.0f), stemSum(0.0f);
        int cerebN = 0, stemN = 0;
        for (const CharacterPrimitive& q : brain) {
            if (q.surfaceGroup == CharacterSurfaceGroupId::kBrainCerebrum ||
                q.surfaceGroup == CharacterSurfaceGroupId::kBrainCerebrum + 1u) {
                if (q.center.x > frame.center.x + 0.005f) hasLeft = true;
                if (q.center.x < frame.center.x - 0.005f) hasRight = true;
            }
            if (q.surfaceGroup ==
                CharacterSurfaceGroupId::kBrainCerebellum) {
                hasCerebellum = true;
                cerebSum += q.center;
                ++cerebN;
            }
            if (q.surfaceGroup == CharacterSurfaceGroupId::kBrainBrainstem) {
                hasBrainstem = true;
                stemSum += q.center;
                ++stemN;
            }
        }
        check(hasLeft && hasRight && hasCerebellum && hasBrainstem &&
                  cerebN > 0 && stemN > 0 &&
                  (cerebSum / static_cast<float>(cerebN)).y <
                      frame.center.y - 0.02f &&
                  (stemSum / static_cast<float>(stemN)).y <
                      frame.center.y - 0.01f,
              std::string("cerebral hemispheres, cerebellum and brainstem "
                          "anatomically placed for ") +
                  skeletalProfilePresetKey(preset));
        // Cranial vault skinned head silhouette remains unchanged by brain.
        const uint32_t completeMask = characterVisualizationLayerMask(
            CharacterVisualizationMode::Complete);
        const uint32_t brainMask = characterVisualizationLayerMask(
            CharacterVisualizationMode::Brain);
        check((completeMask & anatomicalLayerBit(AnatomicalLayer::Brain)) == 0u &&
                  (brainMask & anatomicalLayerBit(AnatomicalLayer::Brain)) != 0u &&
                  characterVisualizationShowsLayer(
                      CharacterVisualizationMode::SkullAndBrain,
                      AnatomicalLayer::Brain) &&
                  characterVisualizationShowsLayer(
                      CharacterVisualizationMode::SkullAndBrain,
                      AnatomicalLayer::Bone),
              "brain layer excluded from Complete and inspectable via Brain/"
              "Skull+Brain modes");
    }
}

void testVisualizationAndIntegration() {
    // New modes round-trip and isolate their layers/bones.
    std::set<std::string> modeKeys;
    for (size_t i = 0; i < kCharacterVisualizationModeCount; ++i) {
        const auto mode = static_cast<CharacterVisualizationMode>(i);
        CharacterVisualizationMode parsed;
        check(characterVisualizationModeFromKey(
                  characterVisualizationModeKey(mode), parsed) &&
                  parsed == mode &&
                  characterVisualizationLayerMask(mode) != 0u,
              "visualization mode key/mask round-trip");
        modeKeys.insert(characterVisualizationModeKey(mode));
    }
    check(modeKeys.size() == kCharacterVisualizationModeCount &&
              kCharacterVisualizationModeCount == 201,
          "visualization mode catalogue appends dentition/brain/skeletal "
          "and integrated inspection modes without collisions");
    check(characterVisualizationLayerMask(CharacterVisualizationMode::Dentition) ==
              (anatomicalLayerBit(AnatomicalLayer::DentalEnamel) |
               anatomicalLayerBit(AnatomicalLayer::DentalDentin) |
               anatomicalLayerBit(AnatomicalLayer::DentalPulp) |
               anatomicalLayerBit(AnatomicalLayer::DentalCementum) |
               anatomicalLayerBit(AnatomicalLayer::DentalLigament) |
               anatomicalLayerBit(AnatomicalLayer::TeethGums) |
               anatomicalLayerBit(AnatomicalLayer::Bone)),
          "Dentition mode includes enamel/dentin/pulp/cementum/ligament/gums/"
          "alveolar layers");
    check(characterVisualizationLayerMask(CharacterVisualizationMode::Brain) ==
              anatomicalLayerBit(AnatomicalLayer::Brain) &&
              characterVisualizationLayerMask(
                  CharacterVisualizationMode::DentalPulp) ==
                  anatomicalLayerBit(AnatomicalLayer::DentalPulp) &&
              characterVisualizationLayerMask(
                  CharacterVisualizationMode::DentalLigament) ==
                  anatomicalLayerBit(AnatomicalLayer::DentalLigament),
          "individual dental/brain layers isolate in visualization modes");
    check(characterVisualizationBoneAllowed(
              CharacterVisualizationMode::Skull, static_cast<uint32_t>(
                  CharacterBoneId::Frontal)) &&
              !characterVisualizationBoneAllowed(
                  CharacterVisualizationMode::Skull, static_cast<uint32_t>(
                      CharacterBoneId::LeftRib1)) &&
              characterVisualizationBoneAllowed(
                  CharacterVisualizationMode::Spine, static_cast<uint32_t>(
                      CharacterBoneId::Thoracic12)) &&
              characterVisualizationBoneAllowed(
                  CharacterVisualizationMode::RibCage, static_cast<uint32_t>(
                      CharacterBoneId::RightRib9)) &&
              characterVisualizationBoneAllowed(
                  CharacterVisualizationMode::ShoulderGirdle,
                  static_cast<uint32_t>(CharacterBoneId::LeftScapula)) &&
              characterVisualizationBoneAllowed(
                  CharacterVisualizationMode::Pelvis, static_cast<uint32_t>(
                      CharacterBoneId::RightIlium)) &&
              !characterVisualizationBoneAllowed(
                  CharacterVisualizationMode::Pelvis, static_cast<uint32_t>(
                      CharacterBoneId::LeftMaxilla)),
          "regional skeletal modes restrict bone subsets");
    // Validation camera catalogue extended while preserving baseline order.
    CharacterAnatomyValidation::validateProfile(
        CharacterAnatomyProfile::defaultHuman());
    const auto views = CharacterAnatomyValidation::cameraViews();
    check(views.size() == 253,
          "validation camera catalogue has 253 views (87 baseline + 34 "
          "skeletal/dental/brain + 7 integration + 81 regional + 15 Task 09 "
          "lower-limb + 29 Task 02 skull)");
    bool hasNewView = true;
    for (const char* key : {"skeleton-head-front", "skull-anterior",
                            "skull-posterior", "skull-left-lateral",
                            "skull-right-lateral", "skull-superior",
                            "skull-inferior", "skull-orbit-left",
                            "skull-orbit-right", "skull-nasal-aperture",
                            "skull-zygomatic-left",
                            "skull-mandible-left-lateral",
                            "skull-foramen-magnum",
                            "skull-cervical-context",
                            "skeleton-spine-side",
                            "skeleton-ribs-front", "skeleton-shoulder-front",
                            "skeleton-pelvis-front", "skeleton-hand-left",
                            "skeleton-foot-left", "dentition-front",
                            "dentition-upper-arch", "dentition-lower-arch",
                            "dentition-side-occlusion-left",
                            "dentition-tooth-incisor",
                            "dentition-internal-enamel",
                            "dentition-internal-pulp", "brain-superior",
                            "brain-in-cranial", "brainstem-cerebellum"}) {
        const auto* view = CharacterAnatomyValidation::findCamera(key);
        if (!view || !CharacterAnatomyValidation::validateCamera(*view))
            hasNewView = false;
    }
    check(hasNewView, "new skeletal/dental/brain validation cameras present/valid");
    check(views[0].key == "front" && views[16].key == "closeup-leg-left" &&
              views[86].key == "closeup-ear-right" &&
              views[87].key == "skeleton-head-front",
          "validation view baseline order preserved and appended views begin "
          "at index 87");

    // CharacterInstance profile switching / landmark / geometry rebuilding.
    CharacterGeometryLibrary library;
    library.createDefaultHumanTemplates();
    CharacterDefinition def = CharacterDefinition::defaultHuman();
    CharacterInstance inst;
    std::string error;
    check(inst.initialize(def, library, &error),
          "character instance initializes with profile-driven skeleton: " +
              error);
    const float hipNeutral = std::abs(
        inst.skeleton().boneRestWorldPosition(CharacterBoneId::LeftHip).x);
    JointConstraint customJoint =
        inst.skeleton().bone(CharacterBoneId::LeftShoulder)->joint;
    customJoint.limitMaxDeg.x = 123.0f;
    check(inst.setJointConstraint(CharacterBoneId::LeftShoulder, customJoint),
          "custom joint constraint applies");
    CharacterAnatomyProfile female = profileFor(SkeletalProfilePreset::Female);
    check(inst.setAnatomyProfile(female, &error, 0),
          "profile switch to female applies: " + error);
    const float hipFemale = std::abs(
        inst.skeleton().boneRestWorldPosition(CharacterBoneId::LeftHip).x);
    check(hipFemale > hipNeutral &&
              nearf(customJoint.limitMaxDeg.x,
                    inst.skeleton().bone(CharacterBoneId::LeftShoulder)
                        ->joint.limitMaxDeg.x, 0.01f),
          "female profile rebuilds skeleton/hips and preserves joint constraints");
    check(inst.updateAnatomy(nullptr, 0.0f, 0.0f, true),
          "female anatomy deformer updates");
    const float femalePrims = static_cast<float>(
        inst.anatomyDeformer().primitives().size());
    check(femalePrims > 1500.0f &&
              inst.anatomyDeformer().regionPrimitives(
                  CharacterRegion::Mouth).size() > 100u,
          "female profile rebuilds complete geometry including dentition");
    CharacterAnatomyProfile custom = CharacterAnatomyProfile::defaultHuman();
    check(inst.setAnatomyProfile(custom, &error, kAllCharacterRegionsMask),
          "profile switch back to custom applies: " + error);
    check(nearf(std::abs(inst.skeleton().boneRestWorldPosition(
                    CharacterBoneId::LeftHip).x),
                hipNeutral, 1.0e-4f),
          "custom profile restores neutral skeleton coordinates");
    // Profile switch cost.
    const auto sw0 = std::chrono::steady_clock::now();
    inst.setAnatomyProfile(female, &error, kAllCharacterRegionsMask);
    inst.updateAnatomy(nullptr, 0.0f, 0.0f, true);
    const auto sw1 = std::chrono::steady_clock::now();
    const float switchMs = std::chrono::duration<float, std::milli>(
                               sw1 - sw0).count();
    std::cout << "[SkeletalAnatomy] profile switch + rebuild: " << switchMs
              << " ms\n";
    check(std::isfinite(switchMs) && switchMs < 2000.0f,
          "female profile switch/rebuild completes within reasonable CPU cost");
}

void testAnatomyIntegrationReconstruction() {
    CharacterSkeleton skeleton;
    CharacterAnatomyProfile profile = CharacterAnatomyProfile::defaultHuman();
    const auto prims = CharacterAnatomyBuilder::buildAll(
        skeleton, profile, SkeletonPose{}, nullptr, 0.0f, 0.0f);

    // Unified adult craniofacial surface group with stable per-bone IDs.
    std::set<CharacterBoneId> skullBones;
    int skullGroupPrims = 0;
    bool jawSeparate = true;
    for (const CharacterPrimitive& p : prims) {
        if (p.layer != AnatomicalLayer::Bone) continue;
        if (p.surfaceGroup == CharacterSurfaceGroupId::kSkullBone) {
            skullBones.insert(p.bone);
            ++skullGroupPrims;
        }
        if (p.bone == CharacterBoneId::Mandible ||
            p.bone == CharacterBoneId::Hyoid ||
            p.bone == CharacterBoneId::LeftMalleus ||
            p.bone == CharacterBoneId::LeftIncus ||
            p.bone == CharacterBoneId::LeftStapes ||
            p.bone == CharacterBoneId::RightMalleus ||
            p.bone == CharacterBoneId::RightIncus ||
            p.bone == CharacterBoneId::RightStapes) {
            if (p.surfaceGroup == CharacterSurfaceGroupId::kSkullBone)
                jawSeparate = false;
        }
    }
    const CharacterBoneId requiredSkullBones[] = {
        CharacterBoneId::Skull, CharacterBoneId::Frontal,
        CharacterBoneId::LeftParietal, CharacterBoneId::RightParietal,
        CharacterBoneId::LeftTemporal, CharacterBoneId::RightTemporal,
        CharacterBoneId::Occipital, CharacterBoneId::Sphenoid,
        CharacterBoneId::Ethmoid, CharacterBoneId::Vomer,
        CharacterBoneId::LeftZygomatic, CharacterBoneId::RightZygomatic,
        CharacterBoneId::LeftMaxilla, CharacterBoneId::RightMaxilla,
        CharacterBoneId::LeftNasal, CharacterBoneId::RightNasal,
        CharacterBoneId::LeftLacrimal, CharacterBoneId::RightLacrimal,
        CharacterBoneId::LeftPalatine, CharacterBoneId::RightPalatine,
        CharacterBoneId::LeftInferiorNasalConcha,
        CharacterBoneId::RightInferiorNasalConcha};
    bool allSkullBonesPresent = true;
    for (CharacterBoneId b : requiredSkullBones)
        if (skullBones.find(b) == skullBones.end()) allSkullBonesPresent = false;
    check(allSkullBonesPresent && skullGroupPrims >= 55 && jawSeparate,
          "craniofacial bones form one kSkullBone smooth surface with stable "
          "per-bone identities and separate jaw/ossicles (" +
              std::to_string(skullGroupPrims) + " primitives)");

    // Coherent cortical folding ribbons on hemispheres, cerebellum and vermis.
    const auto brain = CharacterBrainGeometry::build(skeleton, profile);
    int hemiRibbons = 0, cerebellumRibbons = 0, brainStem = 0;
    bool ribbonShapeValid = true;
    for (const CharacterPrimitive& q : brain) {
        const bool hemi =
            q.surfaceGroup == CharacterSurfaceGroupId::kBrainCerebrum ||
            q.surfaceGroup == CharacterSurfaceGroupId::kBrainCerebrum + 1u;
        const bool cere =
            q.surfaceGroup == CharacterSurfaceGroupId::kBrainCerebellum;
        if (q.layer == AnatomicalLayer::Brain &&
            q.style == CharacterMaterialStyle::Brain &&
            q.kind == CharacterPrimitiveKind::SweptTube) {
            if (hemi) ++hemiRibbons;
            if (cere) ++cerebellumRibbons;
            if (q.sweep.size() < 5u || q.blendRadius <= 0.0f)
                ribbonShapeValid = false;
        }
        if (q.surfaceGroup == CharacterSurfaceGroupId::kBrainBrainstem)
            ++brainStem;
    }
    check(hemiRibbons >= 12 && cerebellumRibbons >= 6 &&
              brainStem >= 2 && ribbonShapeValid,
          "brain carries procedural gyral/folial swept cortical ribbons "
          "inside hemisphere/cerebellum/brainstem groups");

    // Integrated visualization masks.
    check(characterVisualizationLayerMask(
              CharacterVisualizationMode::SkinSkeleton) ==
              (anatomicalLayerBit(AnatomicalLayer::SkinEpidermis) |
               anatomicalLayerBit(AnatomicalLayer::SkinDermis) |
               anatomicalLayerBit(AnatomicalLayer::Bone)) &&
              characterVisualizationLayerMask(
                  CharacterVisualizationMode::SkinMuscles) ==
              (anatomicalLayerBit(AnatomicalLayer::SkinEpidermis) |
               anatomicalLayerBit(AnatomicalLayer::SkinDermis) |
               anatomicalLayerBit(AnatomicalLayer::Muscle) |
               anatomicalLayerBit(AnatomicalLayer::Tendon)) &&
              characterVisualizationLayerMask(
                  CharacterVisualizationMode::MusclesSkeleton) ==
              (anatomicalLayerBit(AnatomicalLayer::Muscle) |
               anatomicalLayerBit(AnatomicalLayer::Tendon) |
               anatomicalLayerBit(AnatomicalLayer::Bone)),
          "skin-skeleton/skin-muscles/muscles-skeleton masks isolate expected "
          "layers");
    for (const char* key : {"brain-posterior", "shoulder-front",
                            "shoulder-back", "shoulder-side",
                            "shoulder-three-quarter",
                            "skeleton-shoulder-back",
                            "skeleton-shoulder-three-quarter"}) {
        const auto* view = CharacterAnatomyValidation::findCamera(key);
        check(view && CharacterAnatomyValidation::validateCamera(*view),
              std::string("integration validation camera present/valid: ") +
                  key);
    }

    // Dermis shells nested beneath epidermis in major body regions.
    const CharacterRegion dermisRegions[] = {
        CharacterRegion::Thorax, CharacterRegion::Abdomen,
        CharacterRegion::Pelvis, CharacterRegion::Neck,
        CharacterRegion::LeftUpperArm, CharacterRegion::RightUpperArm,
        CharacterRegion::LeftThigh, CharacterRegion::RightThigh};
    bool dermisPresent = true;
    for (CharacterRegion r : dermisRegions) {
        bool found = false;
        for (const CharacterPrimitive& p : prims) {
            if (p.region == r && p.layer == AnatomicalLayer::SkinDermis &&
                p.style == CharacterMaterialStyle::SkinDermis &&
                p.surfaceGroup == CharacterSurfaceGroupId::kSkinDermis)
                found = true;
        }
        if (!found) dermisPresent = false;
    }
    float thoraxEpidermisMaxZ = -1.0e30f, thoraxDermisMaxZ = -1.0e30f;
    for (const CharacterPrimitive& p : prims) {
        if (p.region != CharacterRegion::Thorax) continue;
        glm::vec3 a, b;
        CharacterGeometryTemplate::computePrimitiveBounds(p, a, b);
        if (p.layer == AnatomicalLayer::SkinEpidermis &&
            p.style == CharacterMaterialStyle::SkinEpidermis)
            thoraxEpidermisMaxZ = std::max(thoraxEpidermisMaxZ, b.z);
        if (p.layer == AnatomicalLayer::SkinDermis &&
            p.style == CharacterMaterialStyle::SkinDermis)
            thoraxDermisMaxZ = std::max(thoraxDermisMaxZ, b.z);
    }
    check(dermisPresent && thoraxEpidermisMaxZ > thoraxDermisMaxZ + 0.0004f,
          "body dermis layer is generated beneath a thicker epidermis in "
          "torso/neck/arms/thighs");

    // Shoulder skin continuity: every column across the chest-to-deltoid
    // span contains skin surface in the default model (no detached shoulder
    // ball or gap).
    CharacterSdfModel model;
    model.build(prims, profile.morphology.effectiveSurfaceBlendScale());
    const uint32_t skinMask =
        anatomicalLayerBit(AnatomicalLayer::SkinEpidermis) |
        anatomicalLayerBit(AnatomicalLayer::SkinDermis);
    const uint32_t boneMask = anatomicalLayerBit(AnatomicalLayer::Bone);
    bool shoulderCovered = true;
    for (int xi = 0; xi <= 14; ++xi) {
        const float x = 0.100f + 0.010f * static_cast<float>(xi);
        float best = 1.0e30f;
        for (int yi = 0; yi <= 45; ++yi) {
            const float y = 1.29f + 0.004f * static_cast<float>(yi);
            const float d = model.evaluate({x, y, 0.0f}, skinMask);
            if (std::isfinite(d)) best = std::min(best, d);
        }
        if (!(best < 0.004f)) shoulderCovered = false;
    }
    check(shoulderCovered,
          "chest-to-neck-to-shoulder-to-arm skin envelope is continuous in "
          "the complete model");

    // Resting left upper-arm muscle volume propagates through the skin
    // contour locally (contralateral arm unchanged).
    CharacterAnatomyProfile bulky = profile;
    for (const MuscleDefinition& m : MuscleCatalogue::createDefaultHuman()) {
        if (m.region == CharacterRegion::LeftUpperArm)
            bulky.muscleVolumeOverrides[m.id] = 0.20f;
    }
    bulky.sanitize();
    const auto bulkyPrims = CharacterAnatomyBuilder::buildAll(
        skeleton, bulky, SkeletonPose{}, nullptr, 0.0f, 0.0f);
    auto frontSkinZ = [&](const std::vector<CharacterPrimitive>& list,
                          float x, float y) {
        CharacterSdfModel m;
        m.build(list, 1.0f);
        for (int i = 0; i <= 240; ++i) {
            const float t = static_cast<float>(i) / 240.0f;
            const glm::vec3 p(x, y, 0.220f - t * 0.215f);
            const float d = m.evaluate(p, skinMask);
            if (std::isfinite(d) && d <= 0.0f) return p.z;
        }
        return -1.0f;
    };
    const float armX = std::abs(
        skeleton.boneRestWorldPosition(CharacterBoneId::LeftShoulder).x);
    const float baseLeftZ = frontSkinZ(prims, armX, 1.130f);
    const float bulkyLeftZ = frontSkinZ(bulkyPrims, armX, 1.130f);
    const float baseRightZ = frontSkinZ(prims, -armX, 1.130f);
    const float bulkyRightZ = frontSkinZ(bulkyPrims, -armX, 1.130f);
    check(baseLeftZ > 0.0f && bulkyLeftZ < baseLeftZ - 0.0004f &&
              std::abs(bulkyRightZ - baseRightZ) < 1.0e-5f,
          "muscle belly volume propagates into the local external skin "
          "contour without contralateral leakage (L " +
              std::to_string(baseLeftZ) + " -> " +
              std::to_string(bulkyLeftZ) + ", R " +
              std::to_string(baseRightZ) + " -> " +
              std::to_string(bulkyRightZ) + ")");

    // Skin stays outside the skeleton at representative body surface points.
    bool skinOutsideSkeleton = true;
    const auto checkFrontSurface = [&](float x, float y, float zMax,
                                       bool lateralArm) {
        bool found = false;
        glm::vec3 surface(0.0f);
        for (int i = 0; i <= 200; ++i) {
            const float t = static_cast<float>(i) / 200.0f;
            glm::vec3 p;
            if (lateralArm) {
                p = {0.350f - t * 0.240f, y, 0.0f};
            } else {
                p = {x, y, zMax - t * (zMax - 0.015f)};
            }
            const float d = model.evaluate(p, skinMask);
            if (std::isfinite(d) && d <= 0.0f) {
                surface = p;
                found = true;
                break;
            }
        }
        if (!found) return;
        const float boneD = model.evaluate(surface, boneMask);
        if (!(boneD > 0.001f)) skinOutsideSkeleton = false;
    };
    checkFrontSurface(0.0f, 1.380f, 0.350f, false);
    checkFrontSurface(0.0f, 1.150f, 0.320f, false);
    checkFrontSurface(0.085f, 0.780f, 0.320f, false);
    checkFrontSurface(0.0f, 1.250f, 0.320f, true);
    check(skinOutsideSkeleton,
          "external skin surface stays outside the skeleton at chest, "
          "abdomen, thigh and arm probes");

    // Skin follows articulated upper-body pose changes.
    SkeletonPose posed;
    posed.localRotations[static_cast<size_t>(CharacterBoneId::LeftShoulder)] =
        glm::angleAxis(0.65f, glm::vec3(0.0f, 0.0f, 1.0f));
    posed.localRotations[static_cast<size_t>(CharacterBoneId::LeftElbow)] =
        glm::angleAxis(-1.10f, glm::vec3(1.0f, 0.0f, 0.0f));
    posed.localRotations[static_cast<size_t>(CharacterBoneId::Chest)] =
        glm::angleAxis(0.25f, glm::vec3(1.0f, 0.0f, 0.0f));
    const auto posedPrims = CharacterAnatomyBuilder::buildAll(
        skeleton, profile, posed, nullptr, 0.0f, 0.0f);
    bool posedFinite = true;
    for (const CharacterPrimitive& p : posedPrims)
        if (!finitePrimitive(p)) posedFinite = false;
    bool posedSkinChanged = false;
    for (size_t i = 0; i < prims.size() && i < posedPrims.size(); ++i) {
        if (prims[i].layer != AnatomicalLayer::SkinEpidermis ||
            prims[i].style != CharacterMaterialStyle::SkinEpidermis)
            continue;
        if (glm::length(posedPrims[i].center - prims[i].center) > 0.002f) {
            posedSkinChanged = true;
            break;
        }
    }
    check(posedFinite && posedPrims.size() >= prims.size() &&
              posedSkinChanged,
          "skeleton pose drives upper-body skin/muscle coordination cleanly");
}

void testBuilderBudgetsParityAndPerformance() {
    CharacterAnatomyProfile profile = CharacterAnatomyProfile::defaultHuman();
    CharacterSkeleton sk = skeletonFor(profile);
    using Clock = std::chrono::steady_clock;
    std::vector<float> buildSamples;
    std::vector<CharacterPrimitive> prims;
    for (int i = 0; i < 5; ++i) {
        const auto t0 = Clock::now();
        prims = CharacterAnatomyBuilder::buildAll(sk, profile);
        const auto t1 = Clock::now();
        buildSamples.push_back(
            std::chrono::duration<float, std::milli>(t1 - t0).count());
    }
    const auto primsAgain = CharacterAnatomyBuilder::buildAll(sk, profile);
    check(samePrimitives(prims, primsAgain),
          "complete anatomy build is deterministic");
    check(prims.size() < 5500 && prims.size() > 1500,
          "complete primitive collection stays within 5500-primitive budget (" +
              std::to_string(prims.size()) + ")");
    bool allFinite = true;
    for (const auto& p : prims)
        if (!finitePrimitive(p)) allFinite = false;
    check(allFinite, "all generated skeletal/dental/brain/soft primitives finite");

    const auto modelStart = Clock::now();
    CharacterSdfModel model;
    model.build(prims, profile.morphology.effectiveSurfaceBlendScale());
    std::vector<glm::vec4> words;
    CharacterSdfPackedField field;
    model.packGpuWords(words, field);
    const auto modelEnd = Clock::now();
    const float modelMs = std::chrono::duration<float, std::milli>(
                              modelEnd - modelStart).count();
    check(field.valid && field.primitiveCount == prims.size() &&
              words.size() <= 262144u &&
              words.size() * sizeof(glm::vec4) <= 4u * 1024u * 1024u,
          "packed character word buffer fits 262,144 vec4 / 4 MiB budget (" +
              std::to_string(words.size()) + " words)");
    // Primitive word 3.w packs style + 64 * layer so all 64 styles (including
    // styles 32..34) survive packing; the legacy 5-bit field wrapped those.
    std::set<uint32_t> packedStyles;
    bool packedStyleLayerValid = true;
    for (uint32_t i = 0u; i < field.primitiveCount; ++i) {
        const float encoded =
            words[field.primitiveOffset + i * 7u + 3u].w;
        const uint32_t packed =
            static_cast<uint32_t>(encoded + 0.5f);
        const uint32_t style = packed % 64u;
        const uint32_t layer = packed / 64u;
        if (style >= kCharacterMaterialStyleCount ||
            layer >= kAnatomicalLayerCount)
            packedStyleLayerValid = false;
        packedStyles.insert(style);
    }
    check(packedStyleLayerValid,
          "packed primitive style/layer fields survive 64-slot packing");
    bool allNewStylesPacked = true;
    for (uint32_t style = 27u; style <= 34u; ++style)
        if (packedStyles.find(style) == packedStyles.end())
            allNewStylesPacked = false;
    check(allNewStylesPacked,
          "brain/dental styles 27..34 present in packed GPU words");
    // CPU/GPU packed parity on probes through all layers (including new
    // dental/brain domains).
    const glm::vec3 probes[] = {
        {0.0f, 1.64f, 0.0f},   {0.0f, 1.57f, 0.055f},
        {0.02f, 1.57f, 0.05f}, {0.0f, 1.20f, -0.02f},
        {0.08f, 0.90f, 0.0f},  {0.20f, 1.10f, 0.0f},
        {0.09f, 0.05f, 0.05f}, {-0.15f, 1.55f, 0.0f}};
    float maxError = 0.0f;
    for (const glm::vec3& probe : probes) {
        const float direct = model.evaluate(probe, kAllAnatomicalLayersMask);
        const float packed = CharacterSdfModel::evaluatePackedWords(
            words, field, probe, kAllAnatomicalLayersMask);
        if (std::isfinite(direct) && std::isfinite(packed))
            maxError = std::max(maxError, std::abs(direct - packed));
    }
    check(maxError < 1.0e-4f,
          "packed GPU words match CPU combined-field evaluation for skeletal/"
          "dental/brain probes (max error " + std::to_string(maxError) + ")");
    auto avg = [](const std::vector<float>& v) {
        float s = 0.0f;
        for (float x : v) s += x;
        return v.empty() ? 0.0f : s / static_cast<float>(v.size());
    };
    const float buildMs = avg(buildSamples);
    std::cout << "[SkeletalAnatomy] buildAll avg=" << buildMs
              << " ms, model+pack=" << modelMs
              << " ms, prims=" << prims.size()
              << ", words=" << words.size()
              << ", groups=" << model.surfaceGroupCount()
              << ", domains=" << model.domainCount() << "\n";
    check(std::isfinite(buildMs) && buildMs > 0.0f && buildMs < 1500.0f,
          "full anatomy build performance reasonable on CPU");
    check(std::isfinite(modelMs) && modelMs > 0.0f && modelMs < 500.0f,
          "combined SDF model build + word packing performance reasonable");
    // Compare male/female geometry metrics at equal stature.
    CharacterAnatomyProfile male = profileFor(SkeletalProfilePreset::Male, 1.75f);
    CharacterAnatomyProfile female =
        profileFor(SkeletalProfilePreset::Female, 1.75f);
    CharacterSkeleton sm = skeletonFor(male);
    CharacterSkeleton sf = skeletonFor(female);
    check(male.skeletal.shoulderJointWidthM(1.75f) >
              female.skeletal.shoulderJointWidthM(1.75f) &&
              male.skeletal.acetabularSpacingM(1.75f) <
                  female.skeletal.acetabularSpacingM(1.75f),
          "same-stature morphometric skeleton comparison valid");
    (void)sm; (void)sf;
}

}  // namespace

int main() {
    testProfilesAndSerialization();
    testSkeletonInventoryAndMorphology();
    testCompleteSkeletalGeometry();
    testDentitionSubsystem();
    testBrainCranialAnatomy();
    testVisualizationAndIntegration();
    testAnatomyIntegrationReconstruction();
    testBuilderBudgetsParityAndPerformance();
    std::cout << "human_skeleton_cranial_anatomy_test: " << gChecks
              << " checks, " << gFailures << " failures\n";
    return gFailures == 0 ? 0 : 1;
}
