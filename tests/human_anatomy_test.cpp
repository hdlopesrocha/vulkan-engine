// CPU contract test for the advanced multilayer human anatomy system:
// expanded skeleton/regions/catalogues, fat/skin/face/hand/foot/posture/
// proportions, multilayer grouped SDF evaluation, incremental deformation,
// breathing, visualization masks, validation cameras, profile JSON/hash and
// the extended 4 s walking gait. No Vulkan device, window or app is used.
#include <algorithm>
#include <array>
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

#include "src/core/character/AnatomicalLandmarkCatalogue.hpp"
#include "src/core/character/AnatomicalLayer.hpp"
#include "src/core/character/BodyProportions.hpp"
#include "src/core/character/BodyTypePreset.hpp"
#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CharacterAnatomyValidation.hpp"
#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/CharacterDefinition.hpp"
#include "src/core/character/CharacterRegion.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/character/CharacterVisualizationMode.hpp"
#include "src/core/character/FasciaCatalogue.hpp"
#include "src/core/character/FatDistribution.hpp"
#include "src/core/character/FootParameters.hpp"
#include "src/core/character/HandParameters.hpp"
#include "src/core/character/MuscleActivationState.hpp"
#include "src/core/character/MuscleCatalogue.hpp"
#include "src/core/character/PosePresetCatalogue.hpp"
#include "src/core/character/PostureParameters.hpp"
#include "src/core/character/SkinParameters.hpp"
#include "src/core/character/TendonCatalogue.hpp"
#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "src/geometry/character/CharacterAnatomyBuilder.hpp"
#include "src/geometry/character/CharacterAnatomyDeformer.hpp"
#include "src/geometry/character/CharacterGeometryLibrary.hpp"
#include "src/geometry/character/CharacterGeometryTemplate.hpp"
#include "src/geometry/character/CharacterMaterialStyle.hpp"
#include "src/world/characters/CharacterGait.hpp"
#include "src/world/characters/CharacterInstance.hpp"

static int gChecks = 0;
static int gFailures = 0;

static void check(bool condition, const std::string& message) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        if (gFailures <= 100) std::cout << "FAIL: " << message << "\n";
    }
}

static bool closef(float a, float b, float eps = 1.0e-4f) {
    return std::isfinite(a) && std::isfinite(b) && std::abs(a - b) <= eps;
}

static bool finiteVec3(const glm::vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

static bool finiteQuat(const glm::quat& q) {
    return std::isfinite(q.x) && std::isfinite(q.y) &&
           std::isfinite(q.z) && std::isfinite(q.w);
}

static CharacterPrimitive makeTestSphere(const glm::vec3& c, float r,
                                         CharacterMaterialStyle style,
                                         AnatomicalLayer layer,
                                         CharacterRegion region,
                                         CharacterBoneId bone) {
    CharacterPrimitive p;
    p.kind = CharacterPrimitiveKind::Sphere;
    p.center = c;
    p.radii = glm::vec3(r);
    p.style = style;
    p.layer = layer;
    p.region = region;
    p.bone = bone;
    return p;
}

static bool primitiveFinite(const CharacterPrimitive& p) {
    return finiteVec3(p.center) && finiteQuat(p.rotation) &&
           std::isfinite(p.radii.x) && p.radii.x > 0.0f &&
           std::isfinite(p.radii.y) && p.radii.y > 0.0f &&
           std::isfinite(p.radii.z) && p.radii.z > 0.0f &&
           std::isfinite(p.blendRadius) && std::isfinite(p.bevel);
}

static std::vector<const CharacterPrimitive*> filterPrimitives(
    const std::vector<CharacterPrimitive>& list,
    std::function<bool(const CharacterPrimitive&)> predicate) {
    std::vector<const CharacterPrimitive*> out;
    for (const CharacterPrimitive& p : list)
        if (predicate(p)) out.push_back(&p);
    return out;
}

static void computeBounds(const std::vector<CharacterPrimitive>& list,
                          glm::vec3* outMin, glm::vec3* outMax) {
    glm::vec3 mn(1.0e30f), mx(-1.0e30f);
    for (const CharacterPrimitive& p : list) {
        glm::vec3 a, b;
        CharacterGeometryTemplate::computePrimitiveBounds(p, a, b);
        mn = glm::min(mn, a);
        mx = glm::max(mx, b);
    }
    if (outMin) *outMin = mn;
    if (outMax) *outMax = mx;
}

static bool primitivesEqual(const std::vector<CharacterPrimitive>& a,
                            const std::vector<CharacterPrimitive>& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (a[i].kind != b[i].kind || a[i].layer != b[i].layer ||
            a[i].style != b[i].style || a[i].bone != b[i].bone ||
            a[i].region != b[i].region)
            return false;
        if (glm::length(a[i].center - b[i].center) > 1.0e-6f) return false;
        if (glm::length(a[i].radii - b[i].radii) > 1.0e-6f) return false;
        if (std::abs(a[i].blendRadius - b[i].blendRadius) > 1.0e-6f)
            return false;
    }
    return true;
}

static CharacterAnatomyProfile editedProfileForInstance();

static void testStableIdsAndSkeleton() {
    check(kCharacterLegacyBoneCount == 18 && kCharacterBoneCount >= 120,
          "expanded skeleton preserves 18 legacy bones and adds detail bones");
    check(kCharacterLegacyRegionCount == 17 && kCharacterRegionCount >= 30,
          "expanded regions preserve 17 legacy regions and append granular ones");

    const char* legacyBoneKeys[18] = {
        "skeleton.root", "skeleton.pelvis", "skeleton.spine",
        "skeleton.chest", "skeleton.neck", "skeleton.head",
        "skeleton.arm.left.shoulder", "skeleton.arm.left.elbow",
        "skeleton.arm.left.wrist", "skeleton.arm.right.shoulder",
        "skeleton.arm.right.elbow", "skeleton.arm.right.wrist",
        "skeleton.leg.left.hip", "skeleton.leg.left.knee",
        "skeleton.leg.left.ankle", "skeleton.leg.right.hip",
        "skeleton.leg.right.knee", "skeleton.leg.right.ankle"};
    for (size_t i = 0; i < 18; ++i) {
        check(std::string(characterBoneKey(static_cast<CharacterBoneId>(i))) ==
                  legacyBoneKeys[i],
              std::string("legacy bone key preserved: ") + legacyBoneKeys[i]);
    }
    std::set<std::string> boneKeys;
    for (size_t i = 0; i < kCharacterBoneCount; ++i) {
        const auto bone = static_cast<CharacterBoneId>(i);
        CharacterBoneId parsed = CharacterBoneId::Root;
        check(characterBoneFromKey(characterBoneKey(bone), parsed) &&
                  parsed == bone,
              "bone key round-trip");
        check(std::string(characterBoneDisplayName(bone)) != "Unknown",
              "bone has display name");
        boneKeys.insert(characterBoneKey(bone));
    }
    check(boneKeys.size() == kCharacterBoneCount, "bone keys unique");
    check(characterBoneIsFinger(CharacterBoneId::LeftIndexMiddle) &&
              characterBoneIsFinger(CharacterBoneId::RightThumbDistal) &&
              !characterBoneIsFinger(CharacterBoneId::LeftWrist),
          "finger classification flags");
    check(characterBoneIsToe(CharacterBoneId::LeftHalluxProximal) &&
              characterBoneIsToe(CharacterBoneId::RightToe5Distal) &&
              !characterBoneIsToe(CharacterBoneId::LeftKnee),
          "toe classification flags");
    check(characterBoneIsLeft(CharacterBoneId::LeftMetacarpal3) &&
              !characterBoneIsLeft(CharacterBoneId::RightMetacarpal3) &&
              !characterBoneIsLeft(CharacterBoneId::Pelvis),
          "bone side classification");

    const char* legacyRegions[17] = {
        "head", "neck", "thorax", "abdomen", "pelvis", "left-upper-arm",
        "left-forearm", "left-hand", "right-upper-arm", "right-forearm",
        "right-hand", "left-thigh", "left-lower-leg", "left-foot",
        "right-thigh", "right-lower-leg", "right-foot"};
    std::set<std::string> regionIds;
    for (size_t i = 0; i < kCharacterRegionCount; ++i) {
        const auto region = static_cast<CharacterRegion>(i);
        if (i < 17) {
            check(std::string(characterRegionId(region)) == legacyRegions[i],
                  "legacy region id preserved");
        }
        CharacterRegion parsed = CharacterRegion::Head;
        check(characterRegionFromId(characterRegionId(region), parsed) &&
                  parsed == region,
              "region id round-trip");
        check(characterRegionBone(region) != CharacterBoneId::Count,
              "region maps to a valid bone");
        regionIds.insert(characterRegionId(region));
    }
    check(regionIds.size() == kCharacterRegionCount, "region ids unique");
    check(characterRegionIsFacial(CharacterRegion::Face) &&
              characterRegionIsFacial(CharacterRegion::Nose) &&
              characterRegionIsHandDigit(CharacterRegion::LeftMiddleFinger) &&
              characterRegionIsFootToes(CharacterRegion::RightFootToes),
          "granular region predicates");
    check(characterRegionIsLeft(CharacterRegion::LeftThumb) &&
              !characterRegionIsLeft(CharacterRegion::RightThumb),
          "granular region side flags");

    CharacterSkeleton skeleton;
    check(skeleton.boneCount() == kCharacterBoneCount,
          "skeleton builds every stable bone");
    bool parentsValid = true;
    bool localFinite = true;
    for (size_t i = 0; i < skeleton.boneCount(); ++i) {
        const SkeletonBone& b = skeleton.boneAt(i);
        if (static_cast<size_t>(b.id) != i) parentsValid = false;
        if (b.parent < 0) {
            if (b.id != CharacterBoneId::Root) parentsValid = false;
        } else if (b.parent >= static_cast<int>(i) ||
                   static_cast<size_t>(b.parent) >= skeleton.boneCount()) {
            parentsValid = false;
        }
        if (!finiteVec3(b.restLocalTranslation) || !finiteQuat(b.restLocalRotation) ||
            !finiteVec3(b.joint.rotationAxis))
            localFinite = false;
    }
    check(parentsValid, "skeleton parent indices form a valid topological tree");
    check(localFinite, "bone rest translations/rotations/axes finite");
    auto parentIs = [&](CharacterBoneId child, CharacterBoneId parent) {
        const SkeletonBone* b = skeleton.bone(child);
        const SkeletonBone* p = skeleton.bone(parent);
        return b && p && b->parent == skeleton.indexOf(parent) &&
               skeleton.boneAt(static_cast<size_t>(b->parent)).id == parent;
    };
    check(parentIs(CharacterBoneId::Head, CharacterBoneId::Neck) &&
              parentIs(CharacterBoneId::LeftElbow, CharacterBoneId::LeftShoulder) &&
              parentIs(CharacterBoneId::LeftKnee, CharacterBoneId::LeftHip) &&
              parentIs(CharacterBoneId::LeftAnkle, CharacterBoneId::LeftKnee),
          "legacy primary parent chains preserved");
    check(parentIs(CharacterBoneId::Skull, CharacterBoneId::Head) &&
              parentIs(CharacterBoneId::Mandible, CharacterBoneId::Skull) &&
              parentIs(CharacterBoneId::Cervical2, CharacterBoneId::Cervical1) &&
              parentIs(CharacterBoneId::Thoracic3, CharacterBoneId::Thoracic2) &&
              parentIs(CharacterBoneId::Lumbar3, CharacterBoneId::Lumbar2) &&
              parentIs(CharacterBoneId::LeftRibsLower, CharacterBoneId::LeftRibsUpper) &&
              parentIs(CharacterBoneId::Sternum, CharacterBoneId::Chest) &&
              parentIs(CharacterBoneId::LeftClavicle, CharacterBoneId::Chest) &&
              parentIs(CharacterBoneId::LeftScapula, CharacterBoneId::Chest) &&
              parentIs(CharacterBoneId::LeftHumerus, CharacterBoneId::LeftShoulder) &&
              parentIs(CharacterBoneId::LeftRadius, CharacterBoneId::LeftElbow) &&
              parentIs(CharacterBoneId::LeftUlna, CharacterBoneId::LeftElbow) &&
              parentIs(CharacterBoneId::LeftCarpals, CharacterBoneId::LeftWrist) &&
              parentIs(CharacterBoneId::LeftMetacarpal1, CharacterBoneId::LeftCarpals) &&
              parentIs(CharacterBoneId::LeftIndexMiddle, CharacterBoneId::LeftIndexProximal) &&
              parentIs(CharacterBoneId::RightLittleDistal, CharacterBoneId::RightLittleMiddle) &&
              parentIs(CharacterBoneId::LeftFemur, CharacterBoneId::LeftHip) &&
              parentIs(CharacterBoneId::LeftPatella, CharacterBoneId::LeftKnee) &&
              parentIs(CharacterBoneId::LeftTibia, CharacterBoneId::LeftKnee) &&
              parentIs(CharacterBoneId::LeftFibula, CharacterBoneId::LeftTibia) &&
              parentIs(CharacterBoneId::LeftTarsals, CharacterBoneId::LeftAnkle) &&
              parentIs(CharacterBoneId::LeftMetatarsal5, CharacterBoneId::LeftTarsals) &&
              parentIs(CharacterBoneId::LeftToe2Distal, CharacterBoneId::LeftToe2Middle),
          "anatomical detail parent chains");
    check(parentIs(CharacterBoneId::LeftThumbProximal, CharacterBoneId::LeftMetacarpal1) &&
              parentIs(CharacterBoneId::LeftThumbDistal, CharacterBoneId::LeftThumbProximal),
          "thumb joints chain independently");

    // Joint types / anatomical limits.
    auto typeOf = [&](CharacterBoneId b) {
        const SkeletonBone* bone = skeleton.bone(b);
        return bone ? bone->joint.type : JointType::Count;
    };
    const SkeletonBone* knee = skeleton.bone(CharacterBoneId::LeftKnee);
    const SkeletonBone* ankle = skeleton.bone(CharacterBoneId::LeftAnkle);
    const SkeletonBone* mandible = skeleton.bone(CharacterBoneId::Mandible);
    const SkeletonBone* indexProx =
        skeleton.bone(CharacterBoneId::LeftIndexProximal);
    const SkeletonBone* thumbProx =
        skeleton.bone(CharacterBoneId::LeftThumbProximal);
    check(typeOf(CharacterBoneId::LeftShoulder) == JointType::BallAndSocket &&
              typeOf(CharacterBoneId::LeftElbow) == JointType::Hinge &&
              typeOf(CharacterBoneId::LeftKnee) == JointType::Hinge &&
              typeOf(CharacterBoneId::LeftWrist) == JointType::Condyloid &&
              typeOf(CharacterBoneId::Chest) == JointType::Vertebral &&
              typeOf(CharacterBoneId::LeftIndexProximal) == JointType::Hinge &&
              typeOf(CharacterBoneId::Mandible) == JointType::Hinge &&
              typeOf(CharacterBoneId::LeftThumbProximal) == JointType::Saddle,
          "joint taxonomy for major/detail bones");
    check(knee && knee->joint.limitMaxDeg.x - knee->joint.limitMinDeg.x > 100.0f &&
              ankle && ankle->joint.limitMaxDeg.x - ankle->joint.limitMinDeg.x > 50.0f &&
              ankle->joint.limitMaxDeg.z - ankle->joint.limitMinDeg.z > 30.0f &&
              mandible && mandible->joint.limitMaxDeg.x >= 25.0f &&
              indexProx && indexProx->joint.limitMinDeg.x <= -90.0f &&
              thumbProx && thumbProx->joint.limitMaxDeg.y >= 40.0f,
          "plausible joint limits for knee/ankle/mandible/fingers/thumb");

    // Independent finger articulation.
    SkeletonPose base;
    const auto baseWorld = skeleton.evaluateWorld(base);
    SkeletonPose fingerPose = base;
    fingerPose.localRotations[static_cast<size_t>(CharacterBoneId::LeftIndexProximal)] =
        glm::angleAxis(glm::radians(-45.0f), glm::vec3(1.0f, 0.0f, 0.0f));
    const auto fingerWorld = skeleton.evaluateWorld(fingerPose);
    const glm::vec3 baseIndexTip = skeleton.boneWorldPosition(
        baseWorld, CharacterBoneId::LeftIndexDistal);
    const glm::vec3 posedIndexTip = skeleton.boneWorldPosition(
        fingerWorld, CharacterBoneId::LeftIndexDistal);
    const glm::vec3 baseMiddleTip = skeleton.boneWorldPosition(
        baseWorld, CharacterBoneId::LeftMiddleDistal);
    const glm::vec3 posedMiddleTip = skeleton.boneWorldPosition(
        fingerWorld, CharacterBoneId::LeftMiddleDistal);
    const glm::vec3 baseRightTip = skeleton.boneWorldPosition(
        baseWorld, CharacterBoneId::RightIndexDistal);
    const glm::vec3 posedRightTip = skeleton.boneWorldPosition(
        fingerWorld, CharacterBoneId::RightIndexDistal);
    check(glm::length(posedIndexTip - baseIndexTip) > 0.02f,
          "left index articulation moves left distal phalanx");
    check(glm::length(posedMiddleTip - baseMiddleTip) < 1.0e-4f &&
              glm::length(posedRightTip - baseRightTip) < 1.0e-4f,
          "finger articulation is independent across digits and sides");
    SkeletonPose thumbPose = base;
    thumbPose.localRotations[static_cast<size_t>(CharacterBoneId::RightThumbProximal)] =
        glm::angleAxis(glm::radians(-30.0f), glm::vec3(0.0f, 0.0f, 1.0f));
    const auto thumbWorld = skeleton.evaluateWorld(thumbPose);
    check(glm::length(skeleton.boneWorldPosition(
                          thumbWorld, CharacterBoneId::RightThumbDistal) -
                      skeleton.boneWorldPosition(
                          baseWorld, CharacterBoneId::RightThumbDistal)) > 0.01f,
          "thumb articulates independently");

    // Detail chain propagation.
    SkeletonPose spinePose = base;
    spinePose.localRotations[static_cast<size_t>(CharacterBoneId::Spine)] =
        glm::angleAxis(glm::radians(12.0f), glm::vec3(0.0f, 0.0f, 1.0f));
    const auto spineWorld = skeleton.evaluateWorld(spinePose);
    check(glm::length(skeleton.boneWorldPosition(
                          spineWorld, CharacterBoneId::Head) -
                      skeleton.boneWorldPosition(baseWorld,
                                                 CharacterBoneId::Head)) > 0.05f &&
              glm::length(skeleton.boneWorldPosition(
                              spineWorld, CharacterBoneId::LeftIndexDistal) -
                          skeleton.boneWorldPosition(
                              baseWorld, CharacterBoneId::LeftIndexDistal)) > 0.05f &&
              glm::length(skeleton.boneWorldPosition(
                              spineWorld, CharacterBoneId::RightToe5Proximal) -
                          skeleton.boneWorldPosition(
                              baseWorld, CharacterBoneId::RightToe5Proximal)) < 1.0e-4f,
          "spine rotation propagates to head/fingers but not feet");
    SkeletonPose headPose = base;
    headPose.localRotations[static_cast<size_t>(CharacterBoneId::Head)] =
        glm::angleAxis(glm::radians(20.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    const auto headWorld = skeleton.evaluateWorld(headPose);
    check(glm::length(skeleton.boneWorldPosition(
                          headWorld, CharacterBoneId::Mandible) -
                      skeleton.boneWorldPosition(baseWorld,
                                                 CharacterBoneId::Mandible)) > 0.005f,
          "head rotation propagates to skull/mandible chain");

    // Clamping of detail joints.
    SkeletonPose clamped;
    clamped.localRotations[static_cast<size_t>(CharacterBoneId::LeftIndexProximal)] =
        glm::angleAxis(glm::radians(-150.0f), glm::vec3(1.0f, 0.0f, 0.0f));
    clamped.localRotations[static_cast<size_t>(CharacterBoneId::Mandible)] =
        glm::angleAxis(glm::radians(90.0f), glm::vec3(1.0f, 0.0f, 0.0f));
    skeleton.clampPose(clamped);
    const float fingerDeg = glm::degrees(glm::eulerAngles(
        clamped.localRotations[static_cast<size_t>(
            CharacterBoneId::LeftIndexProximal)]).x);
    const float mandibleDeg = glm::degrees(glm::eulerAngles(
        clamped.localRotations[static_cast<size_t>(CharacterBoneId::Mandible)]).x);
    check(fingerDeg >= -100.5f && fingerDeg <= 10.5f &&
              mandibleDeg >= -5.5f && mandibleDeg <= 32.5f,
          "clampPose enforces finger and mandible limits");
}

static void testCatalogues() {
    CharacterSkeleton skeleton;
    const auto rest = skeleton.restWorld();
    const auto landmarks =
        AnatomicalLandmarkCatalogue::createDefaultHuman(skeleton);
    std::string error;
    check(AnatomicalLandmarkCatalogue::validate(landmarks, &error),
          "landmark catalogue validates: " + error);
    check(landmarks.size() >= 60, "landmark catalogue is comprehensive");
    const char* requiredLandmarks[] = {
        "landmark.clavicle.left", "landmark.clavicle.right",
        "landmark.sternum_body", "landmark.rib_upper.left",
        "landmark.rib_lower.right", "landmark.scapula_spine.left",
        "landmark.elbow.left", "landmark.wrist.right",
        "landmark.knuckle_index.left", "landmark.knuckle_little.right",
        "landmark.patella.left", "landmark.ankle.right",
        "landmark.hip.left", "landmark.insertion_biceps.left",
        "landmark.insertion_achilles.right",
        "landmark.insertion_patellar_tendon.left",
        "landmark.insertion_quadriceps.right",
        "landmark.nose_tip", "landmark.eye_left", "landmark.mandible_chin"};
    for (const char* key : requiredLandmarks) {
        check(AnatomicalLandmarkCatalogue::find(landmarks, key) != nullptr,
              std::string("required landmark present: ") + key);
    }
    for (const AnatomicalLandmark& l : landmarks) {
        check(finiteVec3(l.localPosition) && l.bone != CharacterBoneId::Count,
              "landmark local position finite and bone valid");
    }

    const auto muscles = MuscleCatalogue::createDefaultHuman();
    check(MuscleCatalogue::validate(muscles, &error),
          "muscle catalogue validates: " + error);
    check(muscles.size() >= 120, "muscle catalogue covers individual muscles");
    const char* requiredMuscles[] = {
        "pectoralis_major", "pectoralis_minor", "deltoid_anterior",
        "deltoid_lateral", "deltoid_posterior", "biceps_brachii",
        "brachialis", "triceps_long_head", "triceps_lateral_head",
        "triceps_medial_head", "forearm_flexor_carpi_radialis",
        "forearm_extensor_digitorum", "brachioradialis", "trapezius",
        "latissimus_dorsi", "rhomboids", "serratus_anterior",
        "erector_spinae", "rectus_abdominis", "obliques_external",
        "obliques_internal", "transversus_abdominis", "gluteus_maximus",
        "gluteus_medius", "gluteus_minimus", "tensor_fasciae_latae",
        "rectus_femoris", "vastus_lateralis", "vastus_medialis",
        "vastus_intermedius", "biceps_femoris", "semitendinosus",
        "semimembranosus", "adductor_longus", "adductor_magnus",
        "sartorius", "gracilis", "tibialis_anterior", "tibialis_posterior",
        "gastrocnemius_medialis", "gastrocnemius_lateralis", "soleus",
        "peroneus_longus", "peroneus_brevis", "thenar", "hypothenar",
        "dorsal_interossei", "lumbricals", "frontalis", "temporalis",
        "orbicularis_oculi", "zygomaticus_major", "zygomaticus_minor",
        "risorius", "buccinator", "masseter", "orbicularis_oris",
        "mentalis", "depressor_anguli_oris", "nasalis", "platysma"};
    for (const char* base : requiredMuscles) {
        const std::string left = std::string("muscle.") + base + ".left";
        const std::string right = std::string("muscle.") + base + ".right";
        check(MuscleCatalogue::find(muscles, left.c_str()) != nullptr &&
                  MuscleCatalogue::find(muscles, right.c_str()) != nullptr,
              std::string("bilateral muscle present: ") + base);
    }
    check(MuscleCatalogue::find(muscles, "muscle.diaphragm") != nullptr,
          "diaphragm breathing muscle present");
    std::set<std::vector<float>> profileShapes;
    bool attachmentsConnect = true;
    bool finiteMuscleData = true;
    for (const MuscleDefinition& m : muscles) {
        check(m.valid(), "muscle definition valid: " + m.id);
        profileShapes.insert(m.bellyProfile);
        if (!finiteVec3(m.originLocal) || !finiteVec3(m.insertionLocal) ||
            !finiteVec3(m.fiberDirection) || !std::isfinite(m.volumeM3) ||
            !std::isfinite(m.contractionRange) || !std::isfinite(m.stretchRange) ||
            !std::isfinite(m.relaxBulge))
            finiteMuscleData = false;
        if (glm::length(m.fiberDirection) < 0.99f ||
            glm::length(m.fiberDirection) > 1.01f)
            finiteMuscleData = false;
        const glm::vec3 originWorld =
            glm::vec3(rest[static_cast<size_t>(m.originBone)] *
                      glm::vec4(m.originLocal, 1.0f));
        const glm::vec3 insertionWorld =
            glm::vec3(rest[static_cast<size_t>(m.insertionBone)] *
                      glm::vec4(m.insertionLocal, 1.0f));
        if (m.restPath.size() < 3 ||
            glm::length(m.restPath.front() - originWorld) > 1.0e-4f ||
            glm::length(m.restPath.back() - insertionWorld) > 1.0e-4f)
            attachmentsConnect = false;
    }
    check(finiteMuscleData, "muscle orientation/volume/contraction data finite");
    check(profileShapes.size() >= 3,
          "muscles use varied belly cross-section profiles (fusiform/strap/"
          "convergent/pennate), not one ellipsoid");
    check(attachmentsConnect,
          "muscle rest paths connect origin and insertion bone attachments");

    const auto tendons = TendonCatalogue::createDefaultHuman();
    check(TendonCatalogue::validate(tendons, &error),
          "tendon catalogue validates: " + error);
    check(tendons.size() >= 40, "tendon catalogue covers major tendons");
    const char* requiredTendons[] = {
        "achilles", "biceps", "triceps", "patellar", "quadriceps",
        "wrist_flexor_bundle", "wrist_extensor_bundle",
        "supraspinatus", "infraspinatus", "subscapularis", "teres_minor",
        "biceps_long_head", "plantar_fascia_tendon",
        "finger_flexor_index", "finger_flexor_thumb",
        "finger_extensor_middle", "finger_flexor_little"};
    for (const char* base : requiredTendons) {
        const std::string left = std::string("tendon.") + base + ".left";
        const std::string right = std::string("tendon.") + base + ".right";
        check(TendonCatalogue::find(tendons, left.c_str()) != nullptr &&
                  TendonCatalogue::find(tendons, right.c_str()) != nullptr,
              std::string("bilateral tendon present: ") + base);
    }
    bool tendonConnectivity = true;
    bool jointWrapping = true;
    for (const TendonDefinition& t : tendons) {
        check(t.valid(), "tendon definition valid: " + t.id);
        const glm::vec3 originWorld =
            glm::vec3(rest[static_cast<size_t>(t.originBone)] *
                      glm::vec4(t.originLocal, 1.0f));
        const glm::vec3 insertionWorld =
            glm::vec3(rest[static_cast<size_t>(t.insertionBone)] *
                      glm::vec4(t.insertionLocal, 1.0f));
        if (glm::length(t.restPath.front() - originWorld) > 1.0e-4f ||
            glm::length(t.restPath.back() - insertionWorld) > 1.0e-4f)
            tendonConnectivity = false;
        if (t.id.find("achilles") != std::string::npos ||
            t.id.find("patellar") != std::string::npos ||
            t.id.find("finger_flexor") != std::string::npos) {
            if (!t.wrapsJoint || t.restPath.size() < 4) jointWrapping = false;
        }
    }
    check(tendonConnectivity,
          "tendon paths connect stable bone attachment points");
    check(jointWrapping,
          "joint-wrapping tendons carry multi-point trajectories");

    const auto fascia = FasciaCatalogue::createDefaultHuman();
    check(FasciaCatalogue::validate(fascia, &error),
          "fascia catalogue validates: " + error);
    check(fascia.size() >= 50, "fascia/ligament catalogue comprehensive");
    const char* requiredFascia[] = {
        "fascia.fascia_lata.left", "fascia.thoracolumbar_fascia",
        "fascia.rectus_sheath.right", "fascia.palmar_aponeurosis.left",
        "fascia.plantar_aponeurosis.right", "fascia.flexor_retinaculum.left",
        "fascia.extensor_retinaculum.right", "fascia.tendon_sheath_carpal.left",
        "fascia.shoulder_capsule.left", "fascia.knee_capsule.right",
        "fascia.acl.left", "fascia.pcl.right", "fascia.mcl.left",
        "fascia.lcl.right", "fascia.ankle_lateral.left",
        "fascia.ankle_medial.right", "ligament.plantar_plate_hallux.left",
        "ligament.plantar_plate_toe5.right"};
    for (const char* id : requiredFascia) {
        check(FasciaCatalogue::find(fascia, id) != nullptr,
              std::string("required fascia/ligament present: ") + id);
    }
    std::set<uint32_t> fasciaLayers;
    for (const FasciaDefinition& f : fascia) {
        check(f.valid(), "fascia definition valid: " + f.id);
        fasciaLayers.insert(static_cast<uint32_t>(f.layer));
    }
    check(fasciaLayers.count(static_cast<uint32_t>(AnatomicalLayer::FasciaSuperficial)) &&
              fasciaLayers.count(static_cast<uint32_t>(AnatomicalLayer::FasciaDeep)) &&
              fasciaLayers.count(static_cast<uint32_t>(AnatomicalLayer::LigamentCapsule)),
          "fascia catalogue covers superficial/deep/capsule-ligament layers");
}

static void testFatSkinFaceHandsFeetPosture() {
    CharacterAnatomyProfile base = CharacterAnatomyProfile::defaultHuman();
    check(base.validate(), "default anatomy profile validates");

    // Fat distribution: regional, presets, asymmetry, preserves bone/muscle.
    FatDistribution fat = base.fat;
    fat.applyPreset(BodyTypePreset::VeryLean);
    const float leanThigh = fat.regionThickness(CharacterRegion::LeftThigh);
    const float leanVisceral = fat.visceralExpansion();
    fat.applyPreset(BodyTypePreset::Obese);
    const float obeseThigh = fat.regionThickness(CharacterRegion::LeftThigh);
    check(obeseThigh > leanThigh * 2.0f &&
              fat.visceralExpansion() > leanVisceral * 2.0f,
          "body type presets change regional/thigh and visceral fat");
    check(fat.regionThickness(CharacterRegion::Abdomen) >
              fat.regionThickness(CharacterRegion::LeftHand) &&
              fat.sideThickness(CharacterRegion::LeftThigh, true) >
                  fat.sideThickness(CharacterRegion::LeftHand, false) * 0.5f,
          "fat distribution is regional, not whole-body scaling");
    FatDistribution asym = base.fat;
    asym.overallBodyFat = 0.5f;
    asym.asymmetry = 0.8f;
    check(std::abs(asym.sideThickness(CharacterRegion::LeftThigh, true) -
                   asym.sideThickness(CharacterRegion::LeftThigh, false)) > 1.0e-4f,
          "fat asymmetry differentiates left/right thickness");

    CharacterAnatomyProfile fatProfile = base;
    fatProfile.fat.applyPreset(BodyTypePreset::Obese);
    fatProfile.fat.visceral = 0.8f;
    const auto basePrims = CharacterAnatomyBuilder::buildAll(
        CharacterSkeleton{}, base);
    const auto fatPrims = CharacterAnatomyBuilder::buildAll(
        CharacterSkeleton{}, fatProfile);
    auto layerFilter = [](AnatomicalLayer layer) {
        return std::function<bool(const CharacterPrimitive&)>(
            [layer](const CharacterPrimitive& p) { return p.layer == layer; });
    };
    auto boneA = filterPrimitives(basePrims, layerFilter(AnatomicalLayer::Bone));
    auto boneB = filterPrimitives(fatPrims, layerFilter(AnatomicalLayer::Bone));
    auto muscleA = filterPrimitives(basePrims, layerFilter(AnatomicalLayer::Muscle));
    auto muscleB = filterPrimitives(fatPrims, layerFilter(AnatomicalLayer::Muscle));
    bool bonesEqual = boneA.size() == boneB.size();
    bool musclesEqual = muscleA.size() == muscleB.size();
    for (size_t i = 0; bonesEqual && i < boneA.size(); ++i) {
        if (glm::length(boneA[i]->center - boneB[i]->center) > 1.0e-6f ||
            glm::length(boneA[i]->radii - boneB[i]->radii) > 1.0e-6f)
            bonesEqual = false;
    }
    for (size_t i = 0; musclesEqual && i < muscleA.size(); ++i) {
        if (glm::length(muscleA[i]->center - muscleB[i]->center) > 1.0e-6f ||
            glm::length(muscleA[i]->radii - muscleB[i]->radii) > 1.0e-6f)
            musclesEqual = false;
    }
    check(bonesEqual && musclesEqual,
          "fat distribution never scales or moves underlying bones/muscles");
    auto abdomenSkinBase = filterPrimitives(basePrims,
        [](const CharacterPrimitive& p) {
            return p.layer == AnatomicalLayer::SkinEpidermis &&
                   p.region == CharacterRegion::Abdomen;
        });
    auto abdomenSkinFat = filterPrimitives(fatPrims,
        [](const CharacterPrimitive& p) {
            return p.layer == AnatomicalLayer::SkinEpidermis &&
                   p.region == CharacterRegion::Abdomen;
        });
    auto boundsOf = [](const std::vector<const CharacterPrimitive*>& list) {
        glm::vec3 mn(1.0e30f), mx(-1.0e30f);
        for (const CharacterPrimitive* p : list) {
            glm::vec3 a, b;
            CharacterGeometryTemplate::computePrimitiveBounds(*p, a, b);
            mn = glm::min(mn, a);
            mx = glm::max(mx, b);
        }
        return std::pair<glm::vec3, glm::vec3>(mn, mx);
    };
    auto bBounds = boundsOf(abdomenSkinBase);
    auto fBounds = boundsOf(abdomenSkinFat);
    check(fBounds.second.z - fBounds.first.z >
              bBounds.second.z - bBounds.first.z + 0.005f &&
              fBounds.second.x - fBounds.first.x >
                  bBounds.second.x - bBounds.first.x + 0.004f,
          "fat expands abdominal skin silhouette without scaling muscle");

    // Skin parameters / wrinkle masks.
    SkinParameters skin = base.skin;
    check(skin.valid(), "default skin parameters valid");
    check(skin.regionRoughness(CharacterRegion::LeftHand) >
              skin.regionRoughness(CharacterRegion::Face) &&
              skin.regionSss(CharacterRegion::Mouth) >
                  skin.regionSss(CharacterRegion::LeftHand) &&
              skin.regionOiliness(CharacterRegion::Nose) >
                  skin.regionOiliness(CharacterRegion::LeftFoot),
          "skin region modifiers differ (palms/face/lips/nose/soles)");
    const glm::vec3 samplePoint(0.05f, 0.12f, 0.03f);
    const float wrinkleNeutral = skin.wrinkleField(
        CharacterRegion::LeftForearm, samplePoint, 0.0f, 0.0f, 0.0f, 0.0f);
    const float wrinkleBendLow = skin.wrinkleField(
        CharacterRegion::LeftForearm, samplePoint, 0.5f, 0.0f, 0.0f, 0.0f);
    const float wrinkleBendHigh = skin.wrinkleField(
        CharacterRegion::LeftForearm, samplePoint, 1.4f, 0.0f, 0.0f, 0.0f);
    const float wrinkleExpr = skin.wrinkleField(
        CharacterRegion::Face, {0.02f, 1.72f, 0.09f}, 0.0f, 0.9f, 0.0f, 0.0f);
    const float wrinkleFat = skin.wrinkleField(
        CharacterRegion::Abdomen, samplePoint, 0.0f, 0.0f, 0.035f, 0.0f);
    const float wrinklePosture = skin.wrinkleField(
        CharacterRegion::Thorax, samplePoint, 0.0f, 0.0f, 0.0f, 0.8f);
    const float wrinkleOtherPoint = skin.wrinkleField(
        CharacterRegion::LeftForearm, {0.05f, 0.125f, 0.031f}, 1.4f, 0.0f,
        0.0f, 0.0f);
    check(wrinkleNeutral == 0.0f, "wrinkle mask is zero with no physical drivers");
    check(wrinkleBendLow > 0.0f && wrinkleBendHigh >= wrinkleBendLow &&
              wrinkleExpr > 0.0f && wrinkleFat > 0.0f &&
              wrinklePosture > 0.0f,
          "wrinkles respond to joint bend, expressions, fat and posture");
    check(std::abs(wrinkleOtherPoint - wrinkleBendHigh) > 1.0e-5f ||
              wrinkleOtherPoint > 0.0f,
          "wrinkle mask has deterministic spatial crease pattern");
    check(skin.wrinkleDepthAt(CharacterRegion::LeftForearm, samplePoint, 1.4f,
                              0.0f, 0.0f, 0.0f) > 0.0f &&
              skin.wrinkleDepthAt(CharacterRegion::LeftForearm, samplePoint, 1.4f,
                                  0.0f, 0.0f, 0.0f) < 0.01f,
          "wrinkle indentation depth is bounded in metres");
    SkinParameters invalidSkin = skin;
    invalidSkin.elasticity = 5.0f;
    check(!invalidSkin.valid(), "invalid skin parameter rejected by valid()");
    invalidSkin.sanitize();
    check(invalidSkin.valid(), "skin sanitize restores valid ranges");

    // Facial parameters / expressions / eyelids / gaze / jaw / teeth.
    FacialParameters face = base.face;
    check(face.valid(), "default facial parameters valid");
    face.blinkLeft = 1.0f;
    check(face.effectiveLeftEyelidOpen() == 0.0f && face.leftEyelidContact() &&
              !face.rightEyelidContact() && face.effectiveRightEyelidOpen() > 0.5f,
          "independent left eye blink closes eyelid with contact");
    face.resetExpressions();
    face.setExpression(FacialExpression::Smile, 1.0f);
    check(face.zygomaticusMajor > 0.5f && face.risorius > 0.2f &&
              face.expressionIntensity() > 0.5f,
          "smile expression sets anatomical muscle groups");
    face.setExpression(FacialExpression::Surprise, 1.0f);
    check(face.frontalis > 0.5f && face.jawOpen > 0.3f,
          "surprise expression raises brows and opens jaw");
    face.setExpression(FacialExpression::Chew, 1.0f);
    check(face.chew > 0.5f && face.masseter > 0.3f,
          "chew expression activates masseter/temporalis groups");
    face.gazeYawDeg = 25.0f;
    check(glm::length(face.gazeDirection() - glm::vec3(0, 0, 1)) > 0.2f,
          "gaze direction responds to yaw");

    CharacterSkeleton skeleton;
    CharacterAnatomyProfile faceProfile = base;
    faceProfile.face.eyeSpacing = 1.0f;
    auto eyeA = CharacterAnatomyBuilder::buildRegion(
        skeleton, faceProfile, CharacterRegion::LeftEye);
    faceProfile.face.eyeSpacing = 1.35f;
    auto eyeB = CharacterAnatomyBuilder::buildRegion(
        skeleton, faceProfile, CharacterRegion::LeftEye);
    auto scleraA = filterPrimitives(eyeA, [](const CharacterPrimitive& p) {
        return p.style == CharacterMaterialStyle::EyeSclera;
    });
    auto scleraB = filterPrimitives(eyeB, [](const CharacterPrimitive& p) {
        return p.style == CharacterMaterialStyle::EyeSclera;
    });
    check(scleraA.size() == 1 && scleraB.size() == 1 &&
              std::abs(scleraB[0]->center.x) >
                  std::abs(scleraA[0]->center.x) + 0.005f,
          "eye spacing moves eyeball geometry");
    // Gaze moves iris/pupil.
    faceProfile = base;
    faceProfile.face.gazeYawDeg = 0.0f;
    auto gazeA = CharacterAnatomyBuilder::buildRegion(
        skeleton, faceProfile, CharacterRegion::LeftEye);
    faceProfile.face.gazeYawDeg = 35.0f;
    auto gazeB = CharacterAnatomyBuilder::buildRegion(
        skeleton, faceProfile, CharacterRegion::LeftEye);
    auto irisA = filterPrimitives(gazeA, [](const CharacterPrimitive& p) {
        return p.style == CharacterMaterialStyle::EyeIris;
    });
    auto irisB = filterPrimitives(gazeB, [](const CharacterPrimitive& p) {
        return p.style == CharacterMaterialStyle::EyeIris;
    });
    check(irisA.size() == 1 && irisB.size() == 1 &&
              irisB[0]->center.x > irisA[0]->center.x + 0.001f,
          "gaze moves iris and pupil geometry");
    // Eyelid contact geometry at blink 1.
    faceProfile = base;
    faceProfile.face.blinkLeft = 0.0f;
    auto lidsOpen = CharacterAnatomyBuilder::buildRegion(
        skeleton, faceProfile, CharacterRegion::LeftEye);
    faceProfile.face.blinkLeft = 1.0f;
    auto lidsClosed = CharacterAnatomyBuilder::buildRegion(
        skeleton, faceProfile, CharacterRegion::LeftEye);
    auto sclera = filterPrimitives(lidsOpen, [](const CharacterPrimitive& p) {
        return p.style == CharacterMaterialStyle::EyeSclera;
    });
    const glm::vec3 eyeCenter = sclera.empty() ? glm::vec3(0) : sclera[0]->center;
    auto lidPair = [&](const std::vector<CharacterPrimitive>& list,
                       const CharacterPrimitive*& upper,
                       const CharacterPrimitive*& lower) {
        upper = nullptr;
        lower = nullptr;
        for (const CharacterPrimitive& p : list) {
            if (p.layer != AnatomicalLayer::SkinEpidermis) continue;
            if (p.style != CharacterMaterialStyle::SkinEpidermis) continue;
            if (std::abs(p.center.x - eyeCenter.x) > 0.025f) continue;
            if (p.center.z < eyeCenter.z + 0.0005f) continue;
            if (std::abs(p.radii.y - 0.007f) > 0.0015f) continue;
            if (p.center.y > eyeCenter.y) upper = &p;
            else lower = &p;
        }
    };
    const CharacterPrimitive *openUpper = nullptr, *openLower = nullptr;
    const CharacterPrimitive *closedUpper = nullptr, *closedLower = nullptr;
    lidPair(lidsOpen, openUpper, openLower);
    lidPair(lidsClosed, closedUpper, closedLower);
    bool closedContact = closedUpper && closedLower &&
        (closedUpper->center.y - closedUpper->radii.y) <=
            (eyeCenter.y + 0.0008f) &&
        (closedLower->center.y + closedLower->radii.y) >=
            (eyeCenter.y - 0.0008f);
    bool openGap = openUpper && openLower &&
        (openUpper->center.y - openUpper->radii.y) >
            (openLower->center.y + openLower->radii.y) + 0.008f;
    check(closedContact, "closed eyelids meet/overlap at eye center (contact)");
    check(openGap, "open eyelids leave a clear eye opening");
    // Jaw open moves mandible-side teeth and lower lip.
    faceProfile = base;
    faceProfile.face.jawOpen = 0.0f;
    auto mouthClosed = CharacterAnatomyBuilder::buildRegion(
        skeleton, faceProfile, CharacterRegion::Mouth);
    faceProfile.face.jawOpen = 1.0f;
    auto mouthOpen = CharacterAnatomyBuilder::buildRegion(
        skeleton, faceProfile, CharacterRegion::Mouth);
    auto mandibleTeeth = [](const std::vector<CharacterPrimitive>& list) {
        std::vector<const CharacterPrimitive*> out;
        for (const CharacterPrimitive& p : list) {
            if (p.layer == AnatomicalLayer::TeethGums &&
                p.style == CharacterMaterialStyle::Teeth &&
                p.bone == CharacterBoneId::Mandible)
                out.push_back(&p);
        }
        return out;
    };
    auto teethClosed = mandibleTeeth(mouthClosed);
    auto teethOpen = mandibleTeeth(mouthOpen);
    check(!teethClosed.empty() && teethClosed.size() == teethOpen.size(),
          "individual teeth geometry present for both dental arches");
    float maxToothDrop = 0.0f;
    for (size_t i = 0; i < teethClosed.size(); ++i) {
        maxToothDrop = std::max(maxToothDrop,
            teethClosed[i]->center.y - teethOpen[i]->center.y);
    }
    check(maxToothDrop > 0.003f, "jaw opening moves mandible/lower teeth down");
    // Smile raises mouth corners.
    faceProfile = base;
    faceProfile.face.resetExpressions();
    auto mouthNeutral = CharacterAnatomyBuilder::buildRegion(
        skeleton, faceProfile, CharacterRegion::Mouth);
    faceProfile.face.setExpression(FacialExpression::Smile, 1.0f);
    auto mouthSmile = CharacterAnatomyBuilder::buildRegion(
        skeleton, faceProfile, CharacterRegion::Mouth);
    auto corners = [](const std::vector<CharacterPrimitive>& list) {
        float maxY = -1.0e9f;
        for (const CharacterPrimitive& p : list) {
            if (p.layer != AnatomicalLayer::SkinEpidermis) continue;
            if (std::abs(p.center.x) < 0.017f) continue;
            maxY = std::max(maxY, p.center.y);
        }
        return maxY;
    };
    check(corners(mouthSmile) > corners(mouthNeutral) + 0.001f ||
              !primitivesEqual(mouthSmile, mouthNeutral),
          "smile expression deforms mouth corner geometry");
    // Asymmetry changes one side.
    faceProfile = base;
    faceProfile.face.asymmetry = 0.0f;
    auto faceSym = CharacterAnatomyBuilder::buildRegion(
        skeleton, faceProfile, CharacterRegion::Face);
    faceProfile.face.asymmetry = 0.8f;
    auto faceAsym = CharacterAnatomyBuilder::buildRegion(
        skeleton, faceProfile, CharacterRegion::Face);
    check(!primitivesEqual(faceSym, faceAsym),
          "facial asymmetry deforms face geometry");

    // Hands.
    HandParameters hand;
    check(hand.valid(), "default hand parameters valid");
    hand.setGesture(HandGesture::Fist);
    const float fistCurl = hand.maximumCurl();
    hand.setGesture(HandGesture::Open);
    check(fistCurl > hand.maximumCurl() + 0.5f,
          "fist gesture curls fingers more than open hand");
    hand.setGesture(HandGesture::Pinch);
    check(hand.thumbOpposition > 0.5f &&
              hand.fingers[1].proximalCurl > 0.2f,
          "pinch gesture combines thumb opposition and index curl");
    hand.setGesture(HandGesture::Point);
    check(hand.fingers[1].proximalCurl < 0.2f &&
              hand.fingers[2].proximalCurl > 1.0f,
          "point gesture leaves index extended and curls other fingers");
    CharacterAnatomyProfile handProfile = base;
    handProfile.leftHand.setGesture(HandGesture::Open);
    auto handOpen = CharacterAnatomyBuilder::buildRegion(
        skeleton, handProfile, CharacterRegion::LeftIndexFinger);
    auto handOpenOther = CharacterAnatomyBuilder::buildRegion(
        skeleton, handProfile, CharacterRegion::LeftMiddleFinger);
    handProfile.leftHand.setGesture(HandGesture::Fist);
    auto handFist = CharacterAnatomyBuilder::buildRegion(
        skeleton, handProfile, CharacterRegion::LeftIndexFinger);
    auto handFistOther = CharacterAnatomyBuilder::buildRegion(
        skeleton, handProfile, CharacterRegion::LeftMiddleFinger);
    check(!primitivesEqual(handOpen, handFist) &&
              !primitivesEqual(handOpenOther, handFistOther),
          "hand gestures deform finger geometry");
    // Individual finger curl independence and length scaling.
    handProfile = base;
    handProfile.leftHand.fingers[1].proximalCurl = 0.1f;
    auto idxA = CharacterAnatomyBuilder::buildRegion(
        skeleton, handProfile, CharacterRegion::LeftIndexFinger);
    auto midA = CharacterAnatomyBuilder::buildRegion(
        skeleton, handProfile, CharacterRegion::LeftMiddleFinger);
    handProfile.leftHand.fingers[1].proximalCurl = 1.2f;
    auto idxB = CharacterAnatomyBuilder::buildRegion(
        skeleton, handProfile, CharacterRegion::LeftIndexFinger);
    auto midB = CharacterAnatomyBuilder::buildRegion(
        skeleton, handProfile, CharacterRegion::LeftMiddleFinger);
    check(!primitivesEqual(idxA, idxB) && primitivesEqual(midA, midB),
          "individual finger curl is independent");
    handProfile = base;
    handProfile.leftHand.fingers[1].lengthScale = 1.0f;
    auto idxLenA = CharacterAnatomyBuilder::buildRegion(
        skeleton, handProfile, CharacterRegion::LeftIndexFinger);
    handProfile.leftHand.fingers[1].lengthScale = 1.4f;
    auto idxLenB = CharacterAnatomyBuilder::buildRegion(
        skeleton, handProfile, CharacterRegion::LeftIndexFinger);
    auto boundsIdxA = boundsOf(filterPrimitives(idxLenA,
        [](const CharacterPrimitive& p) {
            return p.layer == AnatomicalLayer::SkinEpidermis;
        }));
    auto boundsIdxB = boundsOf(filterPrimitives(idxLenB,
        [](const CharacterPrimitive& p) {
            return p.layer == AnatomicalLayer::SkinEpidermis;
        }));
    check(boundsIdxB.first.y < boundsIdxA.first.y - 0.005f,
          "finger length scale lengthens finger geometry");
    // Thumb opposition.
    handProfile = base;
    handProfile.leftHand.thumbOpposition = 0.0f;
    auto thumbA = CharacterAnatomyBuilder::buildRegion(
        skeleton, handProfile, CharacterRegion::LeftThumb);
    handProfile.leftHand.thumbOpposition = 0.9f;
    auto thumbB = CharacterAnatomyBuilder::buildRegion(
        skeleton, handProfile, CharacterRegion::LeftThumb);
    check(!primitivesEqual(thumbA, thumbB),
          "thumb opposition moves thumb geometry");
    // Tendon visibility affects tendon radius.
    handProfile = base;
    handProfile.leftHand.tendonVisibility = 0.0f;
    auto tendonA = CharacterAnatomyBuilder::buildRegion(
        skeleton, handProfile, CharacterRegion::LeftIndexFinger);
    handProfile.leftHand.tendonVisibility = 1.0f;
    auto tendonB = CharacterAnatomyBuilder::buildRegion(
        skeleton, handProfile, CharacterRegion::LeftIndexFinger);
    auto tendonsA = filterPrimitives(tendonA, [](const CharacterPrimitive& p) {
        return p.layer == AnatomicalLayer::Tendon;
    });
    auto tendonsB = filterPrimitives(tendonB, [](const CharacterPrimitive& p) {
        return p.layer == AnatomicalLayer::Tendon;
    });
    check(!tendonsA.empty() && tendonsA.size() == tendonsB.size() &&
              tendonsB[0]->radii.x > tendonsA[0]->radii.x + 0.0005f,
          "finger tendons follow phalanges and respond to tendon visibility");
    // Nails.
    auto allHand = CharacterAnatomyBuilder::buildRegion(
        skeleton, base, CharacterRegion::LeftIndexFinger);
    auto nails = filterPrimitives(allHand, [](const CharacterPrimitive& p) {
        return p.layer == AnatomicalLayer::Nails;
    });
    check(!nails.empty() && nails[0]->style == CharacterMaterialStyle::Nail,
          "fingernail primitives generated with nail material");

    // Feet.
    FootParameters foot;
    check(foot.valid(), "default foot parameters valid");
    CharacterAnatomyProfile footProfile = base;
    footProfile.leftFoot.archHeight = 0.0f;
    auto footFlat = CharacterAnatomyBuilder::buildRegion(
        skeleton, footProfile, CharacterRegion::LeftFoot);
    footProfile.leftFoot.archHeight = 1.0f;
    auto footHigh = CharacterAnatomyBuilder::buildRegion(
        skeleton, footProfile, CharacterRegion::LeftFoot);
    auto footFlatSkin = filterPrimitives(footFlat, [](const CharacterPrimitive& p) {
        return p.layer == AnatomicalLayer::SkinEpidermis;
    });
    auto footHighSkin = filterPrimitives(footHigh, [](const CharacterPrimitive& p) {
        return p.layer == AnatomicalLayer::SkinEpidermis;
    });
    auto instepTop = [](const std::vector<const CharacterPrimitive*>& list) {
        float top = -1.0e9f;
        for (const CharacterPrimitive* p : list) {
            if (p->center.z < -0.02f || p->center.z > 0.04f) continue;
            if (p->center.y > 0.08f) continue;
            top = std::max(top, p->center.y + p->radii.y);
        }
        return top;
    };
    const float flatInstep = instepTop(footFlatSkin);
    const float highInstep = instepTop(footHighSkin);
    const auto flatBounds = boundsOf(footFlatSkin);
    check(highInstep > flatInstep + 0.003f &&
              flatBounds.first.y > -0.02f && flatBounds.first.y < 0.02f,
          "foot arch changes instep height while keeping sole near ground");
    footProfile = base;
    footProfile.leftFoot.toeLengthScale[1] = 1.0f;
    auto toeA = CharacterAnatomyBuilder::buildRegion(
        skeleton, footProfile, CharacterRegion::LeftFootToes);
    footProfile.leftFoot.toeLengthScale[1] = 1.5f;
    auto toeB = CharacterAnatomyBuilder::buildRegion(
        skeleton, footProfile, CharacterRegion::LeftFootToes);
    auto allPrim = [](const CharacterPrimitive&) { return true; };
    auto toeBoundsA = boundsOf(filterPrimitives(toeA, allPrim));
    auto toeBoundsB = boundsOf(filterPrimitives(toeB, allPrim));
    check(toeBoundsB.second.z > toeBoundsA.second.z + 0.008f,
          "toe length scale lengthens toe geometry");
    footProfile = base;
    footProfile.leftFoot.toeCurl.fill(0.0f);
    auto toeCurlA = CharacterAnatomyBuilder::buildRegion(
        skeleton, footProfile, CharacterRegion::LeftFootToes);
    footProfile.leftFoot.toeCurl.fill(0.6f);
    auto toeCurlB = CharacterAnatomyBuilder::buildRegion(
        skeleton, footProfile, CharacterRegion::LeftFootToes);
    check(!primitivesEqual(toeCurlA, toeCurlB),
          "toe curl deforms toe geometry");
    auto toeNails = filterPrimitives(toeCurlA, [](const CharacterPrimitive& p) {
        return p.layer == AnatomicalLayer::Nails;
    });
    check(toeNails.size() >= 5, "toenail primitives generated per toe");

    // Posture conversion.
    PostureParameters posture;
    check(posture.valid() && posture.neutral(), "neutral posture valid");
    posture.forwardHeadDeg = 25.0f;
    posture.roundedShouldersDeg = 20.0f;
    posture.thoracicKyphosisDeg = 20.0f;
    posture.lumbarLordosisDeg = 15.0f;
    posture.pelvicTiltDeg = 8.0f;
    posture.kneeValgusDeg = 10.0f;
    posture.footRotationDeg = 12.0f;
    SkeletonPose neutralPose;
    SkeletonPose posturePose;
    posture.applyToPose(posturePose);
    const auto neutralWorld = skeleton.evaluateWorld(neutralPose);
    const auto postureWorld = skeleton.evaluateWorld(posturePose);
    check(skeleton.boneWorldPosition(postureWorld, CharacterBoneId::Head).z >
              skeleton.boneWorldPosition(neutralWorld, CharacterBoneId::Head).z +
                  0.02f &&
              skeleton.boneWorldPosition(postureWorld, CharacterBoneId::LeftShoulder).z >
                  skeleton.boneWorldPosition(neutralWorld,
                                             CharacterBoneId::LeftShoulder).z +
                      0.005f,
          "posture offsets forward head and rounded shoulders");
    check(finiteQuat(posturePose.localRotations[static_cast<size_t>(
              CharacterBoneId::LeftAnkle)]) &&
              std::abs(posturePose.localRotations[static_cast<size_t>(
                  CharacterBoneId::LeftHip)][0]) < 1.0f,
          "posture produces bounded skeletal rotations");
    PostureParameters badPosture;
    badPosture.forwardHeadDeg = 999.0f;
    check(!badPosture.valid(), "out-of-range posture rejected");
    badPosture.sanitize();
    check(badPosture.valid(), "posture sanitize restores valid range");

    // Body proportions / asymmetry.
    BodyProportions prop;
    check(prop.valid(), "default proportions valid");
    prop.applyBodyType(BodyTypePreset::Muscular);
    check(prop.muscleVolumeScale > 1.3f && prop.shoulderWidth > 0.44f,
          "body type preset changes proportions/muscle volume");
    prop.muscleVolumeAsymmetry = 0.6f;
    prop.armLengthAsymmetry = 0.5f;
    prop.legLengthAsymmetry = 0.4f;
    prop.shoulderHeightAsymmetry = 0.5f;
    check(prop.muscleVolumeForSide(true) > prop.muscleVolumeForSide(false) &&
              prop.armLengthForSide(true) > prop.armLengthForSide(false) &&
              prop.legLengthForSide(true) > prop.legLengthForSide(false) &&
              prop.shoulderHeightOffsetForSide(true) >
                  prop.shoulderHeightOffsetForSide(false),
          "limb/shoulder/muscle asymmetry controls sides");
    BodyProportions badProp = prop;
    badProp.height = 50.0f;
    check(!badProp.valid(), "out-of-range proportions rejected");
    badProp.sanitize();
    check(badProp.valid(), "proportions sanitize restores valid ranges");
}

static void testProfileVisualizationAndPresets() {
    CharacterAnatomyProfile profile = CharacterAnatomyProfile::defaultHuman();
    std::string error;
    check(profile.validate(&error), "profile validates: " + error);
    const std::string originalJson = documentJsonString(profile.toJson());
    CharacterAnatomyProfile roundtrip;
    check(roundtrip.fromJson(profile.toJson(), &error),
          "profile JSON round-trip loads: " + error);
    check(documentJsonString(roundtrip.toJson()) == originalJson &&
              roundtrip.contentHash() == profile.contentHash(),
          "profile JSON and hash deterministic");
    CharacterAnatomyProfile edited = profile;
    edited.fat.overallBodyFat = 0.42f;
    edited.fat.abdominal = 0.7f;
    edited.skin.wrinkleDepth = 0.6f;
    edited.face.noseTipProjection = 0.85f;
    edited.face.setExpression(FacialExpression::Smile, 0.7f);
    edited.leftHand.setGesture(HandGesture::Pinch);
    edited.leftHand.fingers[2].lengthScale = 1.2f;
    edited.rightFoot.toeLengthScale[3] = 1.3f;
    edited.rightFoot.archHeight = 0.7f;
    edited.posture.forwardHeadDeg = 18.0f;
    edited.proportions.shoulderWidth = 0.45f;
    edited.proportions.muscleVolumeScale = 1.25f;
    edited.muscleVolumeOverrides["muscle.biceps_brachii.left"] = 1.3f;
    edited.muscleRadiusOverrides["muscle.trapezius.left"] = 1.1f;
    edited.muscleContractionOverrides["muscle.soleus.left"] = 0.26f;
    edited.breathingRateHz = 0.4f;
    edited.heartbeatAmplitude = 0.3f;
    edited.posturalSwayAmplitude = 0.5f;
    edited.visualizationMode = CharacterVisualizationMode::Muscles;
    edited.setLayerVisible(AnatomicalLayer::Bone, false);
    CharacterAnatomyProfile editedRoundtrip;
    check(editedRoundtrip.fromJson(edited.toJson(), &error),
          "edited profile JSON round-trip loads: " + error);
    check(closef(editedRoundtrip.fat.overallBodyFat, 0.42f) &&
              closef(editedRoundtrip.fat.abdominal, 0.7f) &&
              closef(editedRoundtrip.skin.wrinkleDepth, 0.6f) &&
              closef(editedRoundtrip.face.noseTipProjection, 0.85f) &&
              closef(editedRoundtrip.face.zygomaticusMajor,
                     edited.face.zygomaticusMajor) &&
              editedRoundtrip.leftHand.gesture == HandGesture::Pinch &&
              closef(editedRoundtrip.leftHand.fingers[2].lengthScale, 1.2f) &&
              closef(editedRoundtrip.rightFoot.toeLengthScale[3], 1.3f) &&
              closef(editedRoundtrip.rightFoot.archHeight, 0.7f) &&
              closef(editedRoundtrip.posture.forwardHeadDeg, 18.0f) &&
              closef(editedRoundtrip.proportions.shoulderWidth, 0.45f) &&
              closef(editedRoundtrip.proportions.muscleVolumeScale, 1.25f) &&
              closef(editedRoundtrip.muscleVolumeScaleFor(
                         "muscle.biceps_brachii.left", 1.0f), 1.3f) &&
              closef(editedRoundtrip.muscleRadiusScaleFor(
                         "muscle.trapezius.left"), 1.1f) &&
              closef(editedRoundtrip.muscleContractionRangeFor(
                         "muscle.soleus.left", 0.3f), 0.26f) &&
              closef(editedRoundtrip.breathingRateHz, 0.4f) &&
              closef(editedRoundtrip.heartbeatAmplitude, 0.3f) &&
              closef(editedRoundtrip.posturalSwayAmplitude, 0.5f) &&
              editedRoundtrip.visualizationMode ==
                  CharacterVisualizationMode::Muscles &&
              !editedRoundtrip.layerVisible(AnatomicalLayer::Bone),
          "profile JSON preserves edited anatomy fields and overrides");
    check(edited.contentHash() != profile.contentHash(),
          "profile content hash changes with anatomy edit");
    geojson::Value minimal;
    std::string parseError;
    check(geojson::parse("{}", minimal, parseError),
          "parse empty JSON for profile defaults");
    CharacterAnatomyProfile defaults;
    check(defaults.fromJson(minimal, &error),
          "profile fromJson defaults missing fields");
    geojson::Value badNode;
    check(geojson::parse("{\"fat\":{\"overallBodyFat\":2.0}}", badNode,
                         parseError),
          "parse invalid profile JSON");
    CharacterAnatomyProfile rejected;
    check(!rejected.fromJson(badNode, &error),
          "profile fromJson rejects out-of-range values");
    CharacterAnatomyProfile invalid = profile;
    invalid.fat.overallBodyFat = 2.0f;
    check(!invalid.validate(), "profile validate rejects out-of-range fat");
    invalid = profile;
    invalid.face.eyeSize = 9.0f;
    check(!invalid.validate(), "profile validate rejects out-of-range face");
    invalid = profile;
    invalid.posture.forwardHeadDeg = 200.0f;
    check(!invalid.validate(), "profile validate rejects out-of-range posture");

    // CharacterDefinition JSON backwards compatibility and hash.
    CharacterDefinition definition = CharacterDefinition::defaultHuman();
    check(definition.validate(&error), "default definition validates");
    check(definition.regionTemplates.size() == kCharacterRegionCount,
          "definition covers all granular regions");
    geojson::Value legacyJson = definition.toJson();
    for (auto it = legacyJson.object.begin(); it != legacyJson.object.end();
         ++it) {
        if (it->first == "anatomy") {
            legacyJson.object.erase(it);
            break;
        }
    }
    CharacterDefinition legacy;
    check(legacy.fromJson(legacyJson, &error),
          "legacy definition JSON without anatomy/granular defaults loads: " +
              error);
    check(legacy.anatomy.contentHash() ==
              CharacterAnatomyProfile::defaultHuman().contentHash(),
          "legacy definition loads default anatomy profile");
    CharacterDefinition editedDef = definition;
    editedDef.anatomy.face.noseTipProjection = 0.9f;
    check(editedDef.contentHash() != definition.contentHash(),
          "definition content hash includes anatomy profile");
    CharacterDefinition roundtripDef;
    check(roundtripDef.fromJson(definition.toJson(), &error) &&
              roundtripDef.contentHash() == definition.contentHash(),
          "definition with anatomy JSON round-trip deterministic");

    // Visualization modes and layer masks.
    std::set<std::string> modeKeys;
    for (size_t i = 0; i < kCharacterVisualizationModeCount; ++i) {
        const auto mode = static_cast<CharacterVisualizationMode>(i);
        CharacterVisualizationMode parsed;
        check(characterVisualizationModeFromKey(
                  characterVisualizationModeKey(mode), parsed) &&
                  parsed == mode,
              "visualization mode key round-trip");
        modeKeys.insert(characterVisualizationModeKey(mode));
        check(characterVisualizationLayerMask(mode) != 0u,
              "visualization mode has non-empty layer mask");
    }
    check(modeKeys.size() == kCharacterVisualizationModeCount,
          "visualization mode keys unique");
    const uint32_t complete = characterVisualizationLayerMask(
        CharacterVisualizationMode::Complete);
    check(characterVisualizationShowsLayer(CharacterVisualizationMode::Complete,
                                           AnatomicalLayer::SkinEpidermis) &&
              characterVisualizationShowsLayer(CharacterVisualizationMode::Complete,
                                               AnatomicalLayer::Eye) &&
              characterVisualizationShowsLayer(CharacterVisualizationMode::Complete,
                                               AnatomicalLayer::Nails) &&
              !characterVisualizationShowsLayer(CharacterVisualizationMode::Complete,
                                                AnatomicalLayer::Bone) &&
              !characterVisualizationShowsLayer(CharacterVisualizationMode::Complete,
                                                AnatomicalLayer::Muscle),
          "complete mode shows surface tissues, not internal layers");
    check(characterVisualizationLayerMask(CharacterVisualizationMode::Skeleton) ==
              anatomicalLayerBit(AnatomicalLayer::Bone) &&
              characterVisualizationLayerMask(CharacterVisualizationMode::Muscles) ==
                  anatomicalLayerBit(AnatomicalLayer::Muscle) &&
              characterVisualizationLayerMask(CharacterVisualizationMode::Tendons) ==
                  anatomicalLayerBit(AnatomicalLayer::Tendon),
          "skeleton/muscle/tendon modes isolate their layers");
    check(characterVisualizationShowsLayer(CharacterVisualizationMode::Fascia,
                                           AnatomicalLayer::FasciaDeep) &&
              characterVisualizationShowsLayer(CharacterVisualizationMode::Fascia,
                                               AnatomicalLayer::LigamentCapsule) &&
              characterVisualizationShowsLayer(CharacterVisualizationMode::Fat,
                                               AnatomicalLayer::VisceralFat) &&
              characterVisualizationShowsLayer(CharacterVisualizationMode::Facial,
                                               AnatomicalLayer::FacialFatCartilage) &&
              characterVisualizationShowsLayer(CharacterVisualizationMode::Hand,
                                               AnatomicalLayer::Nails) &&
              characterVisualizationShowsLayer(CharacterVisualizationMode::Foot,
                                               AnatomicalLayer::Tendon),
          "fascia/fat/facial/hand/foot modes include required layers");
    (void)complete;
    CharacterAnatomyProfile maskProfile = profile;
    maskProfile.visualizationMode = CharacterVisualizationMode::Muscles;
    maskProfile.setLayerVisible(AnatomicalLayer::Muscle, false);
    check(maskProfile.effectiveLayerMask() == 0u,
          "layer toggles combine with visualization mode mask");
    maskProfile.setLayerVisible(AnatomicalLayer::Muscle, true);
    maskProfile.setLayerVisible(AnatomicalLayer::Bone, false);
    check(maskProfile.effectiveLayerMask() ==
              anatomicalLayerBit(AnatomicalLayer::Muscle),
          "effective mask combines mode and visible layer mask");

    // Pose/expression preset catalogue.
    CharacterSkeleton skeleton;
    SkeletonPose neutral;
    HandParameters leftHand;
    HandParameters rightHand;
    FacialParameters face;
    PosePresetCatalogue::apply(PosePreset::Neutral, neutral, &leftHand,
                               &rightHand, &face);
    const auto neutralWorld = skeleton.evaluateWorld(neutral);
    const glm::vec3 neutralWrist =
        skeleton.boneWorldPosition(neutralWorld, CharacterBoneId::LeftWrist);
    const glm::vec3 neutralPelvis =
        skeleton.boneWorldPosition(neutralWorld, CharacterBoneId::Pelvis);
    for (size_t i = 0; i < kPosePresetCount; ++i) {
        const auto preset = static_cast<PosePreset>(i);
        PosePreset parsed;
        check(posePresetFromKey(posePresetKey(preset), parsed) &&
                  parsed == preset,
              "pose preset key round-trip");
        SkeletonPose pose;
        HandParameters lh, rh;
        FacialParameters fp;
        PosePresetCatalogue::apply(preset, pose, &lh, &rh, &fp);
        bool finite = finiteVec3(pose.rootPosition) &&
                      finiteQuat(pose.rootRotation);
        for (size_t b = 0; b < kCharacterBoneCount; ++b) {
            if (!finiteQuat(pose.localRotations[b]) ||
                !finiteVec3(pose.localOffsets[b]))
                finite = false;
        }
        check(finite, "pose preset produces finite pose: " +
                          std::string(posePresetKey(preset)));
        if (preset == PosePreset::ArmsRaised) {
            const auto world = skeleton.evaluateWorld(pose);
            const glm::vec3 wrist = skeleton.boneWorldPosition(
                world, CharacterBoneId::LeftWrist);
            check(wrist.y > neutralWrist.y + 0.10f,
                  "arms raised preset raises wrists");
        }
        if (preset == PosePreset::Squatting || preset == PosePreset::Sitting) {
            const auto world = skeleton.evaluateWorld(pose);
            check(skeleton.boneWorldPosition(world, CharacterBoneId::Pelvis).y <
                      neutralPelvis.y - 0.15f,
                  "squat/sit preset lowers pelvis");
        }
        if (preset == PosePreset::ClosedFist)
            check(lh.gesture == HandGesture::Fist &&
                      rh.gesture == HandGesture::Fist,
                  "closed fist preset sets fist gesture");
        if (preset == PosePreset::OpenHand)
            check(lh.gesture == HandGesture::Open &&
                      rh.gesture == HandGesture::Open,
                  "open hand preset sets open gesture");
        if (preset == PosePreset::Smile)
            check(fp.zygomaticusMajor > 0.5f, "smile preset sets expression");
        if (preset == PosePreset::Surprise)
            check(fp.frontalis > 0.5f && fp.jawOpen > 0.25f,
                  "surprise preset sets surprise expression");
    }

    // Validation cameras.
    const auto cameras = CharacterAnatomyValidation::cameraViews();
    check(cameras.size() >= 11, "validation camera set covers all views");
    const char* cameraKeys[] = {
        "front", "back", "left", "right", "three-quarter", "top",
        "closeup-face", "closeup-hand-left", "closeup-hand-right",
        "closeup-foot-left", "closeup-foot-right"};
    for (const char* key : cameraKeys) {
        const CharacterValidationCamera* cam =
            CharacterAnatomyValidation::findCamera(key);
        check(cam != nullptr && CharacterAnatomyValidation::validateCamera(*cam),
              std::string("validation camera valid: ") + key);
    }
    check(CharacterAnatomyValidation::validateProfile(profile),
          "validation profile check passes");
    CharacterAnatomyProfile badProfile = profile;
    badProfile.posture.kneeValgusDeg = 90.0f;
    check(!CharacterAnatomyValidation::validateProfile(badProfile),
          "validation profile check rejects invalid profile");
}

static void testMultilayerSdfAndDeformation() {
    CharacterSkeleton skeleton;
    CharacterAnatomyProfile profile = CharacterAnatomyProfile::defaultHuman();
    const auto prims = CharacterAnatomyBuilder::buildAll(skeleton, profile);
    auto boundsOf = [](const std::vector<const CharacterPrimitive*>& list) {
        glm::vec3 mn(1.0e30f), mx(-1.0e30f);
        for (const CharacterPrimitive* p : list) {
            glm::vec3 a, b;
            CharacterGeometryTemplate::computePrimitiveBounds(*p, a, b);
            mn = glm::min(mn, a);
            mx = glm::max(mx, b);
        }
        return std::pair<glm::vec3, glm::vec3>(mn, mx);
    };
    check(prims.size() > 900, "anatomy builder produces detailed primitive set");
    std::array<uint32_t, kAnatomicalLayerCount> layerCounts{};
    std::array<uint32_t, kCharacterMaterialStyleCount> styleCounts{};
    bool allFinite = true;
    bool anyRoundedBox = false;
    bool anyBlend = false;
    for (const CharacterPrimitive& p : prims) {
        layerCounts[static_cast<size_t>(p.layer)]++;
        styleCounts[static_cast<size_t>(p.style)]++;
        if (!primitiveFinite(p)) allFinite = false;
        if (p.kind == CharacterPrimitiveKind::RoundedBox) anyRoundedBox = true;
        if (p.blendRadius > 0.0f) anyBlend = true;
    }
    check(allFinite, "all generated primitives have finite transforms/radii");
    for (size_t i = 0; i < kAnatomicalLayerCount; ++i) {
        check(layerCounts[i] > 0,
              std::string("tissue layer has primitives: ") +
                  anatomicalLayerKey(static_cast<AnatomicalLayer>(i)));
    }
    check(anyRoundedBox, "rounded-box primitives used for anatomical blocks");
    check(anyBlend, "per-primitive smooth blend radii present");
    const CharacterMaterialStyle requiredStyles[] = {
        CharacterMaterialStyle::Bone, CharacterMaterialStyle::Muscle,
        CharacterMaterialStyle::Tendon, CharacterMaterialStyle::Fascia,
        CharacterMaterialStyle::Ligament, CharacterMaterialStyle::Fat,
        CharacterMaterialStyle::VisceralFat, CharacterMaterialStyle::Teeth,
        CharacterMaterialStyle::Gums, CharacterMaterialStyle::Nail,
        CharacterMaterialStyle::Cartilage, CharacterMaterialStyle::EyeSclera,
        CharacterMaterialStyle::EyeIris, CharacterMaterialStyle::EyePupil,
        CharacterMaterialStyle::SkinEpidermis,
        CharacterMaterialStyle::SkinDermis, CharacterMaterialStyle::Tongue};
    for (CharacterMaterialStyle style : requiredStyles) {
        check(styleCounts[static_cast<size_t>(style)] > 0,
              std::string("material style present: ") +
                  characterMaterialStyleDisplayName(style));
    }
    check(static_cast<uint32_t>(CharacterMaterialStyle::Skin) == 0 &&
              static_cast<uint32_t>(CharacterMaterialStyle::Eye) == 5 &&
              static_cast<uint32_t>(CharacterMaterialStyle::Bone) == 6,
          "legacy material style enum values preserved");
    check(characterMaterialStyleForLayer(AnatomicalLayer::Bone) ==
              CharacterMaterialStyle::Bone &&
              characterMaterialStyleForLayer(AnatomicalLayer::VisceralFat) ==
                  CharacterMaterialStyle::VisceralFat,
          "layer-to-style mapping");
    // Every stable bone has at least one bone primitive.
    std::array<bool, kCharacterBoneCount> boneCovered{};
    for (const CharacterPrimitive& p : prims) {
        if (p.layer == AnatomicalLayer::Bone)
            boneCovered[static_cast<size_t>(p.bone)] = true;
    }
    bool allBonesCovered = true;
    for (size_t i = 0; i < kCharacterBoneCount; ++i)
        if (!boneCovered[i]) allBonesCovered = false;
    check(allBonesCovered, "skeleton layer covers every stable bone id");

    // Geometry template grouped evaluation / cross-layer separation.
    CharacterGeometryTemplate fullTemplate(prims);
    check(fullTemplate.valid() && fullTemplate.localBoundsMin.x <
              fullTemplate.localBoundsMax.x,
          "full anatomy template valid with conservative bounds");
    glm::vec3 primMin, primMax;
    computeBounds(prims, &primMin, &primMax);
    check(fullTemplate.localBoundsMin.x <= primMin.x &&
              fullTemplate.localBoundsMax.x >= primMax.x &&
              fullTemplate.localBoundsMin.y <= primMin.y &&
              fullTemplate.localBoundsMax.y >= primMax.y,
          "template bounds enclose all primitive bounds");
    const float evalHead = fullTemplate.evaluateLocal({0.0f, 1.74f, 0.10f});
    check(std::isfinite(evalHead), "full template evaluation finite");
    AnatomicalLayer activeLayer = AnatomicalLayer::Bone;
    const float evalWithLayer =
        fullTemplate.evaluateLocalWithLayer({0.0f, 1.74f, 0.10f}, activeLayer);
    check(closef(evalHead, evalWithLayer, 1.0e-4f),
          "evaluateLocalWithLayer matches evaluateLocal");
    // Cross-layer smooth-blend test: same-layer spheres blend smoothly,
    // different-layer spheres keep a hard boundary.
    CharacterPrimitive s1 = makeTestSphere(
        {0.0f, 0.0f, 0.0f}, 0.10f, CharacterMaterialStyle::Bone,
        AnatomicalLayer::Bone, CharacterRegion::Head, CharacterBoneId::Head);
    CharacterPrimitive s2 = makeTestSphere(
        {0.14f, 0.0f, 0.0f}, 0.10f, CharacterMaterialStyle::Bone,
        AnatomicalLayer::Bone, CharacterRegion::Head, CharacterBoneId::Head);
    s1.blendRadius = 0.05f;
    s2.blendRadius = 0.05f;
    CharacterGeometryTemplate sameLayer({s1, s2});
    CharacterPrimitive b1 = s1;
    b1.layer = AnatomicalLayer::Bone;
    CharacterPrimitive b2 = s2;
    b2.layer = AnatomicalLayer::SkinEpidermis;
    b2.style = CharacterMaterialStyle::SkinEpidermis;
    CharacterGeometryTemplate diffLayer({b1, b2});
    const glm::vec3 probe(0.07f, 0.0f, 0.0f);
    const float sameValue = sameLayer.evaluateLocal(probe);
    const float diffValue = diffLayer.evaluateLocal(probe);
    check(sameValue < diffValue - 1.0e-4f,
          "smooth blend expands union inside one layer only");
    check(closef(diffValue,
                 std::min(CharacterGeometryTemplate::evaluatePrimitive(b1, probe),
                          CharacterGeometryTemplate::evaluatePrimitive(b2, probe))),
          "different layers keep a hard boundary (no global smooth union)");
    check(closef(sameLayer.evaluateLayerLocal(probe, AnatomicalLayer::Bone),
                 sameValue),
          "layer-local evaluation matches single-layer field");
    // Rounded box primitive.
    CharacterPrimitive rbox;
    rbox.kind = CharacterPrimitiveKind::RoundedBox;
    rbox.center = {0.0f, 0.0f, 0.0f};
    rbox.radii = {0.06f, 0.03f, 0.02f};
    rbox.bevel = 0.008f;
    rbox.layer = AnatomicalLayer::TeethGums;
    rbox.style = CharacterMaterialStyle::Teeth;
    check(CharacterGeometryTemplate::evaluatePrimitive(rbox, {0, 0, 0}) < 0.0f &&
              CharacterGeometryTemplate::evaluatePrimitive(rbox, {0.2f, 0, 0}) > 0.0f &&
              closef(CharacterGeometryTemplate::evaluatePrimitive(
                         rbox, {0.06f + 0.02f, 0, 0}), 0.02f, 1.0e-3f),
          "rounded-box SDF signs and corner bevel distance");
    glm::vec3 rbMin, rbMax;
    CharacterGeometryTemplate::computePrimitiveBounds(rbox, rbMin, rbMax);
    check(rbMin.x <= -0.06f && rbMax.x >= 0.06f &&
              rbMax.y >= 0.03f && rbMax.z >= 0.02f,
          "rounded-box conservative bounds");
    // Conservative step and normal.
    check(closef(CharacterAnatomyDeformer::conservativeStep(0.42f, 0.07f, 2.0f),
                 0.175f),
          "deformer conservative step formula");
    check(CharacterAnatomyDeformer::conservativeStep(0.05f, 0.1f, 1.0f) == 0.0f,
          "conservative step clamps zero when error exceeds distance");
    // Lipschitz sanity along a line.
    {
        glm::vec3 p0(0.25f, 1.30f, 0.15f);
        glm::vec3 dir = glm::normalize(glm::vec3(1.0f, 0.2f, 0.3f));
        const float step = 0.002f;
        float f0 = fullTemplate.evaluateLocal(p0);
        float f1 = fullTemplate.evaluateLocal(p0 + dir * step);
        check(std::abs(f1 - f0) <= step * 1.20f + 1.0e-5f,
              "grouped SDF is locally Lipschitz (conservative marching)");
    }
    // Normals finite and unit.
    const glm::vec3 normalPoint = primMax + glm::vec3(0.1f);
    const glm::vec3 n = fullTemplate.normalLocal(normalPoint);
    check(finiteVec3(n) && closef(glm::length(n), 1.0f, 1.0e-3f),
          "template normal finite and unit length outside geometry");

    // Deformer/incremental rebuilds.
    CharacterAnatomyDeformer deformer;
    check(deformer.configure(skeleton, profile),
          "anatomy deformer configures");
    SkeletonPose restPose;
    check(deformer.update(restPose, nullptr, 0.0f, 0.0f, false),
          "initial deformer update succeeds");
    const auto& diag = deformer.diagnostics();
    check(diag.lastRebuiltRegionCount == kCharacterRegionCount &&
              diag.totalPrimitiveCount > 900 &&
              diag.version >= 1,
          "initial update builds all granular regions");
    for (size_t r = 0; r < kCharacterRegionCount; ++r) {
        check(!deformer.regionPrimitives(static_cast<CharacterRegion>(r)).empty(),
              std::string("region has primitives: ") +
                  characterRegionDisplayName(static_cast<CharacterRegion>(r)));
    }
    const uint64_t versionBefore = diag.version;
    const uint64_t handVersionBefore =
        diag.regionVersions[static_cast<size_t>(CharacterRegion::LeftHand)];
    const uint64_t footVersionBefore =
        diag.regionVersions[static_cast<size_t>(CharacterRegion::RightFoot)];
    const uint64_t noseVersionBefore =
        diag.regionVersions[static_cast<size_t>(CharacterRegion::Nose)];
    const uint64_t rebuildsBefore = diag.totalRegionRebuilds;
    const auto handPrimsBefore = deformer.regionPrimitives(
        CharacterRegion::LeftHand);
    deformer.invalidateRegion(CharacterRegion::Nose);
    check(deformer.update(restPose, nullptr, 0.0f, 0.0f, false),
          "incremental nose update succeeds");
    check(deformer.diagnostics().lastRebuiltRegionCount == 1 &&
              deformer.diagnostics().lastRebuiltRegions.size() == 1 &&
              deformer.diagnostics().lastRebuiltRegions[0] ==
                  CharacterRegion::Nose &&
              deformer.diagnostics().regionVersions[static_cast<size_t>(
                  CharacterRegion::Nose)] == noseVersionBefore + 1 &&
              deformer.diagnostics().regionVersions[static_cast<size_t>(
                  CharacterRegion::LeftHand)] == handVersionBefore &&
              deformer.diagnostics().regionVersions[static_cast<size_t>(
                  CharacterRegion::RightFoot)] == footVersionBefore &&
              deformer.diagnostics().totalRegionRebuilds == rebuildsBefore + 1 &&
              deformer.diagnostics().version == versionBefore + 1,
          "incremental update rebuilds only dirty nose region");
    check(primitivesEqual(
              deformer.regionPrimitives(CharacterRegion::LeftHand),
              handPrimsBefore),
          "unrelated finger/hand primitives remain untouched after nose dirty");

    // Nose profile edit with dirty mask changes nose tip only.
    CharacterAnatomyProfile longNose = profile;
    longNose.face.noseTipProjection = 1.0f;
    deformer.setProfile(longNose, characterRegionBit(CharacterRegion::Nose));
    check(deformer.update(restPose, nullptr, 0.0f, 0.0f, false),
          "nose projection incremental update succeeds");
    check(deformer.diagnostics().lastRebuiltRegionCount == 1 &&
              deformer.diagnostics().lastRebuiltRegions[0] ==
                  CharacterRegion::Nose,
          "nose projection rebuild restores only nose region");
    auto noseBounds = [&](const CharacterAnatomyDeformer& d) {
        return boundsOf(filterPrimitives(
            d.regionPrimitives(CharacterRegion::Nose),
            [](const CharacterPrimitive& p) {
                return p.layer == AnatomicalLayer::SkinEpidermis;
            }));
    };
    auto shortNoseBounds = boundsOf(filterPrimitives(
        prims, [](const CharacterPrimitive& p) {
            return p.layer == AnatomicalLayer::SkinEpidermis &&
                   p.region == CharacterRegion::Nose;
        }));
    auto noseNow = noseBounds(deformer);
    check(noseNow.second.z > shortNoseBounds.second.z + 0.005f,
          "nose tip projection extends nose skin silhouette");
    check(primitivesEqual(deformer.regionPrimitives(
                              CharacterRegion::LeftHand),
                          handPrimsBefore),
          "finger/hand geometry untouched by nose edit");

    // Fat edit incremental mask: changing abdomen fat leaves hands unchanged
    // and expands abdomen skin.
    CharacterAnatomyProfile fatEdited = profile;
    fatEdited.fat.overallBodyFat = 0.7f;
    fatEdited.fat.visceral = 0.8f;
    const auto abdomenBefore = deformer.regionPrimitives(
        CharacterRegion::Abdomen);
    const auto handBeforeFat = deformer.regionPrimitives(
        CharacterRegion::LeftHand);
    deformer.setProfile(fatEdited,
                        characterRegionBit(CharacterRegion::Abdomen));
    check(deformer.update(restPose, nullptr, 0.0f, 0.0f, false) &&
              deformer.diagnostics().lastRebuiltRegionCount == 1 &&
              deformer.diagnostics().lastRebuiltRegions[0] ==
                  CharacterRegion::Abdomen,
          "abdomen fat edit rebuilds only abdomen region");
    check(primitivesEqual(deformer.regionPrimitives(
                              CharacterRegion::LeftHand),
                          handBeforeFat),
          "abdomen fat edit leaves hand/finger geometry unchanged");
    auto abdomenAfter = deformer.regionPrimitives(CharacterRegion::Abdomen);
    check(!primitivesEqual(abdomenBefore, abdomenAfter),
          "abdomen fat edit changes abdomen skin/fat geometry");

    // Layer SDF evaluation separation and masks.
    const auto& allPrims = deformer.primitives();
    check(!allPrims.empty(), "deformer exposes deformed primitives");
    const glm::vec3 sample(0.0f, 1.71f, 0.075f);
    std::array<float, kAnatomicalLayerCount> layerDistances;
    deformer.evaluateLayerDistances(sample, layerDistances);
    float minLayer = 1.0e30f;
    for (float d : layerDistances) minLayer = std::min(minLayer, d);
    check(closef(deformer.evaluateSdf(sample), minLayer, 1.0e-4f),
          "combined SDF equals minimum across layer fields");
    const float skinOnly = deformer.evaluateLayerSdf(
        sample, AnatomicalLayer::SkinEpidermis);
    check(closef(deformer.evaluateSdf(sample,
                  anatomicalLayerBit(AnatomicalLayer::SkinEpidermis)),
                 skinOnly, 1.0e-4f),
          "layer mask filters evaluation to selected tissue layer");
    bool someLayerDiffers = false;
    for (size_t i = 0; i < kAnatomicalLayerCount; ++i) {
        if (layerDistances[i] < 1.0e20f &&
            std::abs(layerDistances[i] - skinOnly) > 1.0e-4f)
            someLayerDiffers = true;
    }
    check(someLayerDiffers, "layer distances are distinct tissue subfields");
    glm::vec3 normal(0.0f);
    check(deformer.evaluateNormal({0.0f, 1.74f, 0.14f}, normal) &&
              finiteVec3(normal) && closef(glm::length(normal), 1.0f, 1.0e-3f),
          "deformer normal finite and unit length");

    // Muscle contraction / volume-preserving approximation (thenar region
    // has only the thenar muscle primitives in the muscle layer).
    {
        CharacterAnatomyProfile muscleProfile = profile;
        CharacterAnatomyProfile leftThumbProfile = muscleProfile;
        // Activation 0 vs 1 via deformer activation state.
        MuscleActivationState noActivation;
        MuscleActivationState fullActivation;
        fullActivation.setActivation("muscle.thenar.left", 1.0f);
        CharacterAnatomyDeformer noAct, yesAct;
        noAct.configure(skeleton, profile);
        yesAct.configure(skeleton, profile);
        noAct.update(restPose, &noActivation, 0.0f, 0.0f, true);
        yesAct.update(restPose, &fullActivation, 0.0f, 0.0f, true);
        auto muscleOf = [](const CharacterAnatomyDeformer& d,
                           CharacterRegion r) {
            return filterPrimitives(d.regionPrimitives(r),
                [](const CharacterPrimitive& p) {
                    return p.layer == AnatomicalLayer::Muscle;
                });
        };
        auto restMuscles = muscleOf(noAct, CharacterRegion::LeftThumb);
        auto activeMuscles = muscleOf(yesAct, CharacterRegion::LeftThumb);
        check(!restMuscles.empty() &&
                  restMuscles.size() == activeMuscles.size(),
              "thenar muscle primitives generated");
        float radiusRatioSum = 0.0f;
        double volumeRest = 0.0;
        double volumeActive = 0.0;
        for (size_t i = 0; i < restMuscles.size(); ++i) {
            const CharacterPrimitive& a = *restMuscles[i];
            const CharacterPrimitive& b = *activeMuscles[i];
            const float ra = 0.5f * (a.radii.x + a.radii.y);
            const float rb = 0.5f * (b.radii.x + b.radii.y);
            radiusRatioSum += rb / std::max(ra, 1.0e-6f);
            const float lenA = std::max(a.radii.z * 2.0f, 1.0e-5f);
            const float lenB = std::max(b.radii.z * 2.0f, 1.0e-5f);
            volumeRest += 3.14159 * ra * ra * lenA;
            volumeActive += 3.14159 * rb * rb * lenB;
        }
        const float meanRadiusRatio =
            radiusRatioSum / static_cast<float>(restMuscles.size());
        const double volumeRatio = volumeActive / std::max(volumeRest, 1.0e-12);
        check(meanRadiusRatio > 1.03f,
              "muscle activation bulges belly cross-section");
        check(volumeRatio > 0.80 && volumeRatio < 1.45,
              "muscle contraction keeps approximate volume (ratio " +
                  std::to_string(volumeRatio) + ")");
        // Flexed thumb changes muscle deformation (stretch/shorten response).
        const auto thumbRest = noAct.regionPrimitives(
            CharacterRegion::LeftThumb);
        SkeletonPose thumbPose;
        thumbPose.localRotations[static_cast<size_t>(
            CharacterBoneId::LeftThumbProximal)] =
            glm::angleAxis(glm::radians(-25.0f), glm::vec3(1.0f, 0.0f, 0.0f));
        noAct.update(thumbPose, &noActivation, 0.0f, 0.0f, false);
        const auto thumbFlexed = noAct.regionPrimitives(
            CharacterRegion::LeftThumb);
        check(!primitivesEqual(thumbRest, thumbFlexed),
              "thumb pose changes thenar muscle path/deformation");
    }

    // Joint deformation continuity + independent limbs.
    {
        CharacterAnatomyDeformer continuity;
        continuity.configure(skeleton, profile);
        continuity.update(restPose, nullptr, 0.0f, 0.0f, true);
        const auto restHand = continuity.regionPrimitives(
            CharacterRegion::LeftHand);
        const auto restRightHand = continuity.regionPrimitives(
            CharacterRegion::RightHand);
        SkeletonPose elbowPose = restPose;
        elbowPose.localRotations[static_cast<size_t>(
            CharacterBoneId::LeftElbow)] =
            glm::angleAxis(glm::radians(-75.0f), glm::vec3(1.0f, 0.0f, 0.0f));
        continuity.update(elbowPose, nullptr, 0.0f, 0.0f, false);
        const auto bentHand = continuity.regionPrimitives(
            CharacterRegion::LeftHand);
        const auto bentRightHand = continuity.regionPrimitives(
            CharacterRegion::RightHand);
        check(!primitivesEqual(restHand, bentHand) &&
                  primitivesEqual(restRightHand, bentRightHand),
              "elbow flexion deforms left forearm/hand, not right side");
        bool allBentFinite = true;
        for (const CharacterPrimitive& p : continuity.primitives())
            if (!primitiveFinite(p)) allBentFinite = false;
        check(allBentFinite, "posed/deformed primitives remain finite");
        // Continuity across a small rotation step.
        SkeletonPose p0 = restPose, p1 = restPose;
        p0.localRotations[static_cast<size_t>(CharacterBoneId::LeftElbow)] =
            glm::angleAxis(glm::radians(-20.0f), glm::vec3(1.0f, 0.0f, 0.0f));
        p1.localRotations[static_cast<size_t>(CharacterBoneId::LeftElbow)] =
            glm::angleAxis(glm::radians(-21.0f), glm::vec3(1.0f, 0.0f, 0.0f));
        continuity.update(p0, nullptr, 0.0f, 0.0f, false);
        const auto h0 = continuity.regionPrimitives(CharacterRegion::LeftHand);
        continuity.update(p1, nullptr, 0.0f, 0.0f, false);
        const auto h1 = continuity.regionPrimitives(CharacterRegion::LeftHand);
        float maxStep = 0.0f;
        if (h0.size() == h1.size()) {
            for (size_t i = 0; i < h0.size(); ++i)
                maxStep = std::max(maxStep,
                    glm::length(h0[i].center - h1[i].center));
        }
        check(h0.size() == h1.size() && maxStep < 0.02f,
              "joint deformation is continuous across small angle steps");
    }

    // Breathing / heartbeat.
    {
        CharacterAnatomyDeformer breath;
        breath.configure(skeleton, profile);
        breath.update(restPose, nullptr, 0.0f, 0.0f, true);
        auto thoraxRest = filterPrimitives(
            breath.regionPrimitives(CharacterRegion::Thorax),
            [](const CharacterPrimitive& p) {
                return p.layer == AnatomicalLayer::SkinEpidermis;
            });
        auto thighRest = breath.regionPrimitives(CharacterRegion::LeftThigh);
        const auto thoraxBounds0 = boundsOf(thoraxRest);
        breath.update(restPose, nullptr, 0.0f, 1.0f, false);
        auto thoraxBreath = filterPrimitives(
            breath.regionPrimitives(CharacterRegion::Thorax),
            [](const CharacterPrimitive& p) {
                return p.layer == AnatomicalLayer::SkinEpidermis;
            });
        const auto thoraxBounds1 = boundsOf(thoraxBreath);
        check(thoraxBounds1.second.x > thoraxBounds0.second.x + 0.001f ||
                  thoraxBounds1.second.z > thoraxBounds0.second.z + 0.001f,
              "breathing expands thoracic skin envelope");
        check(primitivesEqual(breath.regionPrimitives(
                                  CharacterRegion::LeftThigh),
                              thighRest),
              "breathing does not rebuild/deform thighs");
        CharacterAnatomyProfile noMotion = profile;
        noMotion.microMotionEnabled = false;
        CharacterAnatomyDeformer noMotionDef;
        noMotionDef.configure(skeleton, noMotion);
        noMotionDef.update(restPose, nullptr, 0.5f, -1.0f, true);
        const auto primsAlone = noMotionDef.primitives();
        const auto primsBefore = primsAlone;
        noMotionDef.update(restPose, nullptr, 1.0f, -1.0f, false);
        check(primitivesEqual(primsBefore, noMotionDef.primitives()),
              "disabled micro-motion produces static anatomy");
    }

    // Instance integration: profile/anatomy evaluation on CharacterInstance.
    {
        CharacterGeometryLibrary library;
        library.createDefaultHumanTemplates();
        CharacterDefinition def = CharacterDefinition::defaultHuman();
        CharacterInstance instance;
        std::string error;
        check(instance.initialize(def, library, &error),
              "character instance initializes with anatomy: " + error);
        check(instance.evaluateAnatomySdf({0.0f, 1.74f, 0.10f}) < 0.05f,
              "instance anatomy SDF evaluates head");
        check(instance.setAnatomyProfile(editedProfileForInstance(),
                                         &error,
                                         characterRegionBit(
                                             CharacterRegion::LeftThigh)) &&
                  instance.updateAnatomy(nullptr, 0.0f, 0.0f, false),
              "instance applies anatomy profile update");
        glm::vec3 norm(0.0f);
        check(instance.evaluateAnatomyNormal({0.0f, 1.74f, 0.14f}, norm) &&
                  finiteVec3(norm),
              "instance anatomy normal evaluates");
        const GeometryTemplateKey anatomyKey =
            library.createAnatomyTemplate(skeleton, profile, "full-anatomy");
        check(anatomyKey.valid() &&
                  library.find(anatomyKey) != nullptr &&
                  library.find(anatomyKey)->primitives.size() > 900,
              "geometry library registers content-hashed anatomy template");
        check(library.evaluateWorld(anatomyKey, {0.0f, 1.74f, 0.14f},
                                    glm::vec3(0.0f),
                                    glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
                                    glm::vec3(1.0f)) < 0.1f &&
                  std::isfinite(library.evaluateLayerWorld(
                      anatomyKey, {0.0f, 1.74f, 0.14f}, glm::vec3(0.0f),
                      glm::quat(1.0f, 0.0f, 0.0f, 0.0f), glm::vec3(1.0f),
                      AnatomicalLayer::SkinEpidermis)),
              "library evaluates full anatomy template and layers");
    }
}

static CharacterAnatomyProfile editedProfileForInstance() {
    CharacterAnatomyProfile p = CharacterAnatomyProfile::defaultHuman();
    p.fat.overallBodyFat = 0.35f;
    return p;
}

static void testExtendedGait() {
    CharacterSkeleton skeleton;
    CharacterGaitParameters params;
    check(params.valid(), "default gait parameters valid");
    bool allFinite = true;
    bool toePoseActive = false;
    bool fingerPoseActive = false;
    bool spineDetailActive = false;
    float minToe = 1.0e9f, maxToe = -1.0e9f;
    float maxLeftToeOff = 0.0f, maxRightHeelStrike = 0.0f;
    float maxCalfStance = 0.0f, minCalfSwing = 1.0e9f;
    float minWeightTransfer = 1.0e9f, maxWeightTransfer = -1.0e9f;
    float maxCore = 0.0f;
    float minQuadL = 1.0e9f, maxQuadL = -1.0e9f;
    std::array<float, kCharacterBoneCount> boneQuatSums{};
    double prevRootZ = -1.0e9;
    bool monoRoot = true;
    bool anklesTrack = true;
    for (int frame = 0; frame <= 120; ++frame) {
        const float t = static_cast<float>(frame) / 30.0f;
        SkeletonPose pose;
        GaitSample sample;
        if (!CharacterGait::evaluate(skeleton, params, t, pose, &sample)) {
            check(false, "extended gait evaluation succeeds");
            return;
        }
        if (sample.rootZ <= prevRootZ) monoRoot = false;
        prevRootZ = sample.rootZ;
        if (!finiteVec3(pose.rootPosition) ||
            !finiteQuat(pose.rootRotation))
            allFinite = false;
        for (size_t i = 0; i < kCharacterBoneCount; ++i) {
            if (!finiteQuat(pose.localRotations[i]) ||
                !finiteVec3(pose.localOffsets[i]))
                allFinite = false;
            boneQuatSums[i] += std::abs(pose.localRotations[i].x) +
                               std::abs(pose.localRotations[i].y) +
                               std::abs(pose.localRotations[i].z);
        }
        const float fields[] = {
            sample.leftAnkleTarget.y, sample.rightAnkleTarget.y,
            sample.leftFootPlantZ, sample.rightFootPlantZ,
            sample.leftSoleClearance, sample.rightSoleClearance,
            sample.leftFootPitch, sample.rightFootPitch,
            sample.lateralWeightTransfer, sample.leftHeelStrike,
            sample.rightHeelStrike, sample.leftToeOff, sample.rightToeOff,
            sample.leftToeFlexion, sample.rightToeFlexion,
            sample.leftFingerCurl, sample.rightFingerCurl,
            sample.leftQuadricepsActivation, sample.rightQuadricepsActivation,
            sample.leftHamstringActivation, sample.rightHamstringActivation,
            sample.leftCalfActivation, sample.rightCalfActivation,
            sample.leftGluteActivation, sample.rightGluteActivation,
            sample.leftDeltoidActivation, sample.rightDeltoidActivation,
            sample.coreActivation};
        for (float f : fields)
            if (!std::isfinite(f)) allFinite = false;
        auto in01 = [](float v) { return v >= -1.0e-4f && v <= 1.0001f; };
        check(in01(sample.leftQuadricepsActivation) &&
                  in01(sample.rightQuadricepsActivation) &&
                  in01(sample.leftHamstringActivation) &&
                  in01(sample.leftCalfActivation) &&
                  in01(sample.leftGluteActivation) &&
                  in01(sample.leftDeltoidActivation) &&
                  in01(sample.coreActivation),
              "gait muscle activations within [0,1]");
        minToe = std::min(minToe, sample.leftToeFlexion);
        maxToe = std::max(maxToe, sample.leftToeFlexion);
        maxLeftToeOff = std::max(maxLeftToeOff, sample.leftToeOff);
        maxRightHeelStrike = std::max(maxRightHeelStrike, sample.rightHeelStrike);
        minWeightTransfer = std::min(minWeightTransfer, sample.lateralWeightTransfer);
        maxWeightTransfer = std::max(maxWeightTransfer, sample.lateralWeightTransfer);
        maxCore = std::max(maxCore, sample.coreActivation);
        if (sample.leftStance)
            maxCalfStance = std::max(maxCalfStance, sample.leftCalfActivation);
        else
            minCalfSwing = std::min(minCalfSwing, sample.leftCalfActivation);
        minQuadL = std::min(minQuadL, sample.leftQuadricepsActivation);
        maxQuadL = std::max(maxQuadL, sample.leftQuadricepsActivation);
        if (std::abs(sample.leftToeFlexion) > 0.02f) toePoseActive = true;
        if (std::abs(pose.localRotations[static_cast<size_t>(
                CharacterBoneId::LeftIndexMiddle)][0]) > 0.01f)
            fingerPoseActive = true;
        if (std::abs(pose.localRotations[static_cast<size_t>(
                CharacterBoneId::Lumbar1)][0]) > 0.001f)
            spineDetailActive = true;
        const auto world = skeleton.evaluateWorld(pose);
        const glm::vec3 leftAnkle = skeleton.boneWorldPosition(
            world, CharacterBoneId::LeftAnkle);
        const glm::vec3 rightAnkle = skeleton.boneWorldPosition(
            world, CharacterBoneId::RightAnkle);
        if (glm::length(leftAnkle - sample.leftAnkleTarget) > 0.02f ||
            glm::length(rightAnkle - sample.rightAnkleTarget) > 0.02f)
            anklesTrack = false;
    }
    check(allFinite, "extended 4 s gait poses/samples finite");
    check(monoRoot, "extended gait root progresses monotonically");
    check(anklesTrack, "extended gait leg IK still reaches planned ankles");
    check(minToe < -0.1f && maxToe > 0.0f && maxLeftToeOff > 0.5f &&
              maxRightHeelStrike > 0.5f,
          "gait toe-off/heel-strike and toe flexion phases active");
    check(toePoseActive, "gait drives toe bone rotations");
    check(fingerPoseActive, "gait drives finger/phalanx curl");
    check(spineDetailActive, "gait drives detail vertebral segments");
    check(maxWeightTransfer > minWeightTransfer + 0.01f,
          "gait has lateral weight transfer");
    check(maxCore > 0.1f && maxQuadL > minQuadL + 0.15f &&
              maxCalfStance > minCalfSwing + 0.1f,
          "gait muscle activation signals vary with phase/stance");
    check(maxLeftToeOff > 0.5f && maxRightHeelStrike > 0.5f,
          "left/right gait phases remain phase-shifted");
    // New finger/toe/spine/limb bones articulate (non-identity over cycle).
    check(boneQuatSums[static_cast<size_t>(
              CharacterBoneId::LeftIndexMiddle)] > 0.5f &&
              boneQuatSums[static_cast<size_t>(
                  CharacterBoneId::LeftToe2Proximal)] > 0.5f &&
              boneQuatSums[static_cast<size_t>(
                  CharacterBoneId::Mandible)] < 1.0e-4f &&
              boneQuatSums[static_cast<size_t>(
                  CharacterBoneId::LeftClavicle)] > 0.05f &&
              boneQuatSums[static_cast<size_t>(
                  CharacterBoneId::RightScapula)] > 0.05f,
          "gait animates new finger/toe/clavicle/scapula bones while jaw rests");
}

int main() {
    testStableIdsAndSkeleton();
    testCatalogues();
    testFatSkinFaceHandsFeetPosture();
    testProfileVisualizationAndPresets();
    testMultilayerSdfAndDeformation();
    testExtendedGait();
    std::cout << "human_anatomy_test: " << gChecks << " checks, "
              << gFailures << " failures\n";
    return gFailures == 0 ? 0 : 1;
}
