// CPU contract test for the advanced multilayer human anatomy system:
// expanded skeleton/regions/catalogues, fat/skin/face/hand/foot/posture/
// proportions, multilayer grouped SDF evaluation, incremental deformation,
// breathing, visualization masks, validation cameras, profile JSON/hash and
// the extended 4 s walking gait. No Vulkan device, window or app is used.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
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
#include "src/core/character/BiomechanicalPoseSolver.hpp"
#include "src/core/character/CharacterBiomechanicsProfile.hpp"
#include "src/core/character/CharacterMuscleActivationSolver.hpp"
#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/CharacterDefinition.hpp"
#include "src/core/character/CharacterNailFrame.hpp"
#include "src/core/character/CharacterRegion.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/character/CharacterVisualizationMode.hpp"
#include "src/core/character/FasciaCatalogue.hpp"
#include "src/core/character/FacialAction.hpp"
#include "src/core/character/FacialExpression.hpp"
#include "src/core/character/FacialLandmarks.hpp"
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
#include "src/geometry/character/CharacterIntersectionDetector.hpp"
#include "src/geometry/character/CharacterIntersectionReport.hpp"
#include "src/geometry/character/CharacterSdfModel.hpp"
#include "src/geometry/character/CharacterSdfPackedField.hpp"
#include "src/geometry/character/CharacterSdfQueryStats.hpp"
#include "src/geometry/character/CharacterSkinGpuSidecar.hpp"
#include "src/geometry/character/CharacterSurfaceGroup.hpp"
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
        if (a[i].surfaceGroup != b[i].surfaceGroup) return false;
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
        "peroneus_longus", "peroneus_brevis", "abductor_pollicis_brevis",
        "flexor_pollicis_brevis", "opponens_pollicis", "adductor_pollicis",
        "abductor_digiti_minimi", "lumbrical_1", "dorsal_interossei_1",
        "palmar_interossei_1", "frontalis", "temporalis",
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
    check(skin.regionPoreIntensity(CharacterRegion::Nose) >
              skin.regionPoreIntensity(CharacterRegion::LeftForearm) &&
              skin.regionFineDetail(CharacterRegion::LeftHand) >
                  skin.regionFineDetail(CharacterRegion::Thorax) &&
              skin.regionFollicle(CharacterRegion::Head) >
                  skin.regionFollicle(CharacterRegion::Mouth) &&
              skin.regionFreckle(CharacterRegion::Face) >
                  skin.regionFreckle(CharacterRegion::Mouth) &&
              skin.regionMicroNormal(CharacterRegion::LeftHand) >
                  skin.regionMicroNormal(CharacterRegion::Face) &&
              skin.totalThicknessMm(CharacterRegion::LeftEye) <
                  skin.totalThicknessMm(CharacterRegion::Thorax),
          "new skin detail/thickness modifiers differentiate anatomy regions");
    check(closef(skin.regionPoreFrequency(CharacterRegion::Nose),
                 skin.poreFrequency *
                     skin.region[static_cast<size_t>(CharacterRegion::Nose)]
                         .poreFrequency) &&
              closef(skin.regionMacroColour(CharacterRegion::Face),
                     skin.macroColourVariation *
                         skin.region[static_cast<size_t>(CharacterRegion::Face)]
                             .macroColour),
          "new skin effective getters combine global and regional controls");
    SkinParameters tensionLow = skin;
    tensionLow.tension = 0.0f;
    SkinParameters tensionHigh = skin;
    tensionHigh.tension = 1.0f;
    const float wrinkleTensionLow = tensionLow.wrinkleField(
        CharacterRegion::Face, {0.02f, 1.70f, 0.09f}, 0.9f, 0.0f, 0.0f, 0.0f);
    const float wrinkleTensionHigh = tensionHigh.wrinkleField(
        CharacterRegion::Face, {0.02f, 1.70f, 0.09f}, 0.9f, 0.0f, 0.0f, 0.0f);
    check(wrinkleTensionHigh > wrinkleTensionLow && wrinkleTensionLow > 0.0f,
          "skin tension participates in wrinkle fields");
    check(skin.wrinkleField(CharacterRegion::Face, {0.02f, 1.70f, 0.09f},
                            0.0f, 0.0f, 0.0f, 0.0f) == 0.0f &&
              skin.wrinkleField(CharacterRegion::Mouth, {0.0f, 1.568f, 0.09f},
                                0.0f, 0.9f, 0.0f, 0.0f) >
                  skin.wrinkleField(CharacterRegion::Mouth,
                                    {0.22f, 1.10f, -0.05f}, 0.0f, 0.9f, 0.0f,
                                    0.0f),
          "neutral face stays smooth and perioral creases localize to mouth");
    SkinParameters invalidSkin = skin;
    invalidSkin.elasticity = 5.0f;
    check(!invalidSkin.valid(), "invalid skin parameter rejected by valid()");
    invalidSkin.sanitize();
    check(invalidSkin.valid(), "skin sanitize restores valid ranges");
    invalidSkin = skin;
    invalidSkin.poreFrequency = 4.0f;
    check(!invalidSkin.valid(), "out-of-range pore frequency rejected");
    invalidSkin = skin;
    invalidSkin.region[static_cast<size_t>(CharacterRegion::Nose)].follicle =
        9.0f;
    check(!invalidSkin.valid(), "out-of-range regional follicle modifier rejected");
    invalidSkin.sanitize();
    check(invalidSkin.valid() &&
              closef(invalidSkin.region[static_cast<size_t>(
                         CharacterRegion::Nose)].follicle, 2.5f),
          "new skin controls sanitize to valid ranges");
    SkinParameters editedSkin = skin;
    editedSkin.poreFrequency = 0.85f;
    editedSkin.poreIntensity = 0.73f;
    editedSkin.microNormalStrength = 0.66f;
    editedSkin.fineDetailScale = 0.41f;
    editedSkin.macroColourVariation = 0.77f;
    editedSkin.follicleIntensity = 0.62f;
    editedSkin.freckleIntensity = 0.58f;
    editedSkin.region[static_cast<size_t>(CharacterRegion::Face)].poreFrequency =
        1.7f;
    editedSkin.region[static_cast<size_t>(CharacterRegion::Face)].thickness =
        1.4f;
    check(editedSkin.valid() &&
              closef(editedSkin.regionPoreFrequency(CharacterRegion::Face),
                     editedSkin.poreFrequency * 1.7f) &&
              editedSkin.totalThicknessMm(CharacterRegion::Face) >
                  skin.totalThicknessMm(CharacterRegion::Face),
          "edited global/regional skin detail controls remain valid");

    // Facial parameters / expressions / eyelids / gaze / jaw / teeth.
    FacialParameters face = base.face;
    check(face.valid() &&
              closef(face.eyelidFoldProminence, 0.50f) &&
              closef(face.eyelidMarginDefinition, 0.50f) &&
              closef(face.tearlineAppearance, 0.50f),
          "default facial parameters valid with eye-detail defaults");
    FacialParameters badEyeParams = face;
    badEyeParams.eyelidFoldProminence = 2.0f;
    check(!badEyeParams.valid(), "out-of-range eyelid fold prominence rejected");
    badEyeParams.sanitize();
    check(badEyeParams.valid() && badEyeParams.eyelidFoldProminence == 1.0f,
          "eyelid/tearline controls sanitize to valid ranges");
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
    check(hand.valid() &&
              closef(hand.nailTransverseCurvature, 0.50f) &&
              closef(hand.nailLongitudinalCurvature, 0.45f) &&
              closef(hand.nailThickness, 0.50f) &&
              closef(hand.nailFreeEdge, 0.50f) &&
              closef(hand.nailRoughness, 0.35f) &&
              closef(hand.nailLunulaVisibility, 0.50f),
          "default hand parameters valid with nail anatomy defaults");
    HandParameters badHandNail = hand;
    badHandNail.nailTransverseCurvature = 3.0f;
    check(!badHandNail.valid(), "out-of-range nail curvature rejected");
    badHandNail.sanitize();
    check(badHandNail.valid() &&
              badHandNail.nailTransverseCurvature == 1.0f,
          "hand nail controls sanitize to valid ranges");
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
    check(foot.valid() &&
              closef(foot.nailTransverseCurvature, 0.50f) &&
              closef(foot.nailLongitudinalCurvature, 0.45f) &&
              closef(foot.nailThickness, 0.50f) &&
              closef(foot.nailFreeEdge, 0.50f) &&
              closef(foot.nailRoughness, 0.35f) &&
              closef(foot.nailLunulaVisibility, 0.50f),
          "default foot parameters valid with toenail anatomy defaults");
    FootParameters badFootNail = foot;
    badFootNail.nailLunulaVisibility = 5.0f;
    check(!badFootNail.valid(), "out-of-range lunula visibility rejected");
    badFootNail.sanitize();
    check(badFootNail.valid() &&
              badFootNail.nailLunulaVisibility == 1.0f,
          "foot nail controls sanitize to valid ranges");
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
    edited.skin.poreFrequency = 0.78f;
    edited.skin.poreIntensity = 0.64f;
    edited.skin.microNormalStrength = 0.71f;
    edited.skin.fineDetailScale = 0.43f;
    edited.skin.macroColourVariation = 0.82f;
    edited.skin.follicleIntensity = 0.57f;
    edited.skin.freckleIntensity = 0.39f;
    edited.skin.region[static_cast<size_t>(CharacterRegion::Face)].thickness =
        1.35f;
    edited.skin.region[static_cast<size_t>(CharacterRegion::LeftHand)]
        .poreIntensity = 1.45f;
    edited.skin.region[static_cast<size_t>(CharacterRegion::Face)]
        .poreFrequency = 1.25f;
    edited.skin.region[static_cast<size_t>(CharacterRegion::Face)].microNormal =
        1.15f;
    edited.skin.region[static_cast<size_t>(CharacterRegion::Face)].fineDetail =
        0.85f;
    edited.skin.region[static_cast<size_t>(CharacterRegion::Face)].macroColour =
        1.10f;
    edited.skin.region[static_cast<size_t>(CharacterRegion::Face)].follicle =
        0.65f;
    edited.skin.region[static_cast<size_t>(CharacterRegion::Face)].freckle =
        1.40f;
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
              closef(editedRoundtrip.skin.poreFrequency, 0.78f) &&
              closef(editedRoundtrip.skin.poreIntensity, 0.64f) &&
              closef(editedRoundtrip.skin.microNormalStrength, 0.71f) &&
              closef(editedRoundtrip.skin.fineDetailScale, 0.43f) &&
              closef(editedRoundtrip.skin.macroColourVariation, 0.82f) &&
              closef(editedRoundtrip.skin.follicleIntensity, 0.57f) &&
              closef(editedRoundtrip.skin.freckleIntensity, 0.39f) &&
              closef(editedRoundtrip.skin
                         .region[static_cast<size_t>(CharacterRegion::Face)]
                         .thickness, 1.35f) &&
              closef(editedRoundtrip.skin
                         .region[static_cast<size_t>(CharacterRegion::LeftHand)]
                         .poreIntensity, 1.45f) &&
              closef(editedRoundtrip.skin
                         .region[static_cast<size_t>(CharacterRegion::Face)]
                         .poreFrequency, 1.25f) &&
              closef(editedRoundtrip.skin
                         .region[static_cast<size_t>(CharacterRegion::Face)]
                         .microNormal, 1.15f) &&
              closef(editedRoundtrip.skin
                         .region[static_cast<size_t>(CharacterRegion::Face)]
                         .fineDetail, 0.85f) &&
              closef(editedRoundtrip.skin
                         .region[static_cast<size_t>(CharacterRegion::Face)]
                         .macroColour, 1.10f) &&
              closef(editedRoundtrip.skin
                         .region[static_cast<size_t>(CharacterRegion::Face)]
                         .follicle, 0.65f) &&
              closef(editedRoundtrip.skin
                         .region[static_cast<size_t>(CharacterRegion::Face)]
                         .freckle, 1.40f) &&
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
    check(defaults.fromJson(minimal, &error) &&
              closef(defaults.skin.poreFrequency, 0.50f) &&
              closef(defaults.skin.poreIntensity, 0.55f) &&
              closef(defaults.skin.microNormalStrength, 0.55f) &&
              closef(defaults.skin.fineDetailScale, 0.50f) &&
              closef(defaults.skin.macroColourVariation, 0.45f) &&
              closef(defaults.skin.follicleIntensity, 0.40f) &&
              closef(defaults.skin.freckleIntensity, 0.25f) &&
              closef(defaults.skin.region[static_cast<size_t>(
                         CharacterRegion::Face)].thickness, 0.80f) &&
              closef(defaults.skin.region[static_cast<size_t>(
                         CharacterRegion::Nose)].poreIntensity, 1.35f),
          "profile fromJson defaults missing fields including v2 skin detail");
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
    const std::pair<CharacterVisualizationMode, const char*> skinModes[] = {
        {CharacterVisualizationMode::SkinAlbedo, "skin-albedo"},
        {CharacterVisualizationMode::SkinPores, "skin-pores"},
        {CharacterVisualizationMode::SkinNormals, "skin-normals"},
        {CharacterVisualizationMode::SkinRoughness, "skin-roughness"},
        {CharacterVisualizationMode::SkinPigmentation, "skin-pigmentation"},
        {CharacterVisualizationMode::SkinSss, "skin-sss"},
        {CharacterVisualizationMode::SkinRegions, "skin-regions"},
        {CharacterVisualizationMode::SkinEumelanin, "skin-eumelanin"},
        {CharacterVisualizationMode::SkinPheomelanin, "skin-pheomelanin"},
        {CharacterVisualizationMode::SkinBlood, "skin-blood"},
        {CharacterVisualizationMode::SkinCarotenoid, "skin-carotenoid"},
    };
    bool skinModesValid = true;
    uint32_t expectedInspection = 1u;
    for (const auto& [mode, key] : skinModes) {
        CharacterVisualizationMode parsed;
        const uint32_t mask = characterVisualizationLayerMask(mode);
        if (std::string(characterVisualizationModeKey(mode)) != key ||
            !characterVisualizationModeFromKey(key, parsed) ||
            parsed != mode ||
            characterVisualizationSkinInspectionMode(mode) !=
                expectedInspection ||
            mask != (anatomicalLayerBit(AnatomicalLayer::SkinEpidermis) |
                     anatomicalLayerBit(AnatomicalLayer::SkinDermis)) ||
            characterVisualizationModeDisplayName(mode) == std::string("Unknown"))
            skinModesValid = false;
        ++expectedInspection;
    }
    check(skinModesValid &&
              characterVisualizationSkinInspectionMode(
                  CharacterVisualizationMode::Complete) == 0u,
          "eleven appended skin inspection modes have keys/masks/ids");
    CharacterAnatomyProfile skinModeProfile = profile;
    skinModeProfile.visualizationMode = CharacterVisualizationMode::SkinPores;
    std::string skinModeError;
    CharacterAnatomyProfile skinModeRoundtrip;
    check(skinModeRoundtrip.fromJson(skinModeProfile.toJson(), &skinModeError) &&
              skinModeRoundtrip.visualizationMode ==
                  CharacterVisualizationMode::SkinPores,
          "skin inspection mode round-trips through profile JSON");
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
        "closeup-foot-left", "closeup-foot-right", "closeup-eye",
        "closeup-mouth", "closeup-finger-left", "closeup-shoulder-left",
        "closeup-torso", "closeup-leg-left"};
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
        fullActivation.setActivation("muscle.abductor_pollicis_brevis.left", 1.0f);
        fullActivation.setActivation("muscle.flexor_pollicis_brevis.left", 1.0f);
        fullActivation.setActivation("muscle.opponens_pollicis.left", 1.0f);
        fullActivation.setActivation("muscle.adductor_pollicis.left", 1.0f);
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

static void testSweptAnatomySdf() {
    // Direct swept-tube primitive distance, elliptical profile, taper, caps.
    auto makeSweep = [](const std::vector<glm::vec3>& pts,
                        const std::vector<glm::vec2>& radii,
                        const glm::vec3& normal) {
        CharacterPrimitive p;
        p.kind = CharacterPrimitiveKind::SweptTube;
        glm::vec3 c(0.0f);
        for (const glm::vec3& v : pts) c += v;
        c /= static_cast<float>(pts.size());
        p.center = c;
        p.rotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
        p.radii = glm::vec3(radii[0].x, radii[0].y, 0.1f);
        p.layer = AnatomicalLayer::Muscle;
        p.style = CharacterMaterialStyle::Muscle;
        for (size_t i = 0; i < pts.size(); ++i) {
            CharacterSweepSample s;
            s.position = pts[i] - c;
            s.radii = radii[i];
            s.normal = normal;
            p.sweep.push_back(s);
        }
        return p;
    };
    {
        const auto p = makeSweep({{0, -0.1f, 0}, {0, 0.1f, 0}},
                                 {{0.02f, 0.02f}, {0.02f, 0.02f}},
                                 {0, 0, 1});
        const float center = CharacterGeometryTemplate::evaluatePrimitive(
            p, {0.0f, 0.0f, 0.0f});
        const float radial = CharacterGeometryTemplate::evaluatePrimitive(
            p, {0.03f, 0.0f, 0.0f});
        const float beyondCap = CharacterGeometryTemplate::evaluatePrimitive(
            p, {0.0f, 0.13f, 0.0f});
        check(closef(center, -0.02f, 1.0e-3f) &&
                  closef(radial, 0.01f, 1.0e-3f) &&
                  closef(beyondCap, 0.01f, 1.5e-3f),
              "swept tube distance matches conservative elliptical metric");
        // Elliptical cross-section: wide along X, thin along Z.
        const auto e = makeSweep({{0, -0.08f, 0}, {0, 0.08f, 0}},
                                 {{0.05f, 0.02f}, {0.05f, 0.02f}},
                                 {0, 0, 1});
        const float wide = CharacterGeometryTemplate::evaluatePrimitive(
            e, {0.04f, 0.0f, 0.0f});
        const float thin = CharacterGeometryTemplate::evaluatePrimitive(
            e, {0.0f, 0.0f, 0.03f});
        check(wide < 0.0f && thin > 0.0f,
              "swept elliptical cross-section is anisotropic");
        // Variable taper.
        const auto t = makeSweep({{0, -0.10f, 0}, {0, 0.10f, 0}},
                                 {{0.03f, 0.03f}, {0.012f, 0.012f}},
                                 {0, 0, 1});
        const float lowerR = CharacterGeometryTemplate::evaluatePrimitive(
            t, {0.025f, -0.09f, 0.0f});
        const float upperR = CharacterGeometryTemplate::evaluatePrimitive(
            t, {0.025f, 0.09f, 0.0f});
        check(lowerR < 0.0f && upperR > 0.0f,
              "swept tube cross-section radius varies along path");
        // Conservative bounds enclose the swept path plus maximum radius.
        glm::vec3 mn, mx;
        CharacterGeometryTemplate::computePrimitiveBounds(t, mn, mx);
        bool boundsOk = true;
        for (const CharacterSweepSample& sample : t.sweep) {
            const glm::vec3 world = t.center + sample.position;
            const float r = std::max(sample.radii.x, sample.radii.y);
            if (world.x - r < mn.x - 1.0e-4f || world.x + r > mx.x + 1.0e-4f ||
                world.y - r < mn.y - 1.0e-4f || world.y + r > mx.y + 1.0e-4f ||
                world.z - r < mn.z - 1.0e-4f || world.z + r > mx.z + 1.0e-4f)
                boundsOk = false;
        }
        check(boundsOk, "swept tube bounds enclose path and radii");
        // Curved multi-station path: finite, Lipschitz and hash-sensitive.
        const auto curved = makeSweep(
            {{0.0f, 0.0f, 0.0f}, {0.04f, 0.04f, 0.01f},
             {0.02f, 0.09f, 0.03f}, {-0.03f, 0.13f, 0.02f}},
            {{0.018f, 0.014f}, {0.022f, 0.016f}, {0.016f, 0.012f},
             {0.010f, 0.009f}},
            {0.0f, 0.0f, 1.0f});
        bool finite = true, lipschitz = true;
        const glm::vec3 dir = glm::normalize(glm::vec3(0.4f, 0.7f, -0.5f));
        const float step = 0.001f;
        for (int i = 0; i < 120; ++i) {
            const float t = static_cast<float>(i) / 119.0f;
            const glm::vec3 p0(-0.06f + 0.16f * t, -0.02f + 0.20f * t,
                               0.06f - 0.12f * t);
            const float f0 = CharacterGeometryTemplate::evaluatePrimitive(
                curved, p0);
            const float f1 = CharacterGeometryTemplate::evaluatePrimitive(
                curved, p0 + dir * step);
            if (!std::isfinite(f0) || !std::isfinite(f1)) finite = false;
            if (std::abs(f1 - f0) > step * 1.15f + 1.0e-5f) lipschitz = false;
        }
        check(finite, "curved swept tube evaluates finite values");
        check(lipschitz, "curved swept tube is locally 1-Lipschitz");
        CharacterPrimitive modified = curved;
        modified.sweep[1].radii.x += 0.004f;
        CharacterGeometryTemplate tplA({curved});
        CharacterGeometryTemplate tplB({modified});
        check(tplA.computeContentHash() != tplB.computeContentHash(),
              "swept sample radii participate in content hash");
        // Sanitization clamps malformed stations and excessive counts.
        CharacterPrimitive bad = curved;
        bad.sweep[0].radii = {0.0f, -0.01f};
        bad.sweep[1].normal = {0.0f, 0.0f, 0.0f};
        for (int i = 0; i < 40; ++i) bad.sweep.push_back(curved.sweep[1]);
        CharacterGeometryTemplate sanitized({bad});
        bool sanitizedOk = sanitized.primitives[0].sweep.size() <= 32 &&
            sanitized.primitives[0].sweep[0].radii.x > 0.0f &&
            sanitized.primitives[0].sweep[0].radii.y > 0.0f &&
            std::isfinite(sanitized.evaluateLocal({0.0f, 0.0f, 0.0f}));
        check(sanitizedOk, "swept sanitize handles degenerate stations/counts");
    }

    // Builder uses swept primitives across all main anatomical groups.
    CharacterSkeleton skeleton;
    CharacterAnatomyProfile profile = CharacterAnatomyProfile::defaultHuman();
    const auto primsA = CharacterAnatomyBuilder::buildAll(skeleton, profile);
    const auto primsB = CharacterAnatomyBuilder::buildAll(skeleton, profile);
    int sweptTotal = 0, sweptMuscle = 0, sweptSkin = 0, sweptTendon = 0;
    for (const CharacterPrimitive& p : primsA) {
        if (p.kind != CharacterPrimitiveKind::SweptTube) continue;
        ++sweptTotal;
        if (p.layer == AnatomicalLayer::Muscle) ++sweptMuscle;
        if (p.layer == AnatomicalLayer::SkinEpidermis) ++sweptSkin;
        if (p.layer == AnatomicalLayer::Tendon) ++sweptTendon;
    }
    check(sweptTotal > 300 && sweptMuscle >= 150 && sweptSkin > 60 &&
              sweptTendon >= 40,
          "builder generates swept muscles/skin/tendons across the body");
    check(primitivesEqual(primsA, primsB) && primsA.size() == primsB.size(),
          "swept anatomy construction is deterministic");
    bool sweptFinite = true;
    for (const CharacterPrimitive& p : primsA) {
        if (p.kind != CharacterPrimitiveKind::SweptTube) continue;
        if (p.sweep.size() < 2 || p.sweep.size() > 32) sweptFinite = false;
        for (const CharacterSweepSample& sample : p.sweep) {
            if (!finiteVec3(sample.position) ||
                !std::isfinite(sample.radii.x) || sample.radii.x <= 0.0f ||
                !std::isfinite(sample.radii.y) || sample.radii.y <= 0.0f ||
                !finiteVec3(sample.normal))
                sweptFinite = false;
        }
    }
    check(sweptFinite, "all swept stations finite with positive radii");

    // Left/right muscle symmetry.
    float mirrorError = 0.0f;
    int mirrorPairs = 0;
    for (size_t i = 0; i < primsA.size(); ++i) {
        const CharacterPrimitive& p = primsA[i];
        if (p.layer != AnatomicalLayer::Muscle) continue;
        if (!characterRegionIsLeft(p.region)) continue;
        CharacterRegion rightRegion = p.region;
        switch (p.region) {
            case CharacterRegion::LeftUpperArm: rightRegion = CharacterRegion::RightUpperArm; break;
            case CharacterRegion::LeftForearm: rightRegion = CharacterRegion::RightForearm; break;
            case CharacterRegion::LeftHand: rightRegion = CharacterRegion::RightHand; break;
            case CharacterRegion::LeftThigh: rightRegion = CharacterRegion::RightThigh; break;
            case CharacterRegion::LeftLowerLeg: rightRegion = CharacterRegion::RightLowerLeg; break;
            case CharacterRegion::LeftFoot: rightRegion = CharacterRegion::RightFoot; break;
            case CharacterRegion::LeftThumb: rightRegion = CharacterRegion::RightThumb; break;
            case CharacterRegion::LeftIndexFinger: rightRegion = CharacterRegion::RightIndexFinger; break;
            case CharacterRegion::LeftMiddleFinger: rightRegion = CharacterRegion::RightMiddleFinger; break;
            case CharacterRegion::LeftRingFinger: rightRegion = CharacterRegion::RightRingFinger; break;
            case CharacterRegion::LeftLittleFinger: rightRegion = CharacterRegion::RightLittleFinger; break;
            default: continue;
        }
        // Find a mirrored center match.
        bool found = false;
        for (const CharacterPrimitive& q : primsA) {
            if (q.layer != AnatomicalLayer::Muscle || q.region != rightRegion)
                continue;
            const glm::vec3 mirrored(-p.center.x, p.center.y, p.center.z);
            if (glm::length(q.center - mirrored) < 6.0e-3f) {
                mirrorError = std::max(mirrorError,
                    glm::length(q.radii - p.radii));
                found = true;
                break;
            }
        }
        if (found) ++mirrorPairs;
    }
    check(mirrorPairs > 50 && mirrorError < 0.008f,
          "bilateral muscles are mirrored in position and swept radii");

    // Dense finite/lipschitz/normals check on complete anatomy.
    CharacterGeometryTemplate full(primsA);
    bool denseFinite = true, denseLipschitz = true;
    const glm::vec3 dir = glm::normalize(glm::vec3(0.3f, 0.8f, 0.5f));
    const float step = 0.0015f;
    for (int i = 0; i < 400; ++i) {
        const float u = static_cast<float>((i * 37) % 100) / 100.0f;
        const float v = static_cast<float>((i * 53) % 100) / 100.0f;
        const float w = static_cast<float>((i * 71) % 100) / 100.0f;
        const glm::vec3 p(-0.32f + 0.64f * u, 0.02f + 1.78f * v,
                          -0.20f + 0.40f * w);
        const float f0 = full.evaluateLocal(p);
        const float f1 = full.evaluateLocal(p + dir * step);
        if (!std::isfinite(f0) || !std::isfinite(f1)) denseFinite = false;
        if (std::abs(f1 - f0) > step * 1.15f + 2.0e-5f) denseLipschitz = false;
    }
    check(denseFinite, "complete anatomy field finite across body volume");
    check(denseLipschitz, "complete anatomy field respects Lipschitz bound");
    bool normalsOk = true;
    for (int i = 0; i < 80; ++i) {
        const float u = static_cast<float>((i * 41) % 100) / 100.0f;
        const float v = static_cast<float>((i * 67) % 100) / 100.0f;
        const glm::vec3 p(0.0f, 0.15f + 1.55f * v, 0.14f + 0.1f * u);
        const glm::vec3 n = full.normalLocal(p);
        if (!finiteVec3(n) || !closef(glm::length(n), 1.0f, 1.0e-3f))
            normalsOk = false;
    }
    check(normalsOk, "complete anatomy normals finite and unit length");

    // Body composition: fat changes silhouette regionally, bones/muscles stay.
    {
        CharacterAnatomyProfile obese = profile;
        obese.fat.applyPreset(BodyTypePreset::Obese);
        const auto obesePrims =
            CharacterAnatomyBuilder::buildAll(skeleton, obese);
        auto regionSkinBounds = [](const std::vector<CharacterPrimitive>& list,
                                   CharacterRegion region) {
            glm::vec3 mn(1.0e30f), mx(-1.0e30f);
            for (const CharacterPrimitive& p : list) {
                if (p.layer != AnatomicalLayer::SkinEpidermis ||
                    p.region != region) continue;
                glm::vec3 a, b;
                CharacterGeometryTemplate::computePrimitiveBounds(p, a, b);
                mn = glm::min(mn, a);
                mx = glm::max(mx, b);
            }
            return mx - mn;
        };
        const glm::vec3 abdomenLean = regionSkinBounds(
            primsA, CharacterRegion::Abdomen);
        const glm::vec3 abdomenObese = regionSkinBounds(
            obesePrims, CharacterRegion::Abdomen);
        const glm::vec3 thighLean = regionSkinBounds(
            primsA, CharacterRegion::LeftThigh);
        const glm::vec3 thighObese = regionSkinBounds(
            obesePrims, CharacterRegion::LeftThigh);
        check(abdomenObese.x > abdomenLean.x + 0.01f &&
                  abdomenObese.z > abdomenLean.z + 0.01f &&
                  thighObese.x > thighLean.x + 0.005f,
              "body fat expands abdominal and thigh silhouettes regionally");
        int boneDiff = 0, muscleDiff = 0;
        for (size_t i = 0; i < primsA.size() &&
                           i < obesePrims.size(); ++i) {
            if (primsA[i].layer != obesePrims[i].layer) { ++boneDiff; continue; }
            if (primsA[i].layer == AnatomicalLayer::Bone &&
                (glm::length(primsA[i].center - obesePrims[i].center) > 1e-6f ||
                 glm::length(primsA[i].radii - obesePrims[i].radii) > 1e-6f))
                ++boneDiff;
            if (primsA[i].layer == AnatomicalLayer::Muscle &&
                (glm::length(primsA[i].center - obesePrims[i].center) > 1e-6f ||
                 glm::length(primsA[i].radii - obesePrims[i].radii) > 1e-6f))
                ++muscleDiff;
        }
        check(boneDiff == 0 && muscleDiff == 0,
              "body fat never scales underlying bone/muscle geometry");
        // Articular/fat/body-type stability across all presets.
        bool allPresetsValid = true;
        for (size_t i = 0; i < kBodyTypePresetCount; ++i) {
            CharacterAnatomyProfile p = CharacterAnatomyProfile::defaultHuman();
            p.applyBodyType(static_cast<BodyTypePreset>(i));
            p.sanitize();
            if (!p.validate()) allPresetsValid = false;
            const auto list = CharacterAnatomyBuilder::buildAll(skeleton, p);
            if (list.size() < 900) allPresetsValid = false;
            for (const CharacterPrimitive& prim : list) {
                if (!primitiveFinite(prim)) allPresetsValid = false;
            }
        }
        check(allPresetsValid,
              "all body type presets build finite valid anatomy");
    }

    // Facial structure placement against the landmark skeleton.
    {
        const auto landmarks =
            AnatomicalLandmarkCatalogue::createDefaultHuman(skeleton);
        const auto rest = skeleton.restWorld();
        const AnatomicalLandmark* eyeLandmark =
            AnatomicalLandmarkCatalogue::find(landmarks, "landmark.eye_left");
        const auto eyePrims = CharacterAnatomyBuilder::buildRegion(
            skeleton, profile, CharacterRegion::LeftEye);
        auto eyeSclera = filterPrimitives(eyePrims,
            [](const CharacterPrimitive& p) {
                return p.style == CharacterMaterialStyle::EyeSclera;
            });
        bool eyeAligned = false;
        if (eyeLandmark && !eyeSclera.empty()) {
            const glm::vec3 landmarkWorld = glm::vec3(
                rest[static_cast<size_t>(eyeLandmark->bone)] *
                glm::vec4(eyeLandmark->localPosition, 1.0f));
            eyeAligned = glm::length(landmarkWorld - eyeSclera[0]->center) < 0.01f;
        }
        check(eyeAligned, "eyeball geometry aligns with anatomical eye landmark");
        auto mouthPrims = CharacterAnatomyBuilder::buildRegion(
            skeleton, profile, CharacterRegion::Mouth);
        auto mouthTeeth = filterPrimitives(mouthPrims,
            [](const CharacterPrimitive& p) {
                return p.layer == AnatomicalLayer::TeethGums &&
                       p.style == CharacterMaterialStyle::Teeth;
            });
        check(mouthTeeth.size() >= 20,
              "mouth region builds individual teeth geometry");
        auto noseSwept = filterPrimitives(
            CharacterAnatomyBuilder::buildRegion(
                skeleton, profile, CharacterRegion::Nose),
            [](const CharacterPrimitive& p) {
                return p.kind == CharacterPrimitiveKind::SweptTube &&
                       p.layer == AnatomicalLayer::SkinEpidermis;
            });
        check(!noseSwept.empty(), "nose dorsum uses a swept SDF");
        auto earSwept = filterPrimitives(
            CharacterAnatomyBuilder::buildRegion(
                skeleton, profile, CharacterRegion::LeftEar),
            [](const CharacterPrimitive& p) {
                return p.kind == CharacterPrimitiveKind::SweptTube;
            });
        check(earSwept.size() >= 2, "ear helix/antihelix use swept SDFs");
    }

    // Hand/foot articulation, swept digits and finger/foot close-up stability.
    {
        bool handsOk = true;
        for (int side = 0; side < 2; ++side) {
            const CharacterRegion hand = side == 0 ? CharacterRegion::LeftHand
                                                    : CharacterRegion::RightHand;
            const auto handPrims = CharacterAnatomyBuilder::buildRegion(
                skeleton, profile, hand);
            int swept = 0;
            for (const CharacterPrimitive& p : handPrims)
                if (p.kind == CharacterPrimitiveKind::SweptTube) ++swept;
            if (swept < 4) handsOk = false;
        }
        check(handsOk, "both hands include swept palmar/aponeurosis geometry");
        CharacterAnatomyProfile fistProfile = profile;
        fistProfile.leftHand.setGesture(HandGesture::Fist);
        const auto fistPrims = CharacterAnatomyBuilder::buildRegion(
            skeleton, fistProfile, CharacterRegion::LeftIndexFinger);
        bool fistFinite = true;
        for (const CharacterPrimitive& p : fistPrims) {
            if (!primitiveFinite(p)) fistFinite = false;
            if (p.kind == CharacterPrimitiveKind::SweptTube) {
                for (const CharacterSweepSample& sample : p.sweep) {
                    if (!finiteVec3(sample.position) ||
                        !std::isfinite(sample.radii.x) ||
                        !std::isfinite(sample.radii.y))
                        fistFinite = false;
                }
            }
        }
        check(fistFinite, "fist articulation keeps swept finger geometry finite");
        const auto footPrims = CharacterAnatomyBuilder::buildRegion(
            skeleton, profile, CharacterRegion::LeftFoot);
        int footSwept = 0;
        for (const CharacterPrimitive& p : footPrims)
            if (p.kind == CharacterPrimitiveKind::SweptTube) ++footSwept;
        check(footSwept >= 5, "foot includes swept arch/fascia geometry");
        // Detail level reduction still yields valid anatomy.
        CharacterAnatomyProfile coarse = profile;
        coarse.anatomyDetail = 0.4f;
        const auto coarsePrims =
            CharacterAnatomyBuilder::buildAll(skeleton, coarse);
        bool coarseOk = coarsePrims.size() > 900;
        for (const CharacterPrimitive& p : coarsePrims)
            if (!primitiveFinite(p)) coarseOk = false;
        CharacterGeometryTemplate coarseTemplate(coarsePrims);
        if (!std::isfinite(coarseTemplate.evaluateLocal({0.0f, 1.7f, 0.1f})))
            coarseOk = false;
        check(coarseOk && coarse.contentHash() != profile.contentHash(),
              "anatomical detail level reduces construction while staying valid");
    }

    // Deformation continuity and finite gradients across poses/configs.
    {
        CharacterAnatomyDeformer def;
        def.configure(skeleton, profile);
        SkeletonPose pose;
        def.update(pose, nullptr, 0.0f, 0.0f, true);
        bool gradientOk = true;
        for (int i = 0; i < 60; ++i) {
            const float u = static_cast<float>((i * 29) % 100) / 100.0f;
            const float v = static_cast<float>((i * 61) % 100) / 100.0f;
            const glm::vec3 p(-0.22f + 0.44f * u, 0.15f + 1.55f * v,
                              0.16f + 0.05f * u);
            if (!std::isfinite(def.evaluateSdf(p))) gradientOk = false;
            glm::vec3 n;
            if (def.evaluateNormal(p, n)) {
                if (!finiteVec3(n) || !closef(glm::length(n), 1.0f, 1.0e-3f))
                    gradientOk = false;
            }
        }
        check(gradientOk, "deformer SDF/normals finite and normalized");
        auto sampleGrid = [&](const SkeletonPose& p) {
            std::vector<float> out;
            out.reserve(200);
            for (int i = 0; i < 200; ++i) {
                const float u = static_cast<float>((i * 17) % 100) / 100.0f;
                const float v = static_cast<float>((i * 43) % 100) / 100.0f;
                out.push_back(def.evaluateSdf(
                    {-0.20f + 0.40f * u, 1.12f + 0.16f * v, 0.02f + 0.12f * v}));
            }
            return out;
        };
        (void)sampleGrid;
        SkeletonPose p0, p1;
        p0.localRotations[static_cast<size_t>(CharacterBoneId::LeftElbow)] =
            glm::angleAxis(glm::radians(-65.0f), glm::vec3(1.0f, 0.0f, 0.0f));
        p1.localRotations[static_cast<size_t>(CharacterBoneId::LeftElbow)] =
            glm::angleAxis(glm::radians(-66.0f), glm::vec3(1.0f, 0.0f, 0.0f));
        auto fieldNearElbow = [&](const SkeletonPose& p) {
            def.update(p, nullptr, 0.0f, 0.0f, false);
            std::vector<float> values;
            for (int i = 0; i < 64; ++i) {
                const float u = static_cast<float>((i * 13) % 64) / 63.0f;
                const float v = static_cast<float>((i * 29) % 64) / 63.0f;
                values.push_back(def.evaluateSdf(
                    {0.13f + 0.16f * u, 1.13f + 0.16f * v, -0.08f + 0.16f * v}));
            }
            return values;
        };
        const auto f0 = fieldNearElbow(p0);
        const auto f1 = fieldNearElbow(p1);
        float maxDelta = 0.0f;
        for (size_t i = 0; i < f0.size() && i < f1.size(); ++i)
            maxDelta = std::max(maxDelta, std::abs(f1[i] - f0[i]));
        check(maxDelta < 0.02f,
              "elbow deformation field is continuous over small angle step");
        // Pose extremes remain finite.
        bool poseFinite = true;
        for (size_t presetIndex = 0; presetIndex < kPosePresetCount;
             ++presetIndex) {
            SkeletonPose posePreset;
            HandParameters lh, rh;
            FacialParameters face;
            PosePresetCatalogue::apply(static_cast<PosePreset>(presetIndex),
                                       posePreset, &lh, &rh, &face);
            def.update(posePreset, nullptr, 0.0f, 0.0f, false);
            for (const CharacterPrimitive& p : def.primitives()) {
                if (!primitiveFinite(p)) poseFinite = false;
                if (p.kind == CharacterPrimitiveKind::SweptTube) {
                    for (const CharacterSweepSample& sample : p.sweep) {
                        if (!finiteVec3(sample.position) ||
                            !std::isfinite(sample.radii.x) ||
                            !std::isfinite(sample.radii.y) ||
                            !finiteVec3(sample.normal))
                            poseFinite = false;
                    }
                }
            }
        }
        check(poseFinite, "all pose presets keep swept anatomy finite");
    }
}


static void testGroupedCompositionAndGpuModel() {
    // Explicit connectivity group isolation: same layer and style but
    // different surface groups must hard-min, not blend.
    CharacterPrimitive a = makeTestSphere(
        {0.0f, 0.0f, 0.0f}, 0.10f, CharacterMaterialStyle::Bone,
        AnatomicalLayer::Bone, CharacterRegion::Head, CharacterBoneId::Head);
    CharacterPrimitive b = makeTestSphere(
        {0.14f, 0.0f, 0.0f}, 0.10f, CharacterMaterialStyle::Bone,
        AnatomicalLayer::Bone, CharacterRegion::Head, CharacterBoneId::Head);
    a.blendRadius = 0.05f;
    b.blendRadius = 0.05f;
    const glm::vec3 probe(0.07f, 0.0f, 0.0f);
    const float hardMin = std::min(
        CharacterGeometryTemplate::evaluatePrimitive(a, probe),
        CharacterGeometryTemplate::evaluatePrimitive(b, probe));
    a.surfaceGroup = 1u;
    b.surfaceGroup = 2u;
    CharacterGeometryTemplate isolated({a, b});
    check(closef(isolated.evaluateLocal(probe), hardMin, 1.0e-5f),
          "distinct surface groups do not smooth-blend in one layer");
    b.surfaceGroup = 1u;
    CharacterGeometryTemplate connected({a, b});
    check(connected.evaluateLocal(probe) < hardMin - 1.0e-4f,
          "same surface group smooth-blends within a layer");

    // Material style separation and winning style attribution.
    CharacterPrimitive c = a;
    c.center = {0.14f, 0.0f, 0.0f};
    c.style = CharacterMaterialStyle::SkinEpidermis;
    c.layer = AnatomicalLayer::SkinEpidermis;
    CharacterGeometryTemplate mixedStyle({a, c});
    const glm::vec3 nearSkin(0.17f, 0.0f, 0.0f);
    AnatomicalLayer outLayer = AnatomicalLayer::Bone;
    CharacterMaterialStyle outStyle = CharacterMaterialStyle::Bone;
    uint32_t outGroup = 0u;
    (void)mixedStyle.evaluateLocalWithStyle(nearSkin, outLayer, outStyle,
                                            &outGroup);
    check(outStyle == CharacterMaterialStyle::SkinEpidermis &&
              outLayer == AnatomicalLayer::SkinEpidermis && outGroup == 1u,
          "combined field attributes nearest primitive material style");
    const float skinPrim = CharacterGeometryTemplate::evaluatePrimitive(c, nearSkin);
    const float bonePrim = CharacterGeometryTemplate::evaluatePrimitive(a, nearSkin);
    check(closef(mixedStyle.evaluateLocal(nearSkin),
                 std::min(skinPrim, bonePrim), 1.0e-5f),
          "different material styles keep a hard boundary");

    // Builder assigns explicit surface groups across regions/layers.
    CharacterSkeleton skeleton;
    CharacterAnatomyProfile profile = CharacterAnatomyProfile::defaultHuman();
    const auto prims = CharacterAnatomyBuilder::buildAll(skeleton, profile);
    std::set<uint32_t> groups;
    int skinBody = 0, legacyGrouped = 0, leftEye = 0, rightEye = 0;
    std::set<uint32_t> muscleGroups;
    for (const CharacterPrimitive& p : prims) {
        groups.insert(p.surfaceGroup);
        if (p.surfaceGroup == CharacterSurfaceGroupId::kLegacyLayer)
            ++legacyGrouped;
        if (p.layer == AnatomicalLayer::SkinEpidermis &&
            p.style == CharacterMaterialStyle::SkinEpidermis) {
            if (p.surfaceGroup == CharacterSurfaceGroupId::kSkinBody)
                ++skinBody;
        }
        if (p.layer == AnatomicalLayer::Muscle)
            muscleGroups.insert(p.surfaceGroup);
        if (p.style == CharacterMaterialStyle::EyeSclera) {
            if (p.region == CharacterRegion::LeftEye) ++leftEye;
            if (p.region == CharacterRegion::RightEye) ++rightEye;
        }
        if (p.layer == AnatomicalLayer::SkinEpidermis &&
            p.style == CharacterMaterialStyle::SkinEpidermis &&
            (p.region == CharacterRegion::Thorax ||
             p.region == CharacterRegion::Abdomen ||
             p.region == CharacterRegion::Pelvis ||
             p.region == CharacterRegion::LeftUpperArm ||
             p.region == CharacterRegion::Neck)) {
            check(p.surfaceGroup == CharacterSurfaceGroupId::kSkinBody,
                  "adjacent skin regions share one connectivity group");
        }
    }
    check(legacyGrouped == 0, "builder assigns explicit surface groups");
    check(skinBody > 100 && groups.size() > 100,
          "surface groups span connected skin and distinct structures");
    check(muscleGroups.size() >= 50,
          "individual muscles remain separate surface groups");
    check(leftEye > 0 && rightEye > 0,
          "left/right eyes are separate surface groups");
    int skinGroupCount = 0;
    for (uint32_t g : groups) {
        if (g == CharacterSurfaceGroupId::kSkinBody) ++skinGroupCount;
    }
    check(skinGroupCount == 1, "skin body connectivity group unique");

    // Shared CPU/GPU model: packed word layout parity + conservative bounds.
    CharacterSdfModel model;
    model.build(prims, 1.0f);
    check(model.valid() && model.primitiveCount() == prims.size() &&
              model.domainCount() > 50 && model.surfaceGroupCount() > 50,
          "character SDF model builds domains/groups from primitives");
    std::vector<glm::vec4> words;
    CharacterSdfPackedField field;
    model.packGpuWords(words, field);
    check(field.valid && !words.empty() &&
              field.primitiveCount == prims.size() &&
              words.size() == field.groupNodeOffset +
                  field.groupNodeCount * 4u,
          "GPU word packing produces complete aligned layout");
    check(field.boundsMin.x <= model.boundsMin().x &&
              field.boundsMax.x >= model.boundsMax().x,
          "packed field carries conservative world bounds");
    glm::vec3 unionMin(1.0e30f), unionMax(-1.0e30f);
    computeBounds(prims, &unionMin, &unionMax);
    check(model.boundsMin().x <= unionMin.x - model.maxBlendRadius() * 0.9f &&
              model.boundsMax().x >= unionMax.x + model.maxBlendRadius() * 0.9f,
          "model bounds expand for smooth-union reach");

    float maxPackedError = 0.0f;
    float maxTemplateError = 0.0f;
    int styleMatches = 0;
    CharacterGeometryTemplate tpl(prims);
    for (int i = 0; i < 40; ++i) {
        const float u = static_cast<float>((i * 17) % 40) / 39.0f;
        const float v = static_cast<float>((i * 29) % 40) / 39.0f;
        const float w = static_cast<float>((i * 13) % 40) / 39.0f;
        const glm::vec3 p = glm::mix(unionMin - glm::vec3(0.02f),
                                     unionMax + glm::vec3(0.02f),
                                     glm::vec3(u, v, w));
        const float direct = model.evaluate(p);
        AnatomicalLayer ml = AnatomicalLayer::Bone;
        CharacterMaterialStyle ms = CharacterMaterialStyle::Bone;
        uint32_t mg = 0u;
        model.evaluateWithLayerAndStyle(p, kAllAnatomicalLayersMask, ml, ms, mg);
        CharacterMaterialStyle packedStyle = CharacterMaterialStyle::Bone;
        AnatomicalLayer packedLayer = AnatomicalLayer::Bone;
        uint32_t packedGroup = 0u;
        const float packed = CharacterSdfModel::evaluatePackedWords(
            words, field, p, kAllAnatomicalLayersMask, &packedStyle,
            &packedLayer, &packedGroup);
        maxPackedError = std::max(maxPackedError, std::abs(direct - packed));
        if (direct < 10.0f && ms == packedStyle && ml == packedLayer &&
            mg == packedGroup)
            ++styleMatches;
        maxTemplateError = std::max(
            maxTemplateError, std::abs(direct - tpl.evaluateLocal(p)));
    }
    check(maxPackedError < 1.0e-4f,
          "packed GPU word evaluation matches direct CPU model");
    check(maxTemplateError < 1.0e-4f,
          "template and deformer model evaluate the same combined field");
    check(styleMatches > 0,
          "packed layout preserves layer/style/surface-group attribution");

    // Layer mask and per-layer distances stay consistent with grouped model.
    const glm::vec3 chest(0.0f, 1.38f, 0.16f);
    std::array<float, kAnatomicalLayerCount> layerDistances;
    model.evaluateLayerDistances(chest, layerDistances);
    float minLayer = 1.0e30f;
    for (float d : layerDistances) minLayer = std::min(minLayer, d);
    check(closef(model.evaluate(chest), minLayer, 1.0e-4f),
          "grouped field equals minimum across layer subfields");
    check(closef(model.evaluate(chest,
                  anatomicalLayerBit(AnatomicalLayer::SkinEpidermis)),
                 model.evaluateLayer(chest, AnatomicalLayer::SkinEpidermis),
                 1.0e-4f),
          "grouped layer mask equals explicit layer evaluation");

    // Conservative Lipschitz field and BVH pruning exactness/stats.
    CharacterSdfQueryStats stats;
    const float nearChest = model.evaluate(chest, kAllAnatomicalLayersMask,
                                           &stats);
    check(std::isfinite(nearChest) && stats.primitivesEvaluated > 0 &&
              stats.primitivesEvaluated < prims.size() &&
              stats.groupNodesVisited > 0,
          "BVH prunes candidate primitives while evaluating the field");
    bool lipschitzOk = true;
    const glm::vec3 dir = glm::normalize(glm::vec3(0.4f, 0.7f, 0.5f));
    const float step = 0.0015f;
    for (int i = 0; i < 120; ++i) {
        const float u = static_cast<float>((i * 31) % 100) / 100.0f;
        const float v = static_cast<float>((i * 47) % 100) / 100.0f;
        const float w = static_cast<float>((i * 59) % 100) / 100.0f;
        const glm::vec3 p(-0.28f + 0.56f * u, 0.05f + 1.72f * v,
                          -0.16f + 0.32f * w);
        const float f0 = model.evaluate(p);
        const float f1 = model.evaluate(p + dir * step);
        if (!std::isfinite(f0) || !std::isfinite(f1) ||
            std::abs(f1 - f0) > step * 1.15f + 1.0e-5f) {
            lipschitzOk = false;
        }
    }
    check(lipschitzOk, "combined grouped field respects 1-Lipschitz bound");
    glm::vec3 n(0.0f);
    check(model.evaluateNormal(chest, n) && finiteVec3(n) &&
              closef(glm::length(n), 1.0f, 1.0e-3f),
          "combined field normal finite and unit length");

    // Point outside conservative bounds stays outside the surface.
    const glm::vec3 farPoint = model.boundsMax() + glm::vec3(0.2f);
    check(model.evaluate(farPoint) > 0.0f,
          "conservative character bounds enclose the zero level set");
}


static void testMorphologyAndAnatomicalContinuity() {
    CharacterSkeleton skeleton;
    CharacterAnatomyProfile base = CharacterAnatomyProfile::defaultHuman();
    check(base.morphology.valid() &&
              closef(base.morphology.effectiveSurfaceBlendScale(), 1.0f),
          "default morphology is neutral and validates");
    CharacterAnatomyProfile badMorph = base;
    badMorph.morphology.surfaceBlendScale = 5.0f;
    check(!badMorph.validate(), "out-of-range morphology rejected");
    CharacterAnatomyProfile morphRound = base;
    morphRound.morphology.surfaceBlendScale = 1.6f;
    morphRound.morphology.surfaceContinuity = 0.8f;
    morphRound.morphology.torsoVolume = 1.15f;
    morphRound.morphology.limbVolume = 1.10f;
    morphRound.morphology.shoulderMorphology = 0.75f;
    morphRound.morphology.jointDefinition = 0.7f;
    morphRound.morphology.facialSoftness = 0.7f;
    morphRound.morphology.handVolume = 1.1f;
    morphRound.morphology.footVolume = 1.1f;
    std::string error;
    check(morphRound.validate(&error), "edited morphology validates: " + error);
    CharacterAnatomyProfile morphLoaded;
    check(morphLoaded.fromJson(morphRound.toJson(), &error) &&
              closef(morphLoaded.morphology.torsoVolume, 1.15f) &&
              closef(morphLoaded.morphology.shoulderMorphology, 0.75f) &&
              closef(morphLoaded.morphology.footVolume, 1.1f) &&
              morphLoaded.contentHash() == morphRound.contentHash(),
          "morphology JSON round-trip and content hash");
    const auto basePrims = CharacterAnatomyBuilder::buildAll(skeleton, base);
    const auto morphPrims =
        CharacterAnatomyBuilder::buildAll(skeleton, morphRound);
    auto skinBoundsFor = [](const std::vector<CharacterPrimitive>& list,
                            CharacterRegion region) {
        glm::vec3 mn(1.0e30f), mx(-1.0e30f);
        bool any = false;
        for (const CharacterPrimitive& p : list) {
            if (p.region != region ||
                p.layer != AnatomicalLayer::SkinEpidermis ||
                p.style != CharacterMaterialStyle::SkinEpidermis)
                continue;
            glm::vec3 a, b;
            CharacterGeometryTemplate::computePrimitiveBounds(p, a, b);
            mn = glm::min(mn, a);
            mx = glm::max(mx, b);
            any = true;
        }
        return std::pair<glm::vec3, glm::vec3>(
            any ? mn : glm::vec3(0.0f), any ? mx : glm::vec3(0.0f));
    };
    const auto baseTorso = skinBoundsFor(basePrims, CharacterRegion::Thorax);
    const auto morphTorso = skinBoundsFor(morphPrims, CharacterRegion::Thorax);
    check(morphTorso.second.x > baseTorso.second.x + 0.005f &&
              morphTorso.second.z > baseTorso.second.z + 0.003f,
          "torso morphology control changes torso skin silhouette");
    const auto baseThigh = skinBoundsFor(basePrims, CharacterRegion::LeftThigh);
    const auto morphThigh = skinBoundsFor(morphPrims, CharacterRegion::LeftThigh);
    check(morphThigh.second.x > baseThigh.second.x + 0.002f,
          "limb morphology changes thigh volume");
    const auto baseHand = skinBoundsFor(basePrims, CharacterRegion::LeftHand);
    const auto morphHand = skinBoundsFor(morphPrims, CharacterRegion::LeftHand);
    check(morphHand.second.x > baseHand.second.x + 0.002f ||
              morphHand.second.y > baseHand.second.y + 0.002f ||
              morphHand.second.z > baseHand.second.z + 0.001f,
          "hand morphology changes palm volume");
    const auto baseFoot = skinBoundsFor(basePrims, CharacterRegion::LeftFoot);
    const auto morphFoot = skinBoundsFor(morphPrims, CharacterRegion::LeftFoot);
    check(morphFoot.second.x > baseFoot.second.x + 0.001f,
          "foot morphology changes foot volume");

    // Surface blend scale/continuity changes the composed field directly.
    CharacterPrimitive a = makeTestSphere(
        {0.0f, 0.0f, 0.0f}, 0.10f, CharacterMaterialStyle::SkinEpidermis,
        AnatomicalLayer::SkinEpidermis, CharacterRegion::Head,
        CharacterBoneId::Head);
    CharacterPrimitive b = makeTestSphere(
        {0.14f, 0.0f, 0.0f}, 0.10f, CharacterMaterialStyle::SkinEpidermis,
        AnatomicalLayer::SkinEpidermis, CharacterRegion::Head,
        CharacterBoneId::Head);
    a.surfaceGroup = b.surfaceGroup = 1u;
    a.blendRadius = b.blendRadius = 0.04f;
    CharacterSdfModel blendBase;
    CharacterSdfModel blendStrong;
    blendBase.build({a, b}, 1.0f);
    blendStrong.build({a, b}, morphRound.morphology.effectiveSurfaceBlendScale());
    const glm::vec3 seam(0.07f, 0.0f, 0.0f);
    check(blendStrong.evaluate(seam) < blendBase.evaluate(seam) - 1.0e-4f,
          "surface blend scale strengthens smooth-union composition");

    // Shoulder / neck / hip / wrist / ankle / face / hands / feet continuity:
    // joint and transition probe points are inside the continuous skin field.
    CharacterSdfModel model;
    model.build(basePrims, 1.0f);
    const uint32_t skinMask = anatomicalLayerBit(AnatomicalLayer::SkinEpidermis);
    struct Probe { glm::vec3 p; const char* what; };
    // Calibrated 1.75 m rest landmarks (see CharacterSkeleton).
    const Probe probes[] = {
        {{0.160f, 1.400f, 0.0f}, "shoulder-to-torso skin overlap"},
        {{0.193f, 1.400f, 0.0f}, "shoulder skin cap"},
        {{0.190f, 1.095f, 0.0f}, "elbow skin overlap"},
        {{0.193f, 0.835f, 0.0f}, "wrist skin overlap"},
        {{0.0f, 1.430f, 0.0f}, "neck-to-torso skin overlap"},
        {{0.0f, 1.585f, 0.0f}, "neck-to-head skin overlap"},
        {{0.085f, 0.900f, 0.0f}, "hip-to-pelvis skin overlap"},
        {{0.085f, 0.480f, 0.0f}, "knee skin overlap"},
        {{0.085f, 0.085f, 0.0f}, "ankle skin overlap"},
        {{0.0f, 1.000f, 0.095f}, "abdomen-to-hip front skin"},
        {{0.0f, 1.300f, 0.100f}, "abdomen-to-thorax front skin"},
        {{0.0f, 1.640f, 0.060f}, "nose-to-face skin root"},
        {{0.205f, 0.760f, 0.0f}, "palm-to-index-finger skin"},
        {{0.070f, 0.018f, 0.088f}, "forefoot-to-hallux skin"},
    };
    for (const Probe& probe : probes) {
        const float d = model.evaluate(probe.p, skinMask);
        check(d < 0.0f && std::isfinite(d),
              std::string("continuous skin at ") + probe.what);
    }

    // Torso front silhouette sampled vertically must be continuous (no
    // thorax/abdomen/pelvis ledge). Find first skin crossing along -Z.
    float maxStep = 0.0f;
    float previousZ = 0.0f;
    bool havePrevious = false;
    for (int i = 0; i <= 55; ++i) {
        const float y = 0.90f + 0.012f * static_cast<float>(i);
        float lo = 0.0f, hi = 0.24f;
        if (model.evaluate({0.0f, y, hi}, skinMask) <= 0.0f) continue;
        for (int it = 0; it < 28; ++it) {
            const float mid = 0.5f * (lo + hi);
            if (model.evaluate({0.0f, y, mid}, skinMask) <= 0.0f) lo = mid;
            else hi = mid;
        }
        const float surfaceZ = 0.5f * (lo + hi);
        if (havePrevious) maxStep = std::max(maxStep, std::abs(surfaceZ - previousZ));
        previousZ = surfaceZ;
        havePrevious = true;
    }
    check(havePrevious && maxStep < 0.016f,
          "torso front silhouette transitions continuously (max step " +
              std::to_string(maxStep) + ")");

    // Breathing/posture remain continuous on the new model and performance
    // acceleration prunes candidates.
    CharacterSdfQueryStats stats;
    const glm::vec3 chestProbe(0.0f, 1.38f, 0.16f);
    std::vector<CharacterPrimitive> completePrims;
    const uint32_t completeMask = characterVisualizationLayerMask(
        CharacterVisualizationMode::Complete);
    for (const CharacterPrimitive& p : basePrims) {
        if ((completeMask & anatomicalLayerBit(p.layer)) != 0u)
            completePrims.push_back(p);
    }
    CharacterSdfModel completeModel;
    completeModel.build(completePrims, 1.0f);
    completeModel.evaluate(chestProbe, kAllAnatomicalLayersMask, &stats);
    // The taper-aware swept-tube BVH slope includes the 1/1.25 far-field
    // compression margin (see CharacterSdfModel::cullSlopeFor), which keeps
    // thin anisotropic sweeps conservative while bounding candidates.
    check(stats.primitivesEvaluated > 0 &&
              stats.primitivesEvaluated < 200u &&
              stats.primitivesEvaluated < completePrims.size(),
          "combined-field acceleration keeps candidate count bounded");
    std::vector<glm::vec4> words;
    CharacterSdfPackedField field;
    model.packGpuWords(words, field);
    check(field.valid && words.size() * sizeof(glm::vec4) < 4u * 1024u * 1024u,
          "character word buffer fits the expanded 4 MiB GPU budget");

    CharacterAnatomyDeformer deformer;
    deformer.configure(skeleton, base);
    SkeletonPose rest;
    deformer.update(rest, nullptr, 0.0f, 0.0f, true);
    bool poseFinite = true;
    bool poseNormals = true;
    for (size_t pi = 0; pi < kPosePresetCount; ++pi) {
        SkeletonPose pose;
        HandParameters lh, rh;
        FacialParameters face;
        PosePresetCatalogue::apply(static_cast<PosePreset>(pi), pose, &lh, &rh,
                                   &face);
        deformer.update(pose, nullptr, 0.0f, 0.0f, false);
        for (int i = 0; i < 24; ++i) {
            const float u = static_cast<float>((i * 19) % 40) / 39.0f;
            const float v = static_cast<float>((i * 31) % 40) / 39.0f;
            const glm::vec3 p(-0.24f + 0.48f * u, 0.10f + 1.62f * v,
                              0.10f);
            const float d = deformer.evaluateSdf(p);
            if (!std::isfinite(d)) poseFinite = false;
            glm::vec3 n(0.0f);
            if (deformer.evaluateNormal(p, n)) {
                if (!finiteVec3(n) || !closef(glm::length(n), 1.0f, 2.0e-3f))
                    poseNormals = false;
            }
        }
    }
    check(poseFinite, "all pose presets produce finite combined anatomy field");
    check(poseNormals, "all pose presets produce stable unit normals");

    // Small pose-step continuity at shoulder and knee.
    auto sampleField = [&](const SkeletonPose& pose, CharacterRegion region,
                           const glm::vec3& origin) {
        deformer.update(pose, nullptr, 0.0f, 0.0f, false);
        std::vector<float> values;
        for (int i = 0; i < 36; ++i) {
            const float u = static_cast<float>((i * 13) % 36) / 35.0f;
            const float v = static_cast<float>((i * 23) % 36) / 35.0f;
            values.push_back(deformer.evaluateSdf(
                origin + glm::vec3(0.10f * u, 0.10f * v, 0.06f * u)));
        }
        (void)region;
        return values;
    };
    auto checkSmallStep = [&](CharacterBoneId bone, const glm::vec3& origin,
                              float a0, float a1, const char* label) {
        SkeletonPose p0 = rest, p1 = rest;
        p0.localRotations[static_cast<size_t>(bone)] =
            glm::angleAxis(glm::radians(a0), glm::vec3(1.0f, 0.0f, 0.0f));
        p1.localRotations[static_cast<size_t>(bone)] =
            glm::angleAxis(glm::radians(a1), glm::vec3(1.0f, 0.0f, 0.0f));
        // Blend around rest by comparing two nearby angles.
        const auto f0 = sampleField(p0, CharacterRegion::Thorax, origin);
        const auto f1 = sampleField(p1, CharacterRegion::Thorax, origin);
        float maxDelta = 0.0f;
        for (size_t i = 0; i < f0.size(); ++i)
            maxDelta = std::max(maxDelta, std::abs(f1[i] - f0[i]));
        check(maxDelta < 0.02f, std::string("continuous deformation at ") + label);
    };
    checkSmallStep(CharacterBoneId::LeftElbow, {0.13f, 1.13f, -0.08f}, -20.0f,
                   -21.0f, "elbow");
    checkSmallStep(CharacterBoneId::LeftKnee, {0.05f, 0.42f, -0.06f}, 15.0f,
                   16.0f, "knee");
}


static void testAnthropometricQualityUpgrade() {
    CharacterSkeleton skeleton;
    CharacterAnatomyProfile profile = CharacterAnatomyProfile::defaultHuman();
    const auto prims = CharacterAnatomyBuilder::buildAll(skeleton, profile);
    const auto rest = skeleton.restWorld();
    auto bonePos = [&](CharacterBoneId b) {
        return glm::vec3(rest[static_cast<size_t>(b)][3]);
    };
    const uint32_t skinMask =
        anatomicalLayerBit(AnatomicalLayer::SkinEpidermis);
    CharacterSdfModel model;
    model.build(prims, profile.morphology.effectiveSurfaceBlendScale());

    // Calibrated anthropometric skeleton segment lengths.
    const float shoulderWidth = std::abs(bonePos(CharacterBoneId::LeftShoulder).x) * 2.0f;
    const float upperArm = bonePos(CharacterBoneId::LeftShoulder).y -
                           bonePos(CharacterBoneId::LeftElbow).y;
    const float forearm = bonePos(CharacterBoneId::LeftElbow).y -
                          bonePos(CharacterBoneId::LeftWrist).y;
    const float handChain = bonePos(CharacterBoneId::LeftWrist).y -
                            bonePos(CharacterBoneId::LeftMiddleDistal).y;
    const float thigh = bonePos(CharacterBoneId::LeftHip).y -
                        bonePos(CharacterBoneId::LeftKnee).y;
    const float shin = bonePos(CharacterBoneId::LeftKnee).y -
                       bonePos(CharacterBoneId::LeftAnkle).y;
    check(shoulderWidth > 0.36f && shoulderWidth < 0.42f,
          "calibrated shoulder breadth within adult band");
    check(upperArm > 0.29f && upperArm < 0.32f &&
              forearm > 0.24f && forearm < 0.28f &&
              handChain > 0.14f && handChain < 0.19f,
          "calibrated arm and hand segment lengths within adult bands");
    check(thigh > 0.40f && thigh < 0.45f && shin > 0.37f && shin < 0.44f,
          "calibrated thigh/shin lengths within adult bands");
    check(bonePos(CharacterBoneId::LeftToe2Distal).z -
              bonePos(CharacterBoneId::LeftAnkle).z > 0.14f,
          "calibrated foot skeleton reaches adult forefoot length");

    // Overall stature and surface silhouette bands.
    const uint32_t topMask = skinMask |
        anatomicalLayerBit(AnatomicalLayer::HairClothing);
    float top = 1.95f;
    while (top > 1.55f && model.evaluate({0.0f, top, 0.0f}, topMask) > 0.0f)
        top -= 0.001f;
    check(top > 1.735f && top < 1.765f,
          "built default stature is calibrated near 1.75 m (top " +
              std::to_string(top) + ")");
    auto surfaceZ = [&](float x, float y, float sign) {
        float inside = 0.0f, outside = 0.25f;
        for (int it = 0; it < 30; ++it) {
            const float mid = 0.5f * (inside + outside);
            if (model.evaluate({x, y, mid * sign}, skinMask) < 0.0f)
                inside = mid;
            else
                outside = mid;
        }
        return 0.5f * (inside + outside) * sign;
    };
    auto torsoDepth = [&](float y) {
        return surfaceZ(0.0f, y, 1.0f) - surfaceZ(0.0f, y, -1.0f);
    };
    const float chestDepth = torsoDepth(1.32f);
    const float waistDepth = torsoDepth(1.10f);
    const float hipDepth = torsoDepth(0.93f);
    check(chestDepth > 0.20f && chestDepth < 0.25f,
          "chest depth within adult target band (" +
              std::to_string(chestDepth) + ")");
    check(waistDepth > 0.17f && waistDepth < 0.21f,
          "waist depth within adult target band (" +
              std::to_string(waistDepth) + ")");
    check(hipDepth > 0.19f && hipDepth < 0.23f,
          "hip depth within adult target band (" +
              std::to_string(hipDepth) + ")");
    check(chestDepth > waistDepth + 0.015f &&
              hipDepth > waistDepth + 0.004f,
          "torso waist tapers relative to chest and hips");

    // Head dimensions and eye/lip/hair geometry placement.
    const auto sclera = filterPrimitives(prims,
        [](const CharacterPrimitive& p) {
            return p.style == CharacterMaterialStyle::EyeSclera;
        });
    check(sclera.size() == 2, "two sclera primitives built");
    if (sclera.size() == 2) {
        const glm::vec3 left = sclera[0]->center.x > 0.0f
            ? sclera[0]->center : sclera[1]->center;
        const glm::vec3 right = sclera[0]->center.x > 0.0f
            ? sclera[1]->center : sclera[0]->center;
        const float ipd = left.x - right.x;
        check(ipd > 0.055f && ipd < 0.072f,
              "interpupillary distance within realistic band (" +
                  std::to_string(ipd) + ")");
        check(left.y > 1.61f && left.y < 1.66f &&
                  std::abs(left.z - right.z) < 0.001f &&
                  std::abs(left.y - right.y) < 0.001f,
              "eyes symmetric and placed at calibrated orbital height");
        check(sclera[0]->radii.x > 0.010f && sclera[0]->radii.x < 0.014f,
              "eyeball radius realistic (~12 mm)");
    }
    const auto lips = filterPrimitives(prims,
        [](const CharacterPrimitive& p) {
            return p.layer == AnatomicalLayer::SkinEpidermis &&
                   p.style == CharacterMaterialStyle::Mucosa &&
                   p.region == CharacterRegion::Mouth;
        });
    const auto lipBounds = [&]() {
        glm::vec3 mn(1.0e9f), mx(-1.0e9f);
        for (const CharacterPrimitive* p : lips) {
            glm::vec3 a, b;
            CharacterGeometryTemplate::computePrimitiveBounds(*p, a, b);
            mn = glm::min(mn, a);
            mx = glm::max(mx, b);
        }
        return std::pair<glm::vec3, glm::vec3>(mn, mx);
    }();
    check(lips.size() >= 2 &&
              lipBounds.second.x - lipBounds.first.x > 0.035f &&
              lipBounds.second.x - lipBounds.first.x < 0.060f &&
              lipBounds.second.y > 1.55f && lipBounds.second.y < 1.59f,
          "mouth vermilion width/height within facial bands");
    const auto noseSkin = filterPrimitives(prims,
        [](const CharacterPrimitive& p) {
            return p.region == CharacterRegion::Nose &&
                   p.layer == AnatomicalLayer::SkinEpidermis;
        });
    glm::vec3 noseMax(-1.0e9f);
    for (const CharacterPrimitive* p : noseSkin) {
        glm::vec3 a, b;
        CharacterGeometryTemplate::computePrimitiveBounds(*p, a, b);
        noseMax = glm::max(noseMax, b);
    }
    check(!noseSkin.empty() && noseMax.z > 0.090f && noseMax.z < 0.125f,
          "nose tip projects naturally from the facial plane");
    const auto hair = filterPrimitives(prims,
        [](const CharacterPrimitive& p) {
            return p.layer == AnatomicalLayer::HairClothing;
        });
    glm::vec3 hairMin(1.0e9f), hairMax(-1.0e9f);
    for (const CharacterPrimitive* p : hair) {
        glm::vec3 a, b;
        CharacterGeometryTemplate::computePrimitiveBounds(*p, a, b);
        hairMin = glm::min(hairMin, a);
        hairMax = glm::max(hairMax, b);
    }
    check(hair.size() >= 6 && hairMax.y > 1.735f && hairMax.y < 1.765f &&
              hairMin.y > 1.58f,
          "shaped scalp hair covers crown without crossing the face");

    // Hands: five articulated digits, independent phalanges, nails, spacing.
    const float mcpX[4] = {
        bonePos(CharacterBoneId::LeftIndexProximal).x,
        bonePos(CharacterBoneId::LeftMiddleProximal).x,
        bonePos(CharacterBoneId::LeftRingProximal).x,
        bonePos(CharacterBoneId::LeftLittleProximal).x};
    check(mcpX[0] - mcpX[1] > 0.014f &&
              mcpX[1] - mcpX[2] > 0.014f &&
              mcpX[2] - mcpX[3] > 0.014f,
          "metacarpal fan separates the four fingers");
    const auto handNails = filterPrimitives(prims,
        [](const CharacterPrimitive& p) {
            return p.layer == AnatomicalLayer::Nails &&
                   (p.region == CharacterRegion::LeftThumb ||
                    p.region == CharacterRegion::LeftIndexFinger ||
                    p.region == CharacterRegion::LeftMiddleFinger ||
                    p.region == CharacterRegion::LeftRingFinger ||
                    p.region == CharacterRegion::LeftLittleFinger);
        });
    check(handNails.size() == 5,
          "left hand has one nail plate per digit");
    for (CharacterRegion digitRegion : {
             CharacterRegion::LeftThumb, CharacterRegion::LeftIndexFinger,
             CharacterRegion::LeftMiddleFinger, CharacterRegion::LeftRingFinger,
             CharacterRegion::LeftLittleFinger}) {
        const auto digitPrims = filterPrimitives(prims,
            [&](const CharacterPrimitive& p) {
                return p.region == digitRegion &&
                       p.layer == AnatomicalLayer::SkinEpidermis &&
                       p.kind == CharacterPrimitiveKind::SweptTube;
            });
        check(digitPrims.size() >= (digitRegion == CharacterRegion::LeftThumb ? 2u : 3u),
              "digit built from individual swept phalanges: " +
                  std::string(characterRegionId(digitRegion)));
    }

    // Feet: adult length/width, arch/sole contact, five separated toes.
    const auto footSkin = filterPrimitives(prims,
        [](const CharacterPrimitive& p) {
            return p.layer == AnatomicalLayer::SkinEpidermis &&
                   (p.region == CharacterRegion::LeftFoot ||
                    p.region == CharacterRegion::LeftFootToes);
        });
    const auto footBounds = [&]() {
        glm::vec3 mn(1.0e9f), mx(-1.0e9f);
        for (const CharacterPrimitive* p : footSkin) {
            glm::vec3 a, b;
            CharacterGeometryTemplate::computePrimitiveBounds(*p, a, b);
            mn = glm::min(mn, a);
            mx = glm::max(mx, b);
        }
        return std::pair<glm::vec3, glm::vec3>(mn, mx);
    }();
    check(footBounds.second.z - footBounds.first.z > 0.22f &&
              footBounds.second.z - footBounds.first.z < 0.29f,
          "foot length within adult band");
    check(footBounds.second.x - footBounds.first.x > 0.07f &&
              footBounds.second.x - footBounds.first.x < 0.115f,
          "foot width within adult band");
    float soleY = -0.1f;
    while (soleY < 0.05f &&
           model.evaluate({0.085f, soleY, 0.06f}, skinMask) > 0.0f)
        soleY += 0.0005f;
    check(soleY > -0.005f && soleY < 0.02f,
          "rest foot sole lies close to the ground plane");
    const auto toeNailsL = filterPrimitives(prims,
        [](const CharacterPrimitive& p) {
            return p.layer == AnatomicalLayer::Nails &&
                   p.region == CharacterRegion::LeftFootToes;
        });
    check(toeNailsL.size() == 5, "five toenails present for the left foot");
    const float toeX[5] = {
        bonePos(CharacterBoneId::LeftHalluxProximal).x,
        bonePos(CharacterBoneId::LeftToe2Proximal).x,
        bonePos(CharacterBoneId::LeftToe3Proximal).x,
        bonePos(CharacterBoneId::LeftToe4Proximal).x,
        bonePos(CharacterBoneId::LeftToe5Proximal).x};
    bool toeSpreadOk = true;
    for (int i = 0; i < 4; ++i)
        if (toeX[i + 1] - toeX[i] < 0.011f) toeSpreadOk = false;
    check(toeSpreadOk, "five metatarsals spread into separated toes");

    // Superellipse exponent and flattened-cap extension: CPU/template parity
    // and conservative bounds.
    {
        CharacterPrimitive p;
        p.kind = CharacterPrimitiveKind::SweptTube;
        p.style = CharacterMaterialStyle::Muscle;
        p.layer = AnatomicalLayer::Muscle;
        p.region = CharacterRegion::LeftForearm;
        p.bone = CharacterBoneId::LeftRadius;
        p.profilePower = 2.7f;
        p.sweepCapScale = 0.85f;
        const std::vector<glm::vec2> radii = {
            {0.050f, 0.028f}, {0.048f, 0.027f}, {0.040f, 0.024f}};
        const std::vector<glm::vec3> pts = {
            {0.0f, -0.09f, 0.0f}, {0.01f, 0.0f, 0.006f},
            {0.0f, 0.09f, 0.0f}};
        glm::vec3 c(0.0f);
        for (const glm::vec3& q : pts) c += q;
        c /= 3.0f;
        p.center = c;
        p.radii = glm::vec3(0.046f, 0.026f, 0.09f);
        for (size_t i = 0; i < pts.size(); ++i) {
            CharacterSweepSample sample;
            sample.position = pts[i] - c;
            sample.radii = radii[i];
            sample.normal = {0.0f, 0.0f, 1.0f};
            p.sweep.push_back(sample);
        }
        CharacterPrimitive circle = p;
        circle.profilePower = 2.0f;
        CharacterSdfModel modelSuper, modelCircle;
        modelSuper.build({p}, 1.0f);
        modelCircle.build({circle}, 1.0f);
        const glm::vec3 diagonal(0.036f, 0.0f, 0.019f);
        const float superD = modelSuper.evaluate(diagonal);
        const float circleD = modelCircle.evaluate(diagonal);
        check(std::abs(superD - circleD) > 1.0e-3f &&
                  std::isfinite(superD) && std::isfinite(circleD),
              "superellipse exponent reshapes diagonal cross-section");
        float maxParity = 0.0f;
        for (int i = 0; i < 20; ++i) {
            const glm::vec3 q(-0.09f + 0.18f * ((i * 37) % 20) / 19.0f,
                              -0.14f + 0.28f * ((i * 53) % 20) / 19.0f,
                              -0.06f + 0.12f * ((i * 71) % 20) / 19.0f);
            const float a = modelSuper.evaluate(q);
            const float b = CharacterGeometryTemplate::evaluatePrimitive(p, q);
            maxParity = std::max(maxParity, std::abs(a - b));
        }
        check(maxParity < 1.0e-4f,
              "model and template agree on superellipse/cap swept metric");
        CharacterPrimitive flattened = p;
        flattened.sweepCapScale = 0.35f;
        CharacterSdfModel modelFlat;
        modelFlat.build({flattened}, 1.0f);
        const glm::vec3 axial(0.0f, 0.135f, 0.0f);
        check(modelFlat.evaluate(axial) > modelSuper.evaluate(axial) + 1.0e-3f,
              "sweep cap scale shortens axial swept end caps");
        CharacterGeometryTemplate tplSuper({p});
        CharacterGeometryTemplate tplFlat({flattened});
        check(tplSuper.computeContentHash() != tplFlat.computeContentHash(),
              "superellipse/cap parameters participate in geometry hash");
        glm::vec3 mn, mx;
        CharacterGeometryTemplate::computePrimitiveBounds(p, mn, mx);
        bool sweptBoundsOk = true;
        for (const CharacterSweepSample& sample : p.sweep) {
            const glm::vec3 world = p.center + sample.position;
            const float r = std::max(sample.radii.x, sample.radii.y);
            if (world.x - r < mn.x - 1.0e-4f || world.x + r > mx.x + 1.0e-4f ||
                world.y - r < mn.y - 1.0e-4f || world.y + r > mx.y + 1.0e-4f ||
                world.z - r < mn.z - 1.0e-4f || world.z + r > mx.z + 1.0e-4f)
                sweptBoundsOk = false;
        }
        check(sweptBoundsOk,
              "superellipse swept bounds remain conservative");
    }

    // Deterministic rebuild and incremental region rebuild subset isolation.
    {
        const auto again = CharacterAnatomyBuilder::buildAll(skeleton, profile);
        check(primitivesEqual(prims, again),
              "calibrated anatomy build is deterministic across runs");
        SkeletonPose pose;
        CharacterAnatomyDeformer deformer;
        deformer.configure(skeleton, profile);
        deformer.update(pose, nullptr, 0.0f, 0.0f, true);
        const auto fullList = CharacterAnatomyBuilder::buildAll(skeleton, profile);
        const auto handList = CharacterAnatomyBuilder::buildRegion(
            skeleton, profile, CharacterRegion::LeftHand);
        check(!handList.empty(), "isolated hand region rebuild produces geometry");
    }
}

static void testMuscleAnatomyUpgrade() {
    CharacterSkeleton skeleton;
    CharacterAnatomyProfile base = CharacterAnatomyProfile::defaultHuman();
    const auto rest = skeleton.restWorld();
    const auto muscles = MuscleCatalogue::createDefaultHuman();
    check(muscles.size() == 366,
          "muscle catalogue includes trapezius parts, anconeus, extensor "
          "pollicis, intercostals, quadratus lumborum, SCM, deep hip "
          "rotators and added facial muscles (366 total)");

    const char* addedMuscles[] = {
        "trapezius_transversus", "trapezius_ascendens", "anconeus",
        "forearm_extensor_pollicis_longus",
        "forearm_extensor_pollicis_brevis", "piriformis",
        "obturator_internus", "obturator_externus", "gemellus_superior", "gemellus_inferior",
        "quadratus_femoris", "intercostales_externi",
        "intercostales_interni", "quadratus_lumborum",
        "sternocleidomastoid"};
    bool addedPresent = true;
    for (const char* baseName : addedMuscles) {
        const std::string left = std::string("muscle.") + baseName + ".left";
        const std::string right = std::string("muscle.") + baseName + ".right";
        if (!MuscleCatalogue::find(muscles, left.c_str()) ||
            !MuscleCatalogue::find(muscles, right.c_str()))
            addedPresent = false;
    }
    check(addedPresent,
          "new anatomical muscle definitions are present bilaterally");

    const auto worldOf = [&](const MuscleDefinition& m, bool insertion) {
        const CharacterBoneId bone = insertion ? m.insertionBone : m.originBone;
        const glm::vec3 local = insertion ? m.insertionLocal : m.originLocal;
        return glm::vec3(rest[static_cast<size_t>(bone)] *
                         glm::vec4(local, 1.0f));
    };
    const auto pathAt = [](const std::vector<glm::vec3>& path, float t) {
        if (path.empty()) return glm::vec3(0.0f);
        if (path.size() == 1u) return path.front();
        const float scaled = std::clamp(t, 0.0f, 1.0f) *
                             static_cast<float>(path.size() - 1);
        const size_t i = std::min(static_cast<size_t>(scaled), path.size() - 2);
        return glm::mix(path[i], path[i + 1],
                        scaled - static_cast<float>(i));
    };

    int routeComplete = 0;
    int finiteExtents = 0;
    std::set<std::vector<float>> profileShapes;
    int archCounts[static_cast<size_t>(MuscleArchitecture::Count)] = {};
    int pennateDefs = 0;
    int pennateSkewedFibres = 0;
    int tendonFractionsValid = 0;
    bool pathsStayInBody = true;
    bool allAttachmentsExact = true;
    for (const MuscleDefinition& m : muscles) {
        if (m.restPath.size() >= 7u) ++routeComplete;
        const auto finiteNonNeg = [](const glm::vec3& v) {
            return std::isfinite(v.x) && std::isfinite(v.y) &&
                   std::isfinite(v.z) && v.x >= 0.0f && v.y >= 0.0f &&
                   v.z >= 0.0f;
        };
        if (finiteNonNeg(m.originAttachmentExtent) &&
            finiteNonNeg(m.insertionAttachmentExtent))
            ++finiteExtents;
        if (m.proximalTendonFraction + m.distalTendonFraction < 0.72f &&
            m.aponeurosisFraction >= 0.0f && m.aponeurosisFraction <= 1.0f)
            ++tendonFractionsValid;
        const size_t ai = static_cast<size_t>(m.architecture);
        if (ai < static_cast<size_t>(MuscleArchitecture::Count))
            ++archCounts[ai];
        profileShapes.insert(m.bellyProfile);
        if (muscleArchitectureIsPennate(m.architecture) &&
            m.fiberAngleDeg > 4.0f) {
            ++pennateDefs;
            const glm::vec3 chord = m.restPath.back() - m.restPath.front();
            if (glm::length(chord) > 1.0e-5f) {
                const float parallel = std::abs(glm::dot(
                    m.fiberDirection, glm::normalize(chord)));
                if (parallel < 0.995f) ++pennateSkewedFibres;
            }
        }
        for (const glm::vec3& p : m.restPath) {
            if (p.x < -0.36f || p.x > 0.36f || p.y < -0.05f ||
                p.y > 1.88f || p.z < -0.26f || p.z > 0.26f)
                pathsStayInBody = false;
        }
        if (glm::length(worldOf(m, false) - m.restPath.front()) > 1.0e-4f ||
            glm::length(worldOf(m, true) - m.restPath.back()) > 1.0e-4f)
            allAttachmentsExact = false;
    }
    check(routeComplete == 366,
          "every muscle has an explicit multi-waypoint route (no generic fallback)");
    check(finiteExtents == 366 && tendonFractionsValid == 366,
          "muscle attachment extents and tendon/aponeurosis fractions are valid");
    check(allAttachmentsExact && pathsStayInBody,
          "muscle routes keep exact bone attachments inside the body envelope");
    check(profileShapes.size() >= 50,
          "muscle belly profiles are distinct per anatomical definition");
    check(archCounts[static_cast<size_t>(MuscleArchitecture::Fusiform)] > 10 &&
              archCounts[static_cast<size_t>(MuscleArchitecture::ParallelStrap)] > 10 &&
              archCounts[static_cast<size_t>(MuscleArchitecture::Convergent)] > 10 &&
              archCounts[static_cast<size_t>(MuscleArchitecture::Unipennate)] > 5 &&
              archCounts[static_cast<size_t>(MuscleArchitecture::Bipennate)] > 3 &&
              archCounts[static_cast<size_t>(MuscleArchitecture::Multipennate)] > 3 &&
              archCounts[static_cast<size_t>(MuscleArchitecture::Circular)] >= 2 &&
              archCounts[static_cast<size_t>(MuscleArchitecture::Sphincter)] >= 1,
          "fusiform, strap, convergent, pennate, circular and sphincter architectures represented");
    check(pennateDefs >= 20 && pennateSkewedFibres == pennateDefs,
          "pennate muscles carry fibre directions skewed from their centreline");

    // Broad attachments are regions rather than isolated points.
    const auto extentLength = [](const glm::vec3& v) {
        return glm::length(v);
    };
    const MuscleDefinition* pectSt = MuscleCatalogue::find(
        muscles, "muscle.pectoralis_major_sternocostal.left");
    const MuscleDefinition* lat = MuscleCatalogue::find(
        muscles, "muscle.latissimus_dorsi.left");
    const MuscleDefinition* gluteMax = MuscleCatalogue::find(
        muscles, "muscle.gluteus_maximus.left");
    const MuscleDefinition* anconeus = MuscleCatalogue::find(
        muscles, "muscle.anconeus.left");
    check(pectSt && lat && gluteMax && anconeus &&
              extentLength(pectSt->originAttachmentExtent) > 0.03f &&
              extentLength(lat->originAttachmentExtent) > 0.05f &&
              extentLength(gluteMax->originAttachmentExtent) > 0.04f &&
              extentLength(anconeus->originAttachmentExtent) < 0.02f,
          "broad muscular origins use attachment regions while compact tendons stay point-like");

    // Layering and compartment relationships.
    const auto depthOf = [&](const char* id) {
        const MuscleDefinition* m = MuscleCatalogue::find(muscles, id);
        return m ? static_cast<int>(m->depthLayer) : -1;
    };
    check(depthOf("muscle.pectoralis_major_sternocostal.left") <
              depthOf("muscle.pectoralis_minor.left") &&
              depthOf("muscle.obliques_external.left") <
              depthOf("muscle.obliques_internal.left") &&
              depthOf("muscle.obliques_internal.left") <
              depthOf("muscle.transversus_abdominis.left") &&
              depthOf("muscle.gluteus_maximus.left") <
              depthOf("muscle.gluteus_medius.left") &&
              depthOf("muscle.gluteus_medius.left") <
              depthOf("muscle.gluteus_minimus.left") &&
              depthOf("muscle.gluteus_medius.left") <
              depthOf("muscle.piriformis.left") &&
              depthOf("muscle.forearm_flexor_digitorum_superficialis.left") <
              depthOf("muscle.forearm_flexor_digitorum_profundus.left") &&
              depthOf("muscle.gastrocnemius_medialis.left") <
              depthOf("muscle.soleus.left") &&
              depthOf("muscle.soleus.left") <
              depthOf("muscle.tibialis_posterior.left"),
          "chest, abdominal, gluteal, forearm and calf muscles occupy correct depth layers");

    // Corrected attachment locations and characteristic trajectories.
    if (pectSt && lat && gluteMax) {
        const glm::vec3 pectO = worldOf(*pectSt, false);
        const glm::vec3 pectI = worldOf(*pectSt, true);
        const glm::vec3 latO = worldOf(*lat, false);
        const glm::vec3 latI = worldOf(*lat, true);
        const glm::vec3 gluteO = worldOf(*gluteMax, false);
        check(pectO.z > 0.06f && pectO.y > 1.32f && pectO.x < 0.10f &&
                  pectI.x > 0.15f && pectI.y > 1.32f,
              "pectoralis major arises on the anterior chest and inserts on the humerus");
        check(latO.z < -0.05f && latO.y < 1.25f &&
                  latI.x > 0.17f && latI.y > 1.30f,
              "latissimus dorsi sweeps from thoracolumbar fascia to the humerus");
        check(gluteO.z < -0.05f && gluteO.y < 1.02f &&
                  worldOf(*gluteMax, true).z < 0.0f,
              "gluteus maximus occupies the posterior pelvis and femur");
    }
    const MuscleDefinition* bLong = MuscleCatalogue::find(
        muscles, "muscle.biceps_long_head.left");
    const MuscleDefinition* bShort = MuscleCatalogue::find(
        muscles, "muscle.biceps_short_head.left");
    const MuscleDefinition* bParent = MuscleCatalogue::find(
        muscles, "muscle.biceps_brachii.left");
    if (bLong && bShort && bParent) {
        const glm::vec3 oL = worldOf(*bLong, false);
        const glm::vec3 oS = worldOf(*bShort, false);
        const glm::vec3 iL = worldOf(*bLong, true);
        const glm::vec3 iS = worldOf(*bShort, true);
        check(glm::length(oL - oS) > 0.015f &&
                  glm::length(iL - iS) < 0.015f &&
                  glm::length(pathAt(bLong->restPath, 0.35f) -
                              pathAt(bShort->restPath, 0.35f)) > 0.006f &&
                  bParent->baseRadius < bLong->baseRadius * 1.35f,
              "biceps heads have separate scapular origins and trajectories before the distal belly");
    }
    const MuscleDefinition* triLong = MuscleCatalogue::find(
        muscles, "muscle.triceps_long_head.left");
    const MuscleDefinition* triLat = MuscleCatalogue::find(
        muscles, "muscle.triceps_lateral_head.left");
    const MuscleDefinition* triMed = MuscleCatalogue::find(
        muscles, "muscle.triceps_medial_head.left");
    if (triLong && triLat && triMed) {
        check(glm::length(worldOf(*triLong, false) - worldOf(*triLat, false)) > 0.04f &&
                  glm::length(worldOf(*triLat, false) - worldOf(*triMed, false)) > 0.02f &&
                  glm::length(worldOf(*triLong, true) - worldOf(*triMed, true)) < 0.012f,
              "triceps heads have distinct origins and converge at the olecranon");
    }
    const MuscleDefinition* trapU = MuscleCatalogue::find(
        muscles, "muscle.trapezius.left");
    const MuscleDefinition* trapT = MuscleCatalogue::find(
        muscles, "muscle.trapezius_transversus.left");
    const MuscleDefinition* trapA = MuscleCatalogue::find(
        muscles, "muscle.trapezius_ascendens.left");
    if (trapU && trapT && trapA) {
        check(worldOf(*trapU, false).y > worldOf(*trapA, false).y + 0.12f &&
                  glm::length(worldOf(*trapU, true) - worldOf(*trapA, true)) > 0.025f &&
                  trapU->restPath.size() >= 7u && trapA->restPath.size() >= 7u,
              "trapezius descending, transverse and ascending parts cover distinct regions");
    }
    const MuscleDefinition* vm = MuscleCatalogue::find(
        muscles, "muscle.vastus_medialis.left");
    const MuscleDefinition* vl = MuscleCatalogue::find(
        muscles, "muscle.vastus_lateralis.left");
    const MuscleDefinition* rf = MuscleCatalogue::find(
        muscles, "muscle.rectus_femoris.left");
    if (vm && vl && rf) {
        const float midM = pathAt(vm->restPath, 0.5f).x;
        const float midR = pathAt(rf->restPath, 0.5f).x;
        const float midL = pathAt(vl->restPath, 0.5f).x;
        check(midM < midR - 0.015f && midL > midR + 0.02f &&
                  worldOf(*vm, true).y < worldOf(*vl, false).y + 0.10f,
              "vastus medialis, rectus femoris and vastus lateralis occupy distinct thigh compartments");
    }
    const MuscleDefinition* sart = MuscleCatalogue::find(
        muscles, "muscle.sartorius.left");
    if (sart) {
        const glm::vec3 o = worldOf(*sart, false);
        const glm::vec3 i = worldOf(*sart, true);
        const glm::vec3 mid = pathAt(sart->restPath, 0.35f);
        check(mid.x > std::max(o.x, i.x) + 0.006f &&
                  mid.x > i.x + 0.030f && mid.z > 0.02f &&
                  sart->architecture == MuscleArchitecture::ParallelStrap,
              "sartorius follows its oblique strap course across the anterior thigh");
    }
    const MuscleDefinition* fcr = MuscleCatalogue::find(
        muscles, "muscle.forearm_flexor_carpi_radialis.left");
    const MuscleDefinition* ecrl = MuscleCatalogue::find(
        muscles, "muscle.forearm_extensor_carpi_radialis_longus.left");
    if (fcr && ecrl) {
        const glm::vec3 fMid = pathAt(fcr->restPath, 0.45f);
        const glm::vec3 eMid = pathAt(ecrl->restPath, 0.45f);
        check(fMid.z > eMid.z + 0.02f &&
                  worldOf(*fcr, false).x < worldOf(*ecrl, false).x - 0.015f,
              "forearm flexor and extensor compartments separate anteriorly and medially");
    }
    const MuscleDefinition* gMed = MuscleCatalogue::find(
        muscles, "muscle.gastrocnemius_medialis.left");
    const MuscleDefinition* gLat = MuscleCatalogue::find(
        muscles, "muscle.gastrocnemius_lateralis.left");
    const MuscleDefinition* soleus = MuscleCatalogue::find(
        muscles, "muscle.soleus.left");
    if (gMed && gLat && soleus) {
        check(pathAt(gMed->restPath, 0.5f).x <
                  pathAt(gLat->restPath, 0.5f).x - 0.025f &&
                  worldOf(*soleus, false).y < worldOf(*gMed, false).y - 0.08f &&
                  glm::length(worldOf(*gMed, true) - worldOf(*soleus, true)) < 0.025f,
              "gastrocnemius heads straddle soleus and converge on the Achilles/calcaneus");
    }
    const MuscleDefinition* rectusAb = MuscleCatalogue::find(
        muscles, "muscle.rectus_abdominis.left");
    if (rectusAb) {
        int dips = 0;
        for (size_t i = 1; i + 1 < rectusAb->bellyProfile.size(); ++i) {
            if (rectusAb->bellyProfile[i] < rectusAb->bellyProfile[i - 1] &&
                rectusAb->bellyProfile[i] < rectusAb->bellyProfile[i + 1])
                ++dips;
        }
        check(dips >= 2,
              "rectus abdominis profile models segmented tendinous intersections");
    }

    const auto muscleIndex = [&](const char* id) {
        for (size_t i = 0; i < muscles.size(); ++i)
            if (muscles[i].id == id) return static_cast<int>(i);
        return -1;
    };
    const auto findMusclePrim = [&](const std::vector<CharacterPrimitive>& list,
                                    int index) {
        if (index < 0) return static_cast<const CharacterPrimitive*>(nullptr);
        const uint32_t group = CharacterSurfaceGroupId::muscle(
            static_cast<uint32_t>(index));
        for (const CharacterPrimitive& p : list)
            if (p.layer == AnatomicalLayer::Muscle &&
                p.surfaceGroup == group)
                return &p;
        return static_cast<const CharacterPrimitive*>(nullptr);
    };
    // Activation contracts: shortening along the anatomical route, radial
    // thickening, approximate volume, fixed tendon endpoints.
    {
        MuscleActivationState quiet;
        MuscleActivationState active;
        active.setActivation("muscle.biceps_long_head.left", 1.0f);
        const auto restPrims = CharacterAnatomyBuilder::buildAll(
            skeleton, base, SkeletonPose{}, &quiet, 0.0f, 0.0f);
        const auto activePrims = CharacterAnatomyBuilder::buildAll(
            skeleton, base, SkeletonPose{}, &active, 0.0f, 0.0f);
        const int idx = muscleIndex("muscle.biceps_long_head.left");
        const CharacterPrimitive* rp = findMusclePrim(restPrims, idx);
        const CharacterPrimitive* ap = findMusclePrim(activePrims, idx);
        check(rp && ap && rp->sweep.size() >= 7u &&
                  rp->sweep.size() == ap->sweep.size(),
              "biceps long head builds a multi-station swept belly");
        if (rp && ap) {
            double volR = 0.0, volA = 0.0;
            double lenR = 0.0, lenA = 0.0;
            double meanRR = 0.0, meanRA = 0.0;
            for (size_t i = 0; i < rp->sweep.size(); ++i) {
                const auto& sr = rp->sweep[i];
                const auto& sa = ap->sweep[i];
                meanRR += 0.5 * (sr.radii.x + sr.radii.y);
                meanRA += 0.5 * (sa.radii.x + sa.radii.y);
                if (i > 0) {
                    lenR += glm::length(sr.position - rp->sweep[i - 1].position);
                    lenA += glm::length(sa.position - ap->sweep[i - 1].position);
                }
            }
            meanRR /= static_cast<double>(rp->sweep.size());
            meanRA /= static_cast<double>(ap->sweep.size());
            volR = 3.14159265 * meanRR * meanRR * lenR;
            volA = 3.14159265 * meanRA * meanRA * lenA;
            const double volRatio = volA / std::max(volR, 1.0e-12);
            const float midR = 0.5f * (rp->sweep[rp->sweep.size() / 2].radii.x +
                                       rp->sweep[rp->sweep.size() / 2].radii.y);
            const float midA = 0.5f * (ap->sweep[ap->sweep.size() / 2].radii.x +
                                       ap->sweep[ap->sweep.size() / 2].radii.y);
            const float endR = 0.5f * (rp->sweep.front().radii.x +
                                       rp->sweep.front().radii.y);
            const float endA = 0.5f * (ap->sweep.front().radii.x +
                                       ap->sweep.front().radii.y);
            check(midA > midR * 1.03f,
                  "biceps long head contracts into a thicker belly");
            check(volRatio > 0.80 && volRatio < 1.45,
                  "biceps long head contraction keeps plausible volume (ratio " +
                      std::to_string(volRatio) + ")");
            const glm::quat rq = glm::normalize(rp->rotation);
            const glm::quat aq = glm::normalize(ap->rotation);
            const glm::vec3 restFront =
                rp->center + rq * rp->sweep.front().position;
            const glm::vec3 activeFront =
                ap->center + aq * ap->sweep.front().position;
            const glm::vec3 restBack =
                rp->center + rq * rp->sweep.back().position;
            const glm::vec3 activeBack =
                ap->center + aq * ap->sweep.back().position;
            check(glm::length(activeFront - restFront) < 1.0e-5f &&
                      glm::length(activeBack - restBack) < 1.0e-5f,
                  "tendon attachments stay fixed during contraction");
            check(std::abs(ap->sweep.front().radii.x - rp->sweep.front().radii.x) <
                      0.05f * std::max(endR, 0.001f) &&
                      std::abs(ap->sweep.back().radii.x -
                               rp->sweep.back().radii.x) <
                          0.05f * std::max(ap->sweep.back().radii.x, 0.001f),
                  "tendon transitions remain stiff during contraction");
            check(lenA < lenR * 1.02f && lenA > lenR * 0.55f,
                  "contracted biceps belly remains continuous along its anatomical route");
            (void)endA;
        }
    }

    // Studio profile controls affect real geometry / deformation and persist.
    {
        CharacterAnatomyProfile stretched = base;
        stretched.muscleBellyLengthScale = 1.30f;
        CharacterAnatomyProfile compact = base;
        compact.muscleBellyLengthScale = 0.75f;
        const auto restA = CharacterAnatomyBuilder::buildAll(
            skeleton, base, SkeletonPose{}, nullptr, 0.0f, 0.0f);
        const auto restB = CharacterAnatomyBuilder::buildAll(
            skeleton, stretched, SkeletonPose{}, nullptr, 0.0f, 0.0f);
        const auto restC = CharacterAnatomyBuilder::buildAll(
            skeleton, compact, SkeletonPose{}, nullptr, 0.0f, 0.0f);
        const int idx = muscleIndex("muscle.rectus_femoris.left");
        const CharacterPrimitive* pA = findMusclePrim(restA, idx);
        const CharacterPrimitive* pB = findMusclePrim(restB, idx);
        const CharacterPrimitive* pC = findMusclePrim(restC, idx);
        check(pA && pB && pC && !primitivesEqual(restA, restB) &&
                  !primitivesEqual(restA, restC),
              "global belly length control changes generated muscle geometry");

        CharacterAnatomyProfile highPen = base;
        highPen.musclePennationScale = 1.50f;
        CharacterAnatomyProfile lowPen = base;
        lowPen.musclePennationScale = 0.50f;
        const auto penA = CharacterAnatomyBuilder::buildAll(
            skeleton, highPen, SkeletonPose{}, nullptr, 0.0f, 0.0f);
        const auto penB = CharacterAnatomyBuilder::buildAll(
            skeleton, lowPen, SkeletonPose{}, nullptr, 0.0f, 0.0f);
        const int soleusIdx = muscleIndex("muscle.soleus.left");
        const CharacterPrimitive* sA = findMusclePrim(penA, soleusIdx);
        const CharacterPrimitive* sB = findMusclePrim(penB, soleusIdx);
        bool penAspectDiffers = false;
        if (sA && sB && sA->sweep.size() == sB->sweep.size()) {
            const size_t mid = sA->sweep.size() / 2;
            const float ratioA = sA->sweep[mid].radii.x /
                                 std::max(sA->sweep[mid].radii.y, 1.0e-5f);
            const float ratioB = sB->sweep[mid].radii.x /
                                 std::max(sB->sweep[mid].radii.y, 1.0e-5f);
            penAspectDiffers = ratioA > ratioB * 1.03f;
        }
        check(penAspectDiffers,
              "global pennation control changes pennate belly cross-section geometry");

        CharacterAnatomyProfile noSkin = base;
        noSkin.muscleSkinInfluence = 0.0f;
        MuscleActivationState active;
        active.setActivation("muscle.biceps_brachii.left", 1.0f);
        const auto skinA = CharacterAnatomyBuilder::buildAll(
            skeleton, base, SkeletonPose{}, &active, 0.0f, 0.0f);
        const auto skinB = CharacterAnatomyBuilder::buildAll(
            skeleton, noSkin, SkeletonPose{}, &active, 0.0f, 0.0f);
        const auto skinQuiet = CharacterAnatomyBuilder::buildAll(
            skeleton, base, SkeletonPose{}, nullptr, 0.0f, 0.0f);
        float shiftA = 0.0f, shiftB = 0.0f;
        for (size_t i = 0; i < skinA.size() && i < skinB.size(); ++i) {
            if (skinA[i].region == CharacterRegion::LeftUpperArm &&
                skinA[i].layer == AnatomicalLayer::SkinEpidermis &&
                skinA[i].style == CharacterMaterialStyle::SkinEpidermis) {
                if (i < skinQuiet.size())
                    shiftA = std::max(shiftA,
                        glm::length(skinA[i].center - skinQuiet[i].center));
                shiftB = std::max(shiftB,
                    glm::length(skinB[i].center - skinQuiet[i].center));
            }
        }
        check(shiftA > 0.0004f && shiftA < 0.010f && shiftB < 1.0e-6f,
              "skin contour influence scales controlled muscle-driven surface deformation");

        CharacterAnatomyProfile custom = base;
        custom.muscleBellyLengthScale = 1.18f;
        custom.musclePennationScale = 1.22f;
        custom.muscleSkinInfluence = 0.83f;
        check(custom.validate(), "muscle architecture profile controls validate");
        const geojson::Value json = custom.toJson();
        CharacterAnatomyProfile roundtrip;
        check(roundtrip.fromJson(json) &&
                  closef(roundtrip.muscleBellyLengthScale, 1.18f) &&
                  closef(roundtrip.musclePennationScale, 1.22f) &&
                  closef(roundtrip.muscleSkinInfluence, 0.83f) &&
                  roundtrip.contentHash() == custom.contentHash(),
              "muscle architecture controls serialize, hash and round-trip");
        CharacterAnatomyProfile older = base;
        geojson::Value olderJson = older.toJson();
        if (olderJson.isObject()) {
            auto& members = olderJson.object;
            members.erase(std::remove_if(members.begin(), members.end(),
                [](const auto& entry) {
                    return entry.first == "muscleBellyLengthScale" ||
                           entry.first == "musclePennationScale" ||
                           entry.first == "muscleSkinInfluence";
                }), members.end());
        }
        CharacterAnatomyProfile migrated;
        check(migrated.fromJson(olderJson) &&
                  closef(migrated.muscleBellyLengthScale, 1.0f) &&
                  closef(migrated.musclePennationScale, 1.0f) &&
                  closef(migrated.muscleSkinInfluence, 1.0f),
              "older anatomy profiles receive default muscle architecture controls");
        CharacterAnatomyProfile invalid = base;
        invalid.muscleBellyLengthScale = 4.0f;
        check(!invalid.validate(),
              "out-of-range muscle architecture control is rejected");
        invalid.sanitize();
        check(invalid.validate() && closef(invalid.muscleBellyLengthScale, 1.30f),
              "muscle architecture sanitize clamps controls to valid range");
    }

    // Attachments follow bones through articulated poses.
    {
        SkeletonPose pose;
        pose.localRotations[static_cast<size_t>(CharacterBoneId::LeftShoulder)] =
            glm::angleAxis(glm::radians(-55.0f), glm::vec3(1.0f, 0.0f, 0.0f));
        pose.localRotations[static_cast<size_t>(CharacterBoneId::LeftElbow)] =
            glm::angleAxis(glm::radians(-80.0f), glm::vec3(1.0f, 0.0f, 0.0f));
        pose.localRotations[static_cast<size_t>(CharacterBoneId::LeftHip)] =
            glm::angleAxis(glm::radians(-45.0f), glm::vec3(1.0f, 0.0f, 0.0f));
        pose.localRotations[static_cast<size_t>(CharacterBoneId::LeftKnee)] =
            glm::angleAxis(glm::radians(70.0f), glm::vec3(1.0f, 0.0f, 0.0f));
        pose.localRotations[static_cast<size_t>(CharacterBoneId::LeftAnkle)] =
            glm::angleAxis(glm::radians(22.0f), glm::vec3(1.0f, 0.0f, 0.0f));
        pose.localRotations[static_cast<size_t>(CharacterBoneId::LeftWrist)] =
            glm::angleAxis(glm::radians(-28.0f), glm::vec3(1.0f, 0.0f, 0.0f));
        const SkeletonPose effective =
            CharacterAnatomyBuilder::effectivePose(skeleton, base, pose, 0.0f);
        const auto posedWorld = skeleton.evaluateWorld(effective);
        const auto posedPrims = CharacterAnatomyBuilder::buildAll(
            skeleton, base, pose, nullptr, 0.0f, 0.0f);
        const char* articulated[] = {
            "muscle.biceps_long_head.left", "muscle.triceps_long_head.left",
            "muscle.rectus_femoris.left", "muscle.gastrocnemius_medialis.left",
            "muscle.forearm_flexor_carpi_radialis.left"};
        bool attachmentsFollow = true;
        bool articulatedFinite = true;
        for (const char* id : articulated) {
            const int idx = muscleIndex(id);
            const MuscleDefinition* def = MuscleCatalogue::find(muscles, id);
            const CharacterPrimitive* prim =
                findMusclePrim(posedPrims, idx);
            if (!def || !prim || prim->sweep.size() < 2u) {
                attachmentsFollow = false;
                continue;
            }
            const glm::vec3 originExpected = glm::vec3(
                posedWorld[static_cast<size_t>(def->originBone)] *
                glm::vec4(def->originLocal, 1.0f));
            const glm::vec3 insertionExpected = glm::vec3(
                posedWorld[static_cast<size_t>(def->insertionBone)] *
                glm::vec4(def->insertionLocal, 1.0f));
            const glm::vec3 originActual =
                prim->center + glm::normalize(prim->rotation) *
                prim->sweep.front().position;
            const glm::vec3 insertionActual =
                prim->center + glm::normalize(prim->rotation) *
                prim->sweep.back().position;
            if (glm::length(originActual - originExpected) > 2.0e-4f ||
                glm::length(insertionActual - insertionExpected) > 2.0e-4f)
                attachmentsFollow = false;
            for (const CharacterSweepSample& s : prim->sweep) {
                if (!finiteVec3(s.position) ||
                    !std::isfinite(s.radii.x) || s.radii.x <= 0.0f ||
                    !std::isfinite(s.radii.y) || s.radii.y <= 0.0f ||
                    s.radii.x > 0.12f || s.radii.y > 0.12f)
                    articulatedFinite = false;
            }
        }
        check(attachmentsFollow,
              "articulated upper/lower limb muscles keep exact origin/insertion attachments");
        check(articulatedFinite,
              "articulated muscle geometry remains finite with plausible cross-sections");
    }
}

static std::pair<float, float> lashRootStats(
    const std::vector<const CharacterPrimitive*>& lashes,
    const std::function<glm::vec3(const CharacterPrimitive&,
                                  const CharacterSweepSample&)>& worldPoint);

static void testFacialSkinNailsAndMuscleUpgrade() {
    CharacterSkeleton skeleton;
    CharacterAnatomyProfile base = CharacterAnatomyProfile::defaultHuman();
    const auto buildEye = [&](const std::function<void(CharacterAnatomyProfile&)>& edit,
                              CharacterRegion region = CharacterRegion::LeftEye) {
        CharacterAnatomyProfile p = base;
        edit(p);
        return CharacterAnatomyBuilder::buildRegion(skeleton, p, region);
    };
    const auto eyeOpen = buildEye([](CharacterAnatomyProfile&) {});
    const auto eyeClosed = buildEye(
        [](CharacterAnatomyProfile& p) { p.face.blinkLeft = 1.0f; });
    const auto eyePartial = buildEye(
        [](CharacterAnatomyProfile& p) { p.face.blinkLeft = 0.5f; });
    const auto eyeSquint = buildEye(
        [](CharacterAnatomyProfile& p) { p.face.squint = 1.0f; });
    const auto eyeWide = buildEye([](CharacterAnatomyProfile& p) {
        p.face.eyelidOpenLeft = 1.0f;
        p.face.orbicularisOculi = 0.0f;
        p.face.frontalis = 1.0f;
    });
    const auto eyeRightIndependent = buildEye(
        [](CharacterAnatomyProfile& p) { p.face.blinkLeft = 1.0f; },
        CharacterRegion::RightEye);
    const auto eyeRightOpen = buildEye(
        [](CharacterAnatomyProfile&) {}, CharacterRegion::RightEye);

    glm::vec3 eyeCenter(0.0f);
    float eyeR = 0.0f;
    for (const CharacterPrimitive& p : eyeOpen) {
        if (p.style == CharacterMaterialStyle::EyeSclera) {
            eyeCenter = p.center;
            eyeR = p.radii.x;
        }
    }
    check(eyeR > 0.010f && eyeR < 0.014f,
          "eye globe available for eyelid/microanatomy contracts");
    const auto sweepWorldPoint = [](const CharacterPrimitive& p,
                                    const CharacterSweepSample& s) {
        return p.center + glm::normalize(p.rotation) * s.position;
    };
    const auto marginRolls = [&](const std::vector<CharacterPrimitive>& list) {
        std::vector<const CharacterPrimitive*> rolls;
        for (const CharacterPrimitive& p : list) {
            if (p.layer == AnatomicalLayer::SkinEpidermis &&
                p.style == CharacterMaterialStyle::SkinEpidermis &&
                p.kind == CharacterPrimitiveKind::SweptTube &&
                p.region == CharacterRegion::LeftEye &&
                p.sweep.size() == 19) {
                rolls.push_back(&p);
            }
        }
        return rolls;
    };
    const auto rollsOpen = marginRolls(eyeOpen);
    const auto rollsClosed = marginRolls(eyeClosed);
    check(rollsOpen.size() == 2 && rollsClosed.size() == 2,
          "upper and lower curved eyelid margin rolls generated");
    const auto eyeCenterOf = [](const std::vector<CharacterPrimitive>& list) {
        for (const CharacterPrimitive& p : list) {
            if (p.style == CharacterMaterialStyle::EyeSclera)
                return p.center;
        }
        return glm::vec3(0.0f);
    };
    const glm::vec3 rightEyeCenter = eyeCenterOf(eyeRightOpen);
    const auto curtainsOutsideAperture =
        [&](const std::vector<CharacterPrimitive>& list,
            CharacterRegion region, const glm::vec3& center) {
            int upper = 0;
            int lower = 0;
            bool ok = true;
            for (const CharacterPrimitive& p : list) {
                if (p.kind != CharacterPrimitiveKind::SweptTube ||
                    p.layer != AnatomicalLayer::SkinEpidermis ||
                    p.style != CharacterMaterialStyle::SkinEpidermis ||
                    p.region != region || p.sweep.size() != 17u)
                    continue;
                double sy = 0.0;
                for (const CharacterSweepSample& s : p.sweep)
                    sy += sweepWorldPoint(p, s).y;
                sy /= static_cast<double>(p.sweep.size());
                if (sy > center.y + 0.25 * eyeR) ++upper;
                else if (sy < center.y - 0.15 * eyeR) ++lower;
                else ok = false;
            }
            return ok && upper == 1 && lower == 1;
        };
    check(curtainsOutsideAperture(eyeOpen, CharacterRegion::LeftEye,
                                  eyeCenter) &&
              curtainsOutsideAperture(eyeRightOpen,
                                      CharacterRegion::RightEye,
                                      rightEyeCenter) &&
              rightEyeCenter.x < -0.02f && rightEyeCenter.x > -0.04f,
          "upper/lower orbital skin curtains stay outside the aperture on both eyes");
    auto classifyMargin = [&](const std::vector<const CharacterPrimitive*>& rolls,
                              const CharacterPrimitive*& upper,
                              const CharacterPrimitive*& lower) {
        upper = nullptr;
        lower = nullptr;
        for (const CharacterPrimitive* p : rolls) {
            double sy = 0.0;
            for (const CharacterSweepSample& s : p->sweep)
                sy += sweepWorldPoint(*p, s).y;
            sy /= static_cast<double>(p->sweep.size());
            if (sy > eyeCenter.y) upper = p;
            else lower = p;
        }
    };
    const CharacterPrimitive *openUpper = nullptr, *openLower = nullptr;
    const CharacterPrimitive *closedUpper = nullptr, *closedLower = nullptr;
    classifyMargin(rollsOpen, openUpper, openLower);
    classifyMargin(rollsClosed, closedUpper, closedLower);
    check(openUpper && openLower && closedUpper && closedLower,
          "margin rolls split into upper and lower lids");
    if (openUpper && openLower && closedUpper && closedLower) {
        bool globeContact = true;
        bool continuous = true;
        bool upperThicker = true;
        float maxUpperWidth = 0.0f, maxLowerWidth = 0.0f;
        for (const CharacterPrimitive* p : {openUpper, openLower}) {
            glm::vec3 previous(0.0f);
            bool havePrevious = false;
            for (const CharacterSweepSample& s : p->sweep) {
                const glm::vec3 q = sweepWorldPoint(*p, s);
                const float d = glm::length(q - eyeCenter);
                if (d < eyeR * 0.90f || d > eyeR * 1.55f) globeContact = false;
                if (havePrevious && glm::length(q - previous) > 0.0040f)
                    continuous = false;
                previous = q;
                havePrevious = true;
            }
            float maxW = 0.0f;
            for (const CharacterSweepSample& s : p->sweep)
                maxW = std::max(maxW, s.radii.x);
            if (p == openUpper) maxUpperWidth = maxW;
            else maxLowerWidth = maxW;
        }
        upperThicker = maxUpperWidth > maxLowerWidth * 1.10f;
        check(globeContact,
              "eyelid margins remain in continuous contact with the globe");
        check(continuous, "eyelid margin curves are spatially continuous");
        check(upperThicker,
              "upper margin has a distinct thicker profile than lower");
        auto centerSeparation = [&](const CharacterPrimitive* u,
                                    const CharacterPrimitive* l) {
            const glm::vec3 qu = sweepWorldPoint(
                *u, u->sweep[u->sweep.size() / 2]);
            const glm::vec3 ql = sweepWorldPoint(
                *l, l->sweep[l->sweep.size() / 2]);
            return qu.y - ql.y;
        };
        const float openSep = centerSeparation(openUpper, openLower);
        const float closedSep = centerSeparation(closedUpper, closedLower);
        check(openSep > 0.010f, "open eyelids leave a clear sclera aperture");
        check(closedSep < 0.0015f,
              "closed eyelids converge naturally over the globe");
        const auto rollsPartial = marginRolls(eyePartial);
        const CharacterPrimitive *partialUpper = nullptr, *partialLower = nullptr;
        classifyMargin(rollsPartial, partialUpper, partialLower);
        const float partialSep = partialUpper && partialLower
            ? centerSeparation(partialUpper, partialLower) : openSep;
        check(partialSep < openSep - 0.001f &&
                  partialSep > closedSep + 0.001f,
              "partial blink produces intermediate lid convergence");
        const auto rollsSquint = marginRolls(eyeSquint);
        const CharacterPrimitive *squintUpper = nullptr, *squintLower = nullptr;
        classifyMargin(rollsSquint, squintUpper, squintLower);
        const float squintSep = squintUpper && squintLower
            ? centerSeparation(squintUpper, squintLower) : openSep;
        check(squintSep < openSep, "squint narrows the palpebral aperture");
        (void)eyeWide;
        check(primitivesEqual(eyeRightIndependent, eyeRightOpen),
              "left blink leaves the right eye geometry unchanged");
        check(!primitivesEqual(eyeOpen, eyeClosed) &&
                  !primitivesEqual(eyeOpen, eyeSquint),
              "blink and squint deform eyelid geometry");
        int eyeSkinSweeps = 0;
        int eyeMucosaSweeps = 0;
        for (const CharacterPrimitive& p : eyeOpen) {
            if (p.kind == CharacterPrimitiveKind::SweptTube &&
                p.layer == AnatomicalLayer::SkinEpidermis &&
                p.region == CharacterRegion::LeftEye) {
                if (p.style == CharacterMaterialStyle::SkinEpidermis)
                    ++eyeSkinSweeps;
                if (p.style == CharacterMaterialStyle::Mucosa)
                    ++eyeMucosaSweeps;
            }
        }
        check(eyeSkinSweeps >= 9,
              "eyelid crease/fold/orbital/tear-trough/canthus sweeps follow the lids");
        check(eyeMucosaSweeps >= 4,
              "upper/lower waterlines, tear meniscus and caruncle mucosa present");
        const auto rollsWide = marginRolls(eyeWide);
        const CharacterPrimitive *wideUpper = nullptr, *wideLower = nullptr;
        classifyMargin(rollsWide, wideUpper, wideLower);
        const float wideSep = wideUpper && wideLower
            ? centerSeparation(wideUpper, wideLower) : openSep;
        check(wideSep > openSep + 0.0002f,
              "frontalis retraction widens the palpebral aperture");
        // Canthal commissure sweeps connect upper/lower margins and taper.
        int canthusSweeps = 0;
        bool canthusOk = true;
        float minCanthusX = 1.0e9f, maxCanthusX = -1.0e9f;
        for (const CharacterPrimitive& p : eyeOpen) {
            if (p.kind != CharacterPrimitiveKind::SweptTube ||
                p.layer != AnatomicalLayer::SkinEpidermis ||
                p.style != CharacterMaterialStyle::SkinEpidermis ||
                p.region != CharacterRegion::LeftEye ||
                p.sweep.size() != 7u)
                continue;
            ++canthusSweeps;
            const float endR = std::max(p.sweep.front().radii.x,
                                        p.sweep.back().radii.x);
            const float midR = p.sweep[p.sweep.size() / 2].radii.x;
            if (!(midR > endR * 1.15f)) canthusOk = false;
            for (const CharacterSweepSample& s : p.sweep) {
                const glm::vec3 q = sweepWorldPoint(p, s);
                minCanthusX = std::min(minCanthusX, q.x);
                maxCanthusX = std::max(maxCanthusX, q.x);
            }
        }
        check(canthusSweeps == 2 && canthusOk &&
                  minCanthusX < eyeCenter.x - eyeR * 0.75f &&
                  maxCanthusX > eyeCenter.x + eyeR * 0.75f,
              "medial/lateral canthi are tapered conformal commissure sweeps");
        bool tearContinuous = true;
        for (const CharacterPrimitive& p : eyeOpen) {
            if (p.kind != CharacterPrimitiveKind::SweptTube ||
                p.layer != AnatomicalLayer::SkinEpidermis ||
                p.style != CharacterMaterialStyle::Mucosa ||
                p.region != CharacterRegion::LeftEye)
                continue;
            for (size_t k = 1; k < p.sweep.size(); ++k) {
                if (glm::length(sweepWorldPoint(p, p.sweep[k]) -
                                sweepWorldPoint(p, p.sweep[k - 1])) > 0.0035f)
                    tearContinuous = false;
            }
        }
        check(tearContinuous,
              "tearline/waterline mucosa sweeps follow continuous curved margins");
        const auto eyeFoldLow = buildEye([](CharacterAnatomyProfile& p) {
            p.face.eyelidFoldProminence = 0.0f;
        });
        const auto eyeFoldHigh = buildEye([](CharacterAnatomyProfile& p) {
            p.face.eyelidFoldProminence = 1.0f;
        });
        auto eyeContourRadius = [&](const std::vector<CharacterPrimitive>& list) {
            float best = 0.0f;
            for (const CharacterPrimitive& p : list) {
                if (p.kind == CharacterPrimitiveKind::SweptTube &&
                    p.layer == AnatomicalLayer::SkinEpidermis &&
                    p.style == CharacterMaterialStyle::SkinEpidermis &&
                    p.region == CharacterRegion::LeftEye &&
                    p.sweep.size() == 13u) {
                    for (const CharacterSweepSample& s : p.sweep)
                        best = std::max(best, s.radii.y);
                }
            }
            return best;
        };
        check(!primitivesEqual(eyeFoldLow, eyeFoldHigh) &&
                  eyeContourRadius(eyeFoldHigh) >
                      eyeContourRadius(eyeFoldLow) * 1.15f,
              "eyelid fold prominence drives real crease/fold geometry");
        const auto eyeMarginLow = buildEye([](CharacterAnatomyProfile& p) {
            p.face.eyelidMarginDefinition = 0.0f;
        });
        const auto eyeMarginHigh = buildEye([](CharacterAnatomyProfile& p) {
            p.face.eyelidMarginDefinition = 1.0f;
        });
        auto maxMarginRadius = [&](const std::vector<CharacterPrimitive>& list) {
            float best = 0.0f;
            for (const CharacterPrimitive* p : marginRolls(list)) {
                for (const CharacterSweepSample& s : p->sweep)
                    best = std::max(best, s.radii.x);
            }
            return best;
        };
        check(!primitivesEqual(eyeMarginLow, eyeMarginHigh) &&
                  maxMarginRadius(eyeMarginHigh) >
                      maxMarginRadius(eyeMarginLow) * 1.25f,
              "eyelid margin definition controls margin roll thickness");
        const auto eyeTearLow = buildEye([](CharacterAnatomyProfile& p) {
            p.face.tearlineAppearance = 0.0f;
        });
        const auto eyeTearHigh = buildEye([](CharacterAnatomyProfile& p) {
            p.face.tearlineAppearance = 1.0f;
        });
        auto maxMucosaRadius = [&](const std::vector<CharacterPrimitive>& list) {
            float best = 0.0f;
            for (const CharacterPrimitive& p : list) {
                if (p.kind == CharacterPrimitiveKind::SweptTube &&
                    p.layer == AnatomicalLayer::SkinEpidermis &&
                    p.style == CharacterMaterialStyle::Mucosa &&
                    p.region == CharacterRegion::LeftEye) {
                    for (const CharacterSweepSample& s : p.sweep)
                        best = std::max(best, s.radii.x);
                }
            }
            return best;
        };
        check(!primitivesEqual(eyeTearLow, eyeTearHigh) &&
                  maxMucosaRadius(eyeTearHigh) >
                      maxMucosaRadius(eyeTearLow) * 1.8f,
              "tearline appearance controls waterline/meniscus/caruncle geometry");
        const auto eyeSmall = buildEye([](CharacterAnatomyProfile& p) {
            p.face.eyeSize = 0.75f;
        });
        const auto eyeLarge = buildEye([](CharacterAnatomyProfile& p) {
            p.face.eyeSize = 1.25f;
        });
        const auto globeOf = [](const std::vector<CharacterPrimitive>& list) {
            std::pair<glm::vec3, float> out{
                glm::vec3(0.0f), 0.0f};
            for (const CharacterPrimitive& p : list)
                if (p.style == CharacterMaterialStyle::EyeSclera) {
                    out.first = p.center;
                    out.second = p.radii.x;
                    break;
                }
            return out;
        };
        const auto smallGlobe = globeOf(eyeSmall);
        const auto largeGlobe = globeOf(eyeLarge);
        const float smallMarginSen = [&]() {
            float span = 0.0f;
            for (const CharacterPrimitive* p : marginRolls(eyeSmall)) {
                float mn = 1.0e9f, mx = -1.0e9f;
                for (const CharacterSweepSample& s : p->sweep) {
                    const float x = sweepWorldPoint(*p, s).x;
                    mn = std::min(mn, x);
                    mx = std::max(mx, x);
                }
                span = std::max(span, mx - mn);
            }
            return span;
        }();
        const float largeMarginSen = [&]() {
            float span = 0.0f;
            for (const CharacterPrimitive* p : marginRolls(eyeLarge)) {
                float mn = 1.0e9f, mx = -1.0e9f;
                for (const CharacterSweepSample& s : p->sweep) {
                    const float x = sweepWorldPoint(*p, s).x;
                    mn = std::min(mn, x);
                    mx = std::max(mx, x);
                }
                span = std::max(span, mx - mn);
            }
            return span;
        }();
        check(largeGlobe.second > smallGlobe.second * 1.4f &&
                  largeMarginSen > smallMarginSen * 1.35f,
              "eyelid margins/tearline scale with eye size");
        const auto eyeSpaced = buildEye([](CharacterAnatomyProfile& p) {
            p.face.eyeSpacing = 1.3f;
        });
        const auto eyeDeep = buildEye([](CharacterAnatomyProfile& p) {
            p.face.eyeSocketDepth = 1.0f;
        });
        check(globeOf(eyeSpaced).first.x > eyeCenter.x + 0.004f &&
                  globeOf(eyeDeep).first.z < eyeCenter.z - 0.001f,
              "eye spacing and socket depth reposition globe and lid assembly");
        (void)eyeWide;
    }

    // Procedural eyelash generation, deterministic controls and blink rig.
    const auto lashList = [&](const std::vector<CharacterPrimitive>& list) {
        std::vector<const CharacterPrimitive*> out;
        for (const CharacterPrimitive& p : list) {
            if (p.layer == AnatomicalLayer::HairClothing &&
                p.style == CharacterMaterialStyle::Eyelash &&
                p.region == CharacterRegion::LeftEye)
                out.push_back(&p);
        }
        return out;
    };
    const auto lashesOpen = lashList(eyeOpen);
    const auto lashesClosed = lashList(eyeClosed);
    const int expectedUpper = static_cast<int>(
        std::lround(base.face.upperEyelashDensity * 76.0f));
    const int expectedLower = static_cast<int>(
        std::lround(base.face.lowerEyelashDensity * 34.0f));
    check(static_cast<int>(lashesOpen.size()) == expectedUpper + expectedLower &&
              lashesOpen.size() >= 30,
          "procedural eyelash count follows upper/lower density controls");
    check(lashesClosed.size() == lashesOpen.size(),
          "eyelash count stays stable through blink");
    int upperLashes = 0, lowerLashes = 0;
    bool lashShapeOk = true;
    bool lashClearanceOk = true;
    bool lashRootsAttached = true;
    bool lashTaperOk = true;
    bool lashCurvedOk = true;
    float upperLengthSum = 0.0f, lowerLengthSum = 0.0f;
    float minLashLength = 1.0e9f, maxLashLength = 0.0f;
    float maxRootRadius = 0.0f;
    std::vector<glm::vec3> upperRoots;
    for (const CharacterPrimitive* p : lashesOpen) {
        if (p->kind != CharacterPrimitiveKind::SweptTube ||
            p->sweep.size() < 5u) {
            lashShapeOk = false;
            continue;
        }
        const glm::vec3 root = sweepWorldPoint(*p, p->sweep[0]);
        const glm::vec3 mid = sweepWorldPoint(*p, p->sweep[2]);
        const glm::vec3 tip = sweepWorldPoint(*p, p->sweep.back());
        const float length = glm::length(tip - root);
        const bool upper = tip.y > root.y;
        if (upper) {
            ++upperLashes;
            upperLengthSum += length;
            upperRoots.push_back(root);
        } else {
            ++lowerLashes;
            lowerLengthSum += length;
        }
        minLashLength = std::min(minLashLength, length);
        maxLashLength = std::max(maxLashLength, length);
        maxRootRadius = std::max(maxRootRadius, p->sweep[0].radii.x);
        for (size_t k = 1; k < p->sweep.size(); ++k) {
            if (p->sweep[k - 1].radii.x <= p->sweep[k].radii.x)
                lashTaperOk = false;
        }
        if (lashesOpen.size() > 3 &&
            p->sweep.back().radii.x / p->sweep[0].radii.x > 0.35f)
            lashTaperOk = false;
        // Curved centreline: intermediate station departs from the straight
        // root-tip chord.
        const glm::vec3 chordDir = glm::normalize(tip - root);
        const glm::vec3 rel = mid - root;
        const float chordOffset = glm::length(rel - chordDir *
                                                    glm::dot(rel, chordDir));
        if (chordOffset < length * 0.015f) lashCurvedOk = false;
        for (const CharacterSweepSample& s : p->sweep) {
            const float clear =
                glm::length(sweepWorldPoint(*p, s) - eyeCenter) - eyeR;
            if (clear < -0.00015f) lashClearanceOk = false;
        }
        const float rootDist = glm::length(root - eyeCenter);
        if (rootDist < eyeR * 0.94f || rootDist > eyeR * 1.45f ||
            root.z < eyeCenter.z - eyeR * 0.10f ||
            std::abs(root.x - eyeCenter.x) > eyeR * 1.10f)
            lashRootsAttached = false;
        if (glm::length(mid - root) < 0.0003f ||
            glm::length(tip - mid) < 0.0003f)
            lashShapeOk = false;
    }
    float minRootSpacing = 1.0e9f;
    for (size_t i = 0; i < upperRoots.size(); ++i)
        for (size_t j = i + 1; j < upperRoots.size(); ++j)
            minRootSpacing = std::min(minRootSpacing,
                glm::length(upperRoots[i] - upperRoots[j]));
    check(upperLashes == expectedUpper && lowerLashes == expectedLower,
          "lashes split into distinct upper and lower sets");
    check(lashShapeOk,
          "each eyelash is a five-station curved tapered swept fibre");
    check(lashCurvedOk, "eyelash centrelines curve away from root-tip chord");
    check(lashTaperOk, "eyelash fibres taper from root to tip");
    check(lashRootsAttached,
          "eyelash roots sit on the eyelid margin surface");
    check(lashClearanceOk,
          "eyelash trajectories clear the globe without penetration");
    check(maxRootRadius > 0.00002f && maxRootRadius < 0.000095f,
          "eyelash roots use fine natural fibre radii rather than thick rods");
    check(minRootSpacing > 0.00018f,
          "eyelash distribution keeps adjacent roots from colliding");
    if (upperLashes > 0 && lowerLashes > 0) {
        check(upperLengthSum / static_cast<float>(upperLashes) >
                  (lowerLengthSum / static_cast<float>(lowerLashes)) * 1.35f,
              "upper eyelashes are longer and more prominent than lower");
    }
    check(maxLashLength > minLashLength * 1.4f,
          "eyelashes have controlled individual length variation");

    // Density, length, thickness, curvature and variation controls.
    const auto eyeNoLash = buildEye([](CharacterAnatomyProfile& p) {
        p.face.upperEyelashDensity = 0.0f;
        p.face.lowerEyelashDensity = 0.0f;
    });
    const auto eyeMaxLash = buildEye([](CharacterAnatomyProfile& p) {
        p.face.upperEyelashDensity = 1.0f;
        p.face.lowerEyelashDensity = 1.0f;
    });
    check(lashList(eyeNoLash).empty() &&
              static_cast<int>(lashList(eyeMaxLash).size()) == 110,
          "eyelash density controls span zero to full deterministic count");
    const auto eyeLowDetail = buildEye([](CharacterAnatomyProfile& p) {
        p.anatomyDetail = 0.40f;
    });
    check(lashList(eyeLowDetail).size() < lashesOpen.size() &&
              !lashList(eyeLowDetail).empty(),
          "anatomy detail control reduces lash count without popping");
    auto averageLashLength = [&](const std::vector<CharacterPrimitive>& list) {
        float sum = 0.0f;
        int count = 0;
        for (const CharacterPrimitive* p : lashList(list)) {
            if (p->sweep.size() < 3) continue;
            sum += glm::length(sweepWorldPoint(*p, p->sweep.back()) -
                               sweepWorldPoint(*p, p->sweep[0]));
            ++count;
        }
        return count > 0 ? sum / static_cast<float>(count) : 0.0f;
    };
    const auto eyeShort = buildEye([](CharacterAnatomyProfile& p) {
        p.face.eyelashLength = 0.1f;
    });
    const auto eyeLong = buildEye([](CharacterAnatomyProfile& p) {
        p.face.eyelashLength = 0.95f;
    });
    check(averageLashLength(eyeLong) > averageLashLength(eyeShort) * 1.6f,
          "eyelash length control changes actual lash geometry");
    const auto eyeThin = buildEye([](CharacterAnatomyProfile& p) {
        p.face.eyelashThickness = 0.0f;
    });
    const auto eyeThick = buildEye([](CharacterAnatomyProfile& p) {
        p.face.eyelashThickness = 1.0f;
    });
    const auto thinLashes = lashList(eyeThin);
    const auto thickLashes = lashList(eyeThick);
    check(thinLashes.size() == thickLashes.size() && !thinLashes.empty() &&
              thickLashes[0]->sweep[0].radii.x >
                  thinLashes[0]->sweep[0].radii.x * 1.4f,
          "eyelash thickness control changes root thickness");
    const auto eyeCurved = buildEye([](CharacterAnatomyProfile& p) {
        p.face.eyelashCurvature = 0.05f;
    });
    const auto eyeCurled = buildEye([](CharacterAnatomyProfile& p) {
        p.face.eyelashCurvature = 0.95f;
    });
    check(!primitivesEqual(eyeCurved, eyeCurled),
          "eyelash curvature control changes trajectories");
    check(!primitivesEqual(eyeOpen, eyeThick),
          "eyelash geometry updates deterministically from controls");

    // Blink deformation of lashes: roots converge with the lid margins and
    // remain clear of the globe.
    const auto lashesOpenStats = lashRootStats(lashesOpen, sweepWorldPoint);
    const auto lashesClosedStats = lashRootStats(lashesClosed, sweepWorldPoint);
    check(lashesClosedStats.first < lashesOpenStats.first - 0.002f ||
              lashesClosedStats.second > lashesOpenStats.second + 0.002f,
          "eyelash roots follow upper/lower margin blink convergence");
    bool closedLashClearance = true;
    for (const CharacterPrimitive* p : lashesClosed) {
        for (const CharacterSweepSample& s : p->sweep) {
            if (glm::length(sweepWorldPoint(*p, s) - eyeCenter) <
                eyeR * 0.96f)
                closedLashClearance = false;
        }
    }
    check(closedLashClearance,
          "closed eyelids keep lash fibres clear of the eye globe");
    auto rootYByLid = [&](const std::vector<CharacterPrimitive>& list) {
        float upperSum = 0.0f, lowerSum = 0.0f;
        int upperCount = 0, lowerCount = 0;
        for (const CharacterPrimitive* p : lashList(list)) {
            if (p->sweep.empty()) continue;
            const glm::vec3 root = sweepWorldPoint(*p, p->sweep.front());
            if (root.y > eyeCenter.y) {
                upperSum += root.y;
                ++upperCount;
            } else {
                lowerSum += root.y;
                ++lowerCount;
            }
        }
        return std::array<float, 2>{
            upperCount > 0 ? upperSum / static_cast<float>(upperCount) : 0.0f,
            lowerCount > 0 ? lowerSum / static_cast<float>(lowerCount) : 0.0f};
    };
    const auto openLidRoots = rootYByLid(eyeOpen);
    const auto closedLidRoots = rootYByLid(eyeClosed);
    const auto partialLidRoots = rootYByLid(eyePartial);
    const auto squintLidRoots = rootYByLid(eyeSquint);
    const auto wideLidRoots = rootYByLid(eyeWide);
    check(partialLidRoots[0] < openLidRoots[0] - 0.0004f &&
              partialLidRoots[0] > closedLidRoots[0] + 0.0004f &&
              partialLidRoots[1] > openLidRoots[1] + 0.0004f &&
              partialLidRoots[1] < closedLidRoots[1] - 0.0004f,
          "partial blink moves upper/lower lash roots to intermediate lid positions");
    check(squintLidRoots[0] < openLidRoots[0] - 0.0002f &&
              wideLidRoots[0] > openLidRoots[0] + 0.00003f,
          "squint and wide-open states deform lash root attachment consistently");
    const auto rightLashes = [&](const std::vector<CharacterPrimitive>& list) {
        std::vector<const CharacterPrimitive*> out;
        for (const CharacterPrimitive& p : list)
            if (p.layer == AnatomicalLayer::HairClothing &&
                p.style == CharacterMaterialStyle::Eyelash &&
                p.region == CharacterRegion::RightEye)
                out.push_back(&p);
        return out;
    };
    const auto rightOpenLashes = rightLashes(eyeRightOpen);
    float leftAvgLength = 0.0f, rightAvgLength = 0.0f;
    for (const CharacterPrimitive* p : lashesOpen)
        leftAvgLength += glm::length(sweepWorldPoint(*p, p->sweep.back()) -
                                     sweepWorldPoint(*p, p->sweep.front()));
    for (const CharacterPrimitive* p : rightOpenLashes)
        rightAvgLength += glm::length(sweepWorldPoint(*p, p->sweep.back()) -
                                      sweepWorldPoint(*p, p->sweep.front()));
    leftAvgLength /= std::max(1u, static_cast<uint32_t>(lashesOpen.size()));
    rightAvgLength /=
        std::max(1u, static_cast<uint32_t>(rightOpenLashes.size()));
    check(rightOpenLashes.size() == lashesOpen.size() &&
              rightAvgLength > leftAvgLength * 0.82f &&
              rightAvgLength < leftAvgLength * 1.18f,
          "left/right eyes generate balanced deterministic lash sets");
    check(!rightOpenLashes.empty() &&
              rightOpenLashes[0]->sweep.size() >= 5u &&
              rightOpenLashes[0]->style == CharacterMaterialStyle::Eyelash,
          "right eye generates independent deterministic lash fibres");

    // Nails: 20 CurvedPlate nails with beds/folds/cuticles/hyponychium.
    const auto all = CharacterAnatomyBuilder::buildAll(skeleton, base);
    int nailPlates = 0, cuticles = 0, dermisBeds = 0, hyponychia = 0;
    int foldSweeps = 0;
    bool plateShapeOk = true;
    bool nailCurvatureOk = true;
    bool nailMaterialOk = true;
    std::array<const CharacterPrimitive*, 20> plateBySlot{};
    std::array<bool, 20> slotSeen{};
    for (const CharacterPrimitive& p : all) {
        if (p.layer == AnatomicalLayer::Nails) {
            if (p.style != CharacterMaterialStyle::Nail) nailMaterialOk = false;
            ++nailPlates;
            if (p.kind != CharacterPrimitiveKind::CurvedPlate ||
                p.radii.x < 0.0008f || p.radii.y < 0.001f ||
                p.radii.z < 0.00008f ||
                p.curvature.x < 0.04f || p.curvature.y < 0.008f ||
                p.profilePower < 2.0f || p.profilePower > 4.0f ||
                p.sweepCapScale < 0.45f || p.sweepCapScale > 1.10f ||
                p.surfaceSubId >= 20u ||
                p.surfaceGroup != CharacterSurfaceGroupId::kNailBase) {
                plateShapeOk = false;
            } else {
                plateBySlot[p.surfaceSubId] = &p;
                if (slotSeen[p.surfaceSubId]) plateShapeOk = false;
                slotSeen[p.surfaceSubId] = true;
            }
        }
        if (p.layer == AnatomicalLayer::SkinEpidermis &&
            p.style == CharacterMaterialStyle::Nail &&
            p.surfaceSubId < 20u)
            ++cuticles;
        if (p.layer == AnatomicalLayer::SkinDermis &&
            p.kind == CharacterPrimitiveKind::CurvedPlate &&
            (characterRegionIsHandDigit(p.region) ||
             characterRegionIsFootToes(p.region)))
            ++dermisBeds;
        if (p.layer == AnatomicalLayer::SkinDermis &&
            p.kind == CharacterPrimitiveKind::SweptTube &&
            (characterRegionIsHandDigit(p.region) ||
             characterRegionIsFootToes(p.region)))
            ++hyponychia;
        if (p.layer == AnatomicalLayer::SkinEpidermis &&
            p.style == CharacterMaterialStyle::SkinEpidermis &&
            p.kind == CharacterPrimitiveKind::SweptTube &&
            p.sweep.size() == 11u &&
            (characterRegionIsHandDigit(p.region) ||
             characterRegionIsFootToes(p.region)))
            ++foldSweeps;
    }
    check(nailPlates == 20 && plateShapeOk && nailMaterialOk,
          "20 individual CurvedPlate nails carry Nail style and curved parameters");
    check(cuticles == 20 && dermisBeds == 20 && hyponychia == 20 &&
              foldSweeps == 20,
          "nail beds, continuous folds, cuticles and hyponychia exist per digit");
    bool slotCoverage = true;
    for (size_t i = 0; i < 20; ++i)
        if (!slotSeen[i]) slotCoverage = false;
    check(slotCoverage, "all 20 nail frame slots are populated by plates");

    // Geometric curvature and thickness sampled from the actual CPU SDF.
    const auto topSurfaceZ = [](const CharacterPrimitive& p, float lx,
                                float ly) {
        const glm::quat rot = glm::normalize(p.rotation);
        const auto eval = [&](float lz) {
            return CharacterGeometryTemplate::evaluatePrimitive(
                p, p.center + rot * glm::vec3(lx, ly, lz));
        };
        const int steps = 240;
        float prevZ = 0.004f;
        float prev = eval(prevZ);
        for (int i = 1; i <= steps; ++i) {
            const float z = 0.004f - 0.008f * static_cast<float>(i) /
                                           static_cast<float>(steps);
            const float v = eval(z);
            if (prev > 0.0f && v <= 0.0f) {
                float lo = z, hi = prevZ;
                for (int b = 0; b < 22; ++b) {
                    const float mid = 0.5f * (lo + hi);
                    if (eval(mid) <= 0.0f) lo = mid;
                    else hi = mid;
                }
                return 0.5f * (lo + hi);
            }
            prev = v;
            prevZ = z;
        }
        return -10.0f;
    };
    if (plateBySlot[0]) {
        const CharacterPrimitive& plate = *plateBySlot[0];
        const float W = plate.radii.x;
        const float L = plate.radii.y;
        const float zCenter = topSurfaceZ(plate, 0.0f, 0.0f);
        const float zSide = topSurfaceZ(plate, W * 0.65f, 0.0f);
        const float zProx = topSurfaceZ(plate, 0.0f, -L * 0.60f);
        const float zDist = topSurfaceZ(plate, 0.0f, L * 0.60f);
        const float zBottom = topSurfaceZ(plate, 0.0f, 0.0f);
        (void)zBottom;
        if (!(zCenter > zSide + 0.00008f) ||
            !(zCenter > zProx + 0.00003f) ||
            !(zCenter > zDist + 0.00003f) ||
            zCenter < -0.002f)
            nailCurvatureOk = false;
        // Compare local centre top against mirror bottom via signed probe.
        const glm::quat rot = glm::normalize(plate.rotation);
        const float dTop = CharacterGeometryTemplate::evaluatePrimitive(
            plate, plate.center + rot * glm::vec3(0.0f, 0.0f, plate.radii.z));
        const float dBottom = CharacterGeometryTemplate::evaluatePrimitive(
            plate, plate.center -
                       rot * glm::vec3(0.0f, 0.0f, plate.radii.z));
        if (!(dTop < 0.0f && dBottom <= 0.0f &&
              std::abs(dTop - dBottom) < 0.0005f))
            nailCurvatureOk = false;
    }
    check(nailCurvatureOk &&
              topSurfaceZ(*plateBySlot[0], 0.0f, 0.0f) >
                  topSurfaceZ(*plateBySlot[0], plateBySlot[0]->radii.x * 0.65f,
                              0.0f),
          "nail plates show real transverse/longitudinal convex SDF curvature");

    // Individual digit proportions, fingernail/toenail differences and
    // left/right bilateral consistency.
    bool digitProportionsOk = true;
    if (plateBySlot[0] && plateBySlot[1] && plateBySlot[4] &&
        plateBySlot[5] && plateBySlot[6]) {
        const CharacterPrimitive& thumb = *plateBySlot[0];
        const CharacterPrimitive& index = *plateBySlot[1];
        const CharacterPrimitive& little = *plateBySlot[4];
        const CharacterPrimitive& bigToe = *plateBySlot[5];
        const CharacterPrimitive& toe2 = *plateBySlot[6];
        const float indexAspect = index.radii.x / index.radii.y;
        const float bigToeAspect = bigToe.radii.x / bigToe.radii.y;
        digitProportionsOk =
            thumb.radii.x > index.radii.x * 1.04f &&
            thumb.curvature.x != index.curvature.x &&
            little.radii.x < index.radii.x * 0.90f &&
            little.radii.z < index.radii.z * 1.05f &&
            bigToe.radii.x > toe2.radii.x * 1.35f &&
            bigToe.radii.z > toe2.radii.z * 1.20f &&
            bigToe.curvature.x > toe2.curvature.x * 1.10f &&
            bigToe.curvature.y > toe2.curvature.y * 1.15f &&
            bigToeAspect > indexAspect * 1.20f &&
            bigToe.profilePower != index.profilePower;
    }
    check(digitProportionsOk,
          "thumb/little/big-toe nails have independent proportions and curvature");
    bool bilateralOk = true;
    for (uint32_t i = 0; i < 10u; ++i) {
        const CharacterPrimitive* a = plateBySlot[i];
        const CharacterPrimitive* b = plateBySlot[i + 10u];
        if (!a || !b ||
            glm::length(a->radii - b->radii) > 1.0e-6f ||
            glm::length(a->curvature - b->curvature) > 1.0e-6f ||
            std::abs(a->profilePower - b->profilePower) > 1.0e-5f)
            bilateralOk = false;
    }
    check(bilateralOk, "left/right nail geometry proportions are consistent");

    // Bed, cuticle, fold and hyponychium relationships per digit.
    bool attachmentStructureOk = true;
    for (const CharacterPrimitive* plate : plateBySlot) {
        if (!plate) { attachmentStructureOk = false; continue; }
        const glm::quat rot = glm::normalize(plate->rotation);
        const glm::vec3 dorsal = rot * glm::vec3(0.0f, 0.0f, 1.0f);
        const glm::vec3 along = rot * glm::vec3(0.0f, 1.0f, 0.0f);
        const CharacterPrimitive* bed = nullptr;
        const CharacterPrimitive* cuticle = nullptr;
        const CharacterPrimitive* fold = nullptr;
        const CharacterPrimitive* hypo = nullptr;
        for (const CharacterPrimitive& p : all) {
            if (p.region != plate->region || p.bone != plate->bone) continue;
            if (p.layer == AnatomicalLayer::SkinDermis &&
                p.kind == CharacterPrimitiveKind::CurvedPlate)
                bed = &p;
            if (p.layer == AnatomicalLayer::SkinEpidermis &&
                p.style == CharacterMaterialStyle::Nail)
                cuticle = &p;
            if (p.layer == AnatomicalLayer::SkinEpidermis &&
                p.style == CharacterMaterialStyle::SkinEpidermis &&
                p.kind == CharacterPrimitiveKind::SweptTube &&
                p.sweep.size() == 11u)
                fold = &p;
            if (p.layer == AnatomicalLayer::SkinDermis &&
                p.kind == CharacterPrimitiveKind::SweptTube &&
                p.sweep.size() == 5u)
                hypo = &p;
        }
        if (!bed || !cuticle || !fold || !hypo) {
            attachmentStructureOk = false;
            continue;
        }
        if (!(glm::dot(bed->center - plate->center, dorsal) < -0.0001f) ||
            !(bed->radii.y < plate->radii.y) ||
            !(glm::dot(cuticle->center - plate->center, along) < 0.0f) ||
            !(std::abs(glm::dot(cuticle->center - plate->center, dorsal)) <
              plate->radii.z * 2.5f) ||
            fold->sweep.size() != 11u ||
            hypo->sweep.size() != 5u)
            attachmentStructureOk = false;
        for (size_t k = 1; k < fold->sweep.size(); ++k) {
            if (glm::length(fold->sweep[k].position -
                            fold->sweep[k - 1].position) > 0.006f)
                attachmentStructureOk = false;
        }
    }
    check(attachmentStructureOk,
          "bed sits beneath plate, cuticle covers root, folds continuous, hyponychium seals free edge");

    // Geometry-driving nail controls: curvature, thickness, free edge, width.
    const auto buildNailEdit = [&](const std::function<void(CharacterAnatomyProfile&)>& edit) {
        CharacterAnatomyProfile p = base;
        edit(p);
        return CharacterAnatomyBuilder::buildAll(skeleton, p);
    };
    const auto findPlate = [](const std::vector<CharacterPrimitive>& list,
                              uint32_t slot) -> const CharacterPrimitive* {
        for (const CharacterPrimitive& p : list)
            if (p.layer == AnatomicalLayer::Nails &&
                p.surfaceSubId == slot)
                return &p;
        return nullptr;
    };
    const auto nailCurveLow = buildNailEdit([](CharacterAnatomyProfile& p) {
        p.leftHand.nailTransverseCurvature = 0.0f;
        p.leftHand.nailLongitudinalCurvature = 0.0f;
    });
    const auto nailCurveHigh = buildNailEdit([](CharacterAnatomyProfile& p) {
        p.leftHand.nailTransverseCurvature = 1.0f;
        p.leftHand.nailLongitudinalCurvature = 1.0f;
    });
    const CharacterPrimitive* lowPlate = findPlate(nailCurveLow, 1u);
    const CharacterPrimitive* highPlate = findPlate(nailCurveHigh, 1u);
    check(lowPlate && highPlate &&
              highPlate->curvature.x > lowPlate->curvature.x * 1.7f &&
              highPlate->curvature.y > lowPlate->curvature.y * 1.6f,
          "transverse/longitudinal curvature controls drive nail SDF curvature");
    const auto nailThickLong = buildNailEdit([](CharacterAnatomyProfile& p) {
        p.leftHand.nailThickness = 1.0f;
        p.leftHand.nailFreeEdge = 1.0f;
        p.leftHand.nailWidth = 1.0f;
        p.leftHand.nailLength = 1.0f;
    });
    const auto nailThinShort = buildNailEdit([](CharacterAnatomyProfile& p) {
        p.leftHand.nailThickness = 0.0f;
        p.leftHand.nailFreeEdge = 0.0f;
        p.leftHand.nailWidth = 0.0f;
        p.leftHand.nailLength = 0.0f;
    });
    const CharacterPrimitive* thickPlate = findPlate(nailThickLong, 1u);
    const CharacterPrimitive* thinPlate = findPlate(nailThinShort, 1u);
    check(thickPlate && thinPlate &&
              thickPlate->radii.z > thinPlate->radii.z * 1.35f &&
              thickPlate->radii.y > thinPlate->radii.y &&
              thickPlate->radii.x > thinPlate->radii.x * 1.25f,
          "nail thickness/free-edge/length/width controls change actual plate geometry");

    // CurvedPlate conservative metric/Lipschitz and CPU/GPU packed parity.
    {
        std::vector<CharacterPrimitive> nailOnly;
        for (const CharacterPrimitive& p : all)
            if (p.layer == AnatomicalLayer::Nails) nailOnly.push_back(p);
        CharacterSdfModel nailModel;
        nailModel.build(nailOnly, 1.0f);
        std::vector<glm::vec4> nailWords;
        CharacterSdfPackedField nailField;
        nailModel.packGpuWords(nailWords, nailField);
        bool nailPackedParity = nailField.valid &&
            nailField.primitiveCount == 20u &&
            nailField.sweepCount == 0u;
        for (uint32_t slot : {0u, 4u, 5u, 9u, 10u, 14u, 15u, 19u}) {
            const CharacterPrimitive* plate = plateBySlot[slot];
            if (!plate) { nailPackedParity = false; continue; }
            const glm::quat rot = glm::normalize(plate->rotation);
            const glm::vec3 samples[] = {
                plate->center,
                plate->center + rot * glm::vec3(plate->radii.x * 0.5f, 0.0f,
                                                plate->radii.z),
                plate->center + rot * glm::vec3(0.0f, plate->radii.y * 0.7f,
                                                plate->radii.z),
                plate->center + rot * glm::vec3(0.0f, -plate->radii.y,
                                                -plate->radii.z * 2.0f),
                plate->center + rot * glm::vec3(plate->radii.x * 1.4f, 0.0f,
                                                0.002f)};
            for (const glm::vec3& pt : samples) {
                const float direct =
                    nailModel.evaluate(pt, kAllAnatomicalLayersMask);
                const float packed = CharacterSdfModel::evaluatePackedWords(
                    nailWords, nailField, pt, kAllAnatomicalLayersMask);
                if (!(std::isfinite(direct) && std::isfinite(packed)) ||
                    std::abs(direct - packed) > 2.0e-5f)
                    nailPackedParity = false;
            }
        }
        check(nailPackedParity,
              "CurvedPlate nails pack into GPU words with CPU/GPU SDF parity and no sweep segments");
        bool lipschitzOk = true;
        if (plateBySlot[0]) {
            const CharacterPrimitive& plate = *plateBySlot[0];
            const glm::quat rot = glm::normalize(plate.rotation);
            float prevDist = 0.0f;
            bool havePrev = false;
            const glm::vec3 step = glm::vec3(0.0007f, 0.0011f, 0.0005f);
            glm::vec3 prevPoint(0.0f);
            for (int i = 0; i < 36; ++i) {
                const float t = static_cast<float>(i - 18) * 0.00035f;
                const glm::vec3 local(step.x * std::sin(t * 37.0f),
                                      step.y * std::cos(t * 29.0f),
                                      step.z * std::sin(t * 53.0f));
                const glm::vec3 point = plate.center + rot * local;
                const float dist = CharacterGeometryTemplate::evaluatePrimitive(
                    plate, point);
                if (havePrev) {
                    const float delta = glm::length(point - prevPoint);
                    if (std::abs(dist - prevDist) > delta * 1.05f + 1.0e-5f)
                        lipschitzOk = false;
                }
                prevPoint = point;
                prevDist = dist;
                havePrev = true;
            }
            // Conservative AABB containment for translated/rotated plate.
            glm::vec3 mn, mx;
            CharacterGeometryTemplate::computePrimitiveBounds(plate, mn, mx);
            const float dCenter = CharacterGeometryTemplate::evaluatePrimitive(
                plate, plate.center);
            if (!(dCenter < 0.0f) || mn.x > plate.center.x ||
                mx.x < plate.center.x || mn.y > plate.center.y ||
                mx.y < plate.center.y || mn.z > plate.center.z ||
                mx.z < plate.center.z)
                lipschitzOk = false;
        }
        check(lipschitzOk,
              "CurvedPlate SDF has conservative Lipschitz bounds for ray marching");
    }

    const auto frames = CharacterAnatomyBuilder::extractNailFrames(all);
    bool framesValid = true;
    bool framesOrthonormal = true;
    for (size_t i = 0; i < frames.size(); ++i) {
        const CharacterNailFrame& f = frames[i];
        if (!std::isfinite(f.halfLength) || f.halfLength <= 0.001f ||
            !std::isfinite(f.halfWidth) || f.halfWidth <= 0.0005f ||
            !std::isfinite(f.halfThickness) || f.halfThickness <= 0.0001f)
            framesValid = false;
        if (std::abs(glm::dot(f.along, f.along) - 1.0f) > 1.0e-3f ||
            std::abs(glm::dot(f.dorsal, f.dorsal) - 1.0f) > 1.0e-3f ||
            std::abs(glm::dot(f.along, f.dorsal)) > 1.0e-3f)
            framesOrthonormal = false;
        if (f.toe != (i >= 5u && i < 10u) && f.toe != (i >= 15u))
            framesValid = false;
    }
    check(framesValid && framesOrthonormal,
          "all 20 nail digit frames are valid and orthonormal");
    check(frames[5].halfWidth > frames[6].halfWidth * 1.4f &&
              frames[5].halfThickness > frames[6].halfThickness * 1.2f &&
              frames[0].halfWidth > frames[4].halfWidth * 1.15f,
          "thumb and big-toenail dimensions differ naturally from other digits");

    const auto nailCurl = [&](const std::function<void(CharacterAnatomyProfile&)>& edit) {
        CharacterAnatomyProfile p = base;
        edit(p);
        return CharacterAnatomyBuilder::buildAll(skeleton, p);
    };
    const auto fist = nailCurl([](CharacterAnatomyProfile& p) {
        p.leftHand.setGesture(HandGesture::Fist);
    });
    const auto toeCurl = nailCurl([](CharacterAnatomyProfile& p) {
        p.leftFoot.toeCurl.fill(0.7f);
    });
    const auto fistFrames = CharacterAnatomyBuilder::extractNailFrames(fist);
    const auto toeCurlFrames = CharacterAnatomyBuilder::extractNailFrames(toeCurl);
    int fistPlateCount = 0, toeCurlPlateCount = 0;
    for (const CharacterPrimitive& p : fist)
        if (p.layer == AnatomicalLayer::Nails) ++fistPlateCount;
    for (const CharacterPrimitive& p : toeCurl)
        if (p.layer == AnatomicalLayer::Nails) ++toeCurlPlateCount;
    check(fistPlateCount == 20 && toeCurlPlateCount == 20 &&
              glm::length(fistFrames[1].center - frames[1].center) > 0.004f &&
              glm::length(toeCurlFrames[5].center - frames[5].center) > 0.001f,
          "nails remain attached and frames articulate with finger/toe curl");

    // Nail plate material style key compatibility.
    check(static_cast<uint32_t>(CharacterMaterialStyle::Nail) == 14 &&
              std::string(characterMaterialStyleKey(
                  CharacterMaterialStyle::Nail)) == "style.nail" &&
              static_cast<uint32_t>(CharacterMaterialStyle::Eyelash) == 25 &&
              std::string(characterMaterialStyleKey(
                  CharacterMaterialStyle::Eyelash)) == "style.eyelash",
          "Nail style id unchanged; Eyelash style appended");

    // Skin GPU sidecar layout, CPU parity and parameter data path.
    SkinParameters skin = base.skin;
    std::array<float, kCharacterRegionCount> drivers{};
    for (size_t i = 0; i < kCharacterRegionCount; ++i) {
        const CharacterRegion r = static_cast<CharacterRegion>(i);
        drivers[i] = CharacterSkinGpuSidecar::wrinkleDriverForRegion(
            skin, r, (r == CharacterRegion::LeftForearm) ? 1.2f : 0.0f,
            (characterRegionIsFacial(r) || r == CharacterRegion::Head)
                ? 0.8f : 0.0f,
            (r == CharacterRegion::Abdomen) ? 0.03f : 0.0f, 0.25f);
    }
    check(CharacterSkinGpuSidecar::kVersion == 3u &&
              CharacterSkinGpuSidecar::kHeaderWords == 8u &&
              CharacterSkinGpuSidecar::kRegionWords == 4u &&
              CharacterSkinGpuSidecar::kNailFrameWords == 3u &&
              CharacterSkinGpuSidecar::kNailFrameCount == 20u &&
              CharacterSkinGpuSidecar::kRegionOffset == 8u &&
              CharacterSkinGpuSidecar::kNailFrameOffset == 152u &&
              CharacterSkinGpuSidecar::kLegacyTotalWords == 212u &&
              CharacterSkinGpuSidecar::kPigmentationHeaderOffset == 212u &&
              CharacterSkinGpuSidecar::kPigmentationHeaderWords == 2u &&
              CharacterSkinGpuSidecar::kPigmentationRegionOffset == 214u &&
              CharacterSkinGpuSidecar::kPigmentationRegionWords == 2u &&
              CharacterSkinGpuSidecar::kTotalWords == 286u,
          "skin sidecar v3 constants expose 286-word 8/144/60/2/72 layout");
    std::vector<glm::vec4> words(17u, glm::vec4(0.125f));
    const std::array<float, 8> nailAppearance = {
        0.42f, 0.51f, 0.63f, 0.74f, 0.22f, 0.33f, 0.44f, 0.55f};
    const uint32_t sidecarOffset = CharacterSkinGpuSidecar::append(
        words, skin, drivers, frames, 5u, &nailAppearance);
    check(sidecarOffset == 17u &&
              words.size() == 17u + CharacterSkinGpuSidecar::kTotalWords &&
              words[0u] == glm::vec4(0.125f),
          "skin sidecar appends compact v3 block without touching field words");
    check(words[sidecarOffset].x == 3.0f &&
              words[sidecarOffset].y ==
                  static_cast<float>(kCharacterRegionCount) &&
              words[sidecarOffset].z == 20.0f &&
              words[sidecarOffset + 4u] ==
                  glm::vec4(skin.poreFrequency, skin.poreIntensity,
                            skin.microNormalStrength, skin.fineDetailScale) &&
              glm::vec3(words[sidecarOffset + 5u]) ==
                  glm::vec3(skin.macroColourVariation, skin.follicleIntensity,
                            skin.freckleIntensity),
          "skin sidecar header carries version/counts and new global controls");
    uint32_t decodedInspection = 0u;
    check(CharacterSkinGpuSidecar::decodeInspectionMode(
              words, sidecarOffset, decodedInspection) &&
              decodedInspection == 5u,
          "skin sidecar header carries inspection mode id");
    std::array<float, 8> decodedNailAppearance{};
    bool nailAppearanceOk =
        CharacterSkinGpuSidecar::decodeNailAppearance(
            words, sidecarOffset, decodedNailAppearance);
    for (size_t i = 0; i < nailAppearance.size(); ++i)
        nailAppearanceOk = nailAppearanceOk &&
            closef(decodedNailAppearance[i], nailAppearance[i], 1.0e-5f);
    check(nailAppearanceOk,
          "skin sidecar reserved header words carry nail roughness/lunula appearance");
    bool parity = true;
    bool textureParity = true;
    for (CharacterRegion r : {CharacterRegion::Face, CharacterRegion::Nose,
                              CharacterRegion::LeftEye,
                              CharacterRegion::LeftHand,
                              CharacterRegion::LeftFootToes,
                              CharacterRegion::Thorax}) {
        float rough = 0.0f, pore = 0.0f, wrinkle = 0.0f, sss = 0.0f;
        float oil = 0.0f, melanin = 0.0f, thickness = 0.0f, driver = 0.0f;
        if (!CharacterSkinGpuSidecar::decodeRegion(
                words, sidecarOffset, r, rough, pore, wrinkle, sss, oil,
                melanin, thickness, driver) ||
            !closef(rough, skin.regionRoughness(r), 1.0e-5f) ||
            !closef(pore, skin.regionPore(r), 1.0e-5f) ||
            !closef(wrinkle, skin.regionWrinkle(r), 1.0e-5f) ||
            !closef(sss, skin.regionSss(r), 1.0e-5f) ||
            !closef(oil, skin.regionOiliness(r), 1.0e-5f) ||
            !closef(melanin, skin.regionMelanin(r), 1.0e-5f) ||
            !closef(thickness, skin.totalThicknessMm(r), 1.0e-4f) ||
            !closef(driver, drivers[static_cast<size_t>(r)], 1.0e-5f))
            parity = false;
        float pf = 0.0f, pi = 0.0f, mn = 0.0f, fd = 0.0f;
        float mc = 0.0f, fo = 0.0f, fr = 0.0f;
        if (!CharacterSkinGpuSidecar::decodeRegionTexture(
                words, sidecarOffset, r, pf, pi, mn, fd, mc, fo, fr) ||
            !closef(pf, skin.regionPoreFrequency(r), 1.0e-5f) ||
            !closef(pi, skin.regionPoreIntensity(r), 1.0e-5f) ||
            !closef(mn, skin.regionMicroNormal(r), 1.0e-5f) ||
            !closef(fd, skin.regionFineDetail(r), 1.0e-5f) ||
            !closef(mc, skin.regionMacroColour(r), 1.0e-5f) ||
            !closef(fo, skin.regionFollicle(r), 1.0e-5f) ||
            !closef(fr, skin.regionFreckle(r), 1.0e-5f))
            textureParity = false;
    }
    bool pigmentParity = true;
    SkinPigmentation decodedGlobal;
    if (!CharacterSkinGpuSidecar::decodePigmentationGlobal(
            words, sidecarOffset, decodedGlobal) ||
        decodedGlobal != skin.pigmentation)
        pigmentParity = false;
    for (CharacterRegion r : {CharacterRegion::Face, CharacterRegion::Nose,
                              CharacterRegion::LeftEye,
                              CharacterRegion::LeftHand,
                              CharacterRegion::LeftFootToes,
                              CharacterRegion::Thorax}) {
        float eum = 0.0f, pheo = 0.0f, oxy = 0.0f, deoxy = 0.0f, carot = 0.0f;
        if (!CharacterSkinGpuSidecar::decodePigmentationRegion(
                words, sidecarOffset, r, eum, pheo, oxy, deoxy, carot) ||
            !closef(eum, skin.regionEumelanin(r), 1.0e-5f) ||
            !closef(pheo, skin.regionPheomelanin(r), 1.0e-5f) ||
            !closef(oxy, skin.regionOxyHaemoglobin(r), 1.0e-5f) ||
            !closef(deoxy, skin.regionDeoxyHaemoglobin(r), 1.0e-5f) ||
            !closef(carot, skin.regionCarotenoid(r), 1.0e-5f))
            pigmentParity = false;
    }
    check(parity && textureParity && pigmentParity,
          "skin sidecar CPU/GPU layout round-trips effective region, texture and chromophore parameters");
    check(skin.regionPore(CharacterRegion::Nose) >
              skin.regionPore(CharacterRegion::LeftForearm) &&
              skin.regionRoughness(CharacterRegion::LeftFootToes) >
                  skin.regionRoughness(CharacterRegion::Face) &&
              skin.regionSss(CharacterRegion::Mouth) >
                  skin.regionSss(CharacterRegion::LeftFoot) &&
              skin.regionPoreFrequency(CharacterRegion::Nose) >
                  skin.regionPoreFrequency(CharacterRegion::LeftForearm) &&
              skin.regionFollicle(CharacterRegion::Head) >
                  skin.regionFollicle(CharacterRegion::Mouth) &&
              skin.regionFreckle(CharacterRegion::Face) >
                  skin.regionFreckle(CharacterRegion::Mouth),
          "regional skin modifiers produce distinct v3 sidecar parameter sets");
    const float faceNoExpr = CharacterSkinGpuSidecar::wrinkleDriverForRegion(
        skin, CharacterRegion::Face, 0.0f, 0.0f, 0.0f, 0.0f);
    const float faceExpr = CharacterSkinGpuSidecar::wrinkleDriverForRegion(
        skin, CharacterRegion::Face, 0.0f, 0.9f, 0.0f, 0.0f);
    const float foreBend = CharacterSkinGpuSidecar::wrinkleDriverForRegion(
        skin, CharacterRegion::LeftForearm, 1.4f, 0.0f, 0.0f, 0.0f);
    const float abdFat = CharacterSkinGpuSidecar::wrinkleDriverForRegion(
        skin, CharacterRegion::Abdomen, 0.0f, 0.0f, 0.035f, 0.0f);
    const float thoraxPosture = CharacterSkinGpuSidecar::wrinkleDriverForRegion(
        skin, CharacterRegion::Thorax, 0.0f, 0.0f, 0.0f, 0.8f);
    check(faceNoExpr == 0.0f && faceExpr > 0.05f && foreBend > 0.05f &&
              abdFat > 0.05f && thoraxPosture > 0.05f,
          "wrinkle drivers respond to expression, bend, fat and posture");
    check(std::abs(skin.wrinkleField(CharacterRegion::Face,
                                     {0.02f, 1.72f, 0.09f}, 0.8f, 0.0f,
                                     0.0f, 0.0f) -
                   skin.wrinkleField(CharacterRegion::LeftForearm,
                                     {0.02f, 1.72f, 0.09f}, 0.8f, 0.0f,
                                     0.0f, 0.0f)) > 1.0e-4f,
          "wrinkle field is region-oriented rather than one global pattern");
    SkinParameters changedSkin = skin;
    changedSkin.melanin = 0.85f;
    changedSkin.roughness = 0.9f;
    changedSkin.sssStrength = 0.8f;
    changedSkin.oiliness = 0.1f;
    changedSkin.poreSize = 0.9f;
    changedSkin.poreFrequency = 0.84f;
    changedSkin.poreIntensity = 0.77f;
    changedSkin.microNormalStrength = 0.68f;
    changedSkin.fineDetailScale = 0.36f;
    changedSkin.macroColourVariation = 0.91f;
    changedSkin.follicleIntensity = 0.72f;
    changedSkin.freckleIntensity = 0.63f;
    changedSkin.pigmentation.eumelanin = 0.62f;
    changedSkin.pigmentation.pheomelanin = 0.33f;
    changedSkin.pigmentation.oxyHaemoglobin = 0.71f;
    changedSkin.pigmentation.deoxyHaemoglobin = 0.18f;
    changedSkin.pigmentation.carotenoid = 0.57f;
    changedSkin.region[static_cast<size_t>(CharacterRegion::Face)].eumelanin =
        1.4f;
    changedSkin.region[static_cast<size_t>(CharacterRegion::Face)].oxyHaemoglobin =
        1.3f;
    changedSkin.region[static_cast<size_t>(CharacterRegion::Face)].follicle =
        1.9f;
    changedSkin.region[static_cast<size_t>(CharacterRegion::Face)].thickness =
        1.5f;
    std::vector<glm::vec4> changedWords(17u, glm::vec4(0.125f));
    CharacterSkinGpuSidecar::append(changedWords, changedSkin, drivers, frames,
                                    99u);
    float rough2 = 0.0f, pore2 = 0.0f, wrinkle2 = 0.0f, sss2 = 0.0f;
    float oil2 = 0.0f, melanin2 = 0.0f, thickness2 = 0.0f, driver2 = 0.0f;
    CharacterSkinGpuSidecar::decodeRegion(
        changedWords, sidecarOffset, CharacterRegion::Face, rough2, pore2,
        wrinkle2, sss2, oil2, melanin2, thickness2, driver2);
    float pf2 = 0.0f, pi2 = 0.0f, mn2 = 0.0f, fd2 = 0.0f;
    float mc2 = 0.0f, fo2 = 0.0f, fr2 = 0.0f;
    CharacterSkinGpuSidecar::decodeRegionTexture(
        changedWords, sidecarOffset, CharacterRegion::Face, pf2, pi2, mn2,
        fd2, mc2, fo2, fr2);
    uint32_t clampedInspection = 0u;
    CharacterSkinGpuSidecar::decodeInspectionMode(
        changedWords, sidecarOffset, clampedInspection);
    std::array<float, 8> defaultNailAppearance{};
    CharacterSkinGpuSidecar::decodeNailAppearance(
        changedWords, sidecarOffset, defaultNailAppearance);
    bool defaultNailAppearanceOk =
        closef(defaultNailAppearance[0], 0.35f) &&
        closef(defaultNailAppearance[3], 0.35f) &&
        closef(defaultNailAppearance[4], 0.50f) &&
        closef(defaultNailAppearance[7], 0.50f);
    SkinPigmentation changedGlobalPig;
    float changedEum = 0.0f, changedPheo = 0.0f, changedOxy = 0.0f;
    float changedDeoxy = 0.0f, changedCarot = 0.0f;
    const bool changedPigOk =
        CharacterSkinGpuSidecar::decodePigmentationGlobal(
            changedWords, sidecarOffset, changedGlobalPig) &&
        changedGlobalPig == changedSkin.pigmentation &&
        CharacterSkinGpuSidecar::decodePigmentationRegion(
            changedWords, sidecarOffset, CharacterRegion::Face,
            changedEum, changedPheo, changedOxy, changedDeoxy,
            changedCarot) &&
        closef(changedEum, changedSkin.regionEumelanin(
                               CharacterRegion::Face), 1.0e-5f) &&
        closef(changedOxy, changedSkin.regionOxyHaemoglobin(
                               CharacterRegion::Face), 1.0e-5f) &&
        changedEum > skin.regionEumelanin(CharacterRegion::Face) * 1.5f;
    check(rough2 > skin.regionRoughness(CharacterRegion::Face) * 1.5f &&
              melanin2 > skin.regionMelanin(CharacterRegion::Face) * 1.5f &&
              sss2 > skin.regionSss(CharacterRegion::Face) * 1.4f &&
              oil2 < skin.regionOiliness(CharacterRegion::Face) * 0.5f &&
              pore2 > skin.regionPore(CharacterRegion::Face) * 1.4f &&
              thickness2 > skin.totalThicknessMm(CharacterRegion::Face) &&
              closef(pf2, changedSkin.regionPoreFrequency(CharacterRegion::Face),
                     1.0e-5f) &&
              closef(pi2, changedSkin.regionPoreIntensity(CharacterRegion::Face),
                     1.0e-5f) &&
              closef(mn2, changedSkin.regionMicroNormal(CharacterRegion::Face),
                     1.0e-5f) &&
              closef(fd2, changedSkin.regionFineDetail(CharacterRegion::Face),
                     1.0e-5f) &&
              closef(mc2, changedSkin.regionMacroColour(CharacterRegion::Face),
                     1.0e-5f) &&
              closef(fo2, changedSkin.regionFollicle(CharacterRegion::Face),
                     1.0e-5f) &&
              closef(fr2, changedSkin.regionFreckle(CharacterRegion::Face),
                     1.0e-5f) &&
              clampedInspection == 11u && defaultNailAppearanceOk && changedPigOk,
          "skin sidecar reflects edited global/regional v3 controls/pigmentation and clamps inspection id");
    bool nailFrameParity = true;
    for (uint32_t i = 0; i < 20u; ++i) {
        CharacterNailFrame decoded;
        if (!CharacterSkinGpuSidecar::decodeNailFrame(
                words, sidecarOffset, i, decoded) ||
            glm::length(decoded.center - frames[i].center) > 1.0e-5f ||
            glm::length(decoded.along - frames[i].along) > 1.0e-5f ||
            glm::length(decoded.dorsal - frames[i].dorsal) > 1.0e-5f ||
            !closef(decoded.halfLength, frames[i].halfLength, 1.0e-5f) ||
            !closef(decoded.halfWidth, frames[i].halfWidth, 1.0e-5f))
            nailFrameParity = false;
    }
    check(nailFrameParity,
          "20 posed nail frames pack/decode with CPU say parity");

    // Shader source contract for the GPU sidecar and multiscale skin model.
    {
        std::ifstream shader(
            "shaders/includes/octree/RaymarchDynamicShade.glsl");
        std::stringstream buffer;
        buffer << shader.rdbuf();
        const std::string code = buffer.str();
        check(code.find("RM_CHAR_SKIN_HEADER_WORDS = 8") != std::string::npos &&
                  code.find("RM_CHAR_SKIN_REGION_OFFSET = 8") !=
                      std::string::npos &&
                  code.find("RM_CHAR_SKIN_REGION_WORDS = 4") !=
                      std::string::npos &&
                  code.find("RM_CHAR_SKIN_NAIL_OFFSET = 152") !=
                      std::string::npos &&
                  code.find("RM_CHAR_SKIN_LEGACY_WORDS = 212") !=
                      std::string::npos &&
                  code.find("RM_CHAR_SKIN_PIG_HEADER_OFFSET = 212") !=
                      std::string::npos &&
                  code.find("RM_CHAR_SKIN_PIG_REGION_OFFSET = 214") !=
                      std::string::npos &&
                  code.find("RM_CHAR_SKIN_PIG_REGION_WORDS = 2") !=
                      std::string::npos &&
                  code.find("RM_CHAR_SKIN_TOTAL_WORDS = 286") !=
                      std::string::npos &&
                  code.find("rmCharSkinOpticalColor(") != std::string::npos &&
                  code.find("pigGlobalA") != std::string::npos &&
                  code.find("regPigA") != std::string::npos &&
                  code.find("eumelanin") != std::string::npos &&
                  code.find("pheomelanin") != std::string::npos &&
                  code.find("carotenoid") != std::string::npos &&
                  code.find("version > 2.5") != std::string::npos &&
                  code.find("rmCharSkinRead(") != std::string::npos &&
                  code.find("rmCharSkinNailFrame(") != std::string::npos &&
                  code.find("rmCharSkinNoiseGrad(") != std::string::npos &&
                  code.find("rmCharSkinWorley(") != std::string::npos &&
                  code.find("rmCharSkinWrinkle(") != std::string::npos &&
                  code.find("rmCharSkinHsv(") != std::string::npos &&
                  code.find("RM_CHAR_STYLE_EYELASH") != std::string::npos &&
                  code.find("melanin") != std::string::npos &&
                  code.find("wrinkleDriver") != std::string::npos &&
                  code.find("poreFrequencyEff") != std::string::npos &&
                  code.find("follicleEff") != std::string::npos &&
                  code.find("freckleEff") != std::string::npos &&
                  code.find("microNormalEff") != std::string::npos &&
                  code.find("skinInspection") != std::string::npos &&
                  code.find("subsurfaceTransmission") != std::string::npos &&
                  code.find("version < 1.5 || version > 3.5") !=
                      std::string::npos &&
                  code.find("nailRoughness") != std::string::npos &&
                  code.find("nailLunula") != std::string::npos &&
                  code.find("charRegion == 18u || charRegion == 19u") !=
                      std::string::npos,
              "shader consumes v3 sidecar/pigmentation model, Worley pores, wrinkle families, nail appearance and inspection modes");
        check(code.find("sin(local.x * 1350.0") == std::string::npos &&
                  code.find("sin(local.y * 310.0") == std::string::npos &&
                  code.find("charRegion * 0x45d9f3bu") == std::string::npos,
              "static stripe shading and region-bound noise seams removed");
        std::ifstream sdfShader(
            "shaders/includes/octree/RaymarchDynamicSdf.glsl");
        std::stringstream sdfBuffer;
        sdfBuffer << sdfShader.rdbuf();
        const std::string sdfCode = sdfBuffer.str();
        check(sdfCode.find("rmCharSdCurvedPlate(") != std::string::npos &&
                  sdfCode.find("kind == 5u") != std::string::npos &&
                  sdfCode.find("rmCharSdPrimitive(") != std::string::npos,
              "shader evaluates CurvedPlate nail SDF and conservative lower bounds");
    }

    // Profile serialization: eyelash fields default for older docs and hash.
    {
        CharacterAnatomyProfile prof = base;
        prof.face.upperEyelashDensity = 0.75f;
        prof.face.lowerEyelashDensity = 0.40f;
        prof.face.eyelashLength = 0.65f;
        prof.face.eyelashThickness = 0.50f;
        prof.face.eyelashCurvature = 0.70f;
        prof.face.eyelashVariation = 0.30f;
        prof.face.eyelidFoldProminence = 0.72f;
        prof.face.eyelidMarginDefinition = 0.63f;
        prof.face.tearlineAppearance = 0.58f;
        prof.leftHand.nailTransverseCurvature = 0.74f;
        prof.leftHand.nailLongitudinalCurvature = 0.61f;
        prof.leftHand.nailThickness = 0.57f;
        prof.leftHand.nailFreeEdge = 0.66f;
        prof.leftHand.nailRoughness = 0.42f;
        prof.leftHand.nailLunulaVisibility = 0.83f;
        prof.rightFoot.nailTransverseCurvature = 0.41f;
        prof.rightFoot.nailLongitudinalCurvature = 0.52f;
        prof.rightFoot.nailThickness = 0.68f;
        prof.rightFoot.nailFreeEdge = 0.37f;
        prof.rightFoot.nailRoughness = 0.71f;
        prof.rightFoot.nailLunulaVisibility = 0.29f;
        prof.skin.poreSize = 0.70f;
        prof.skin.sssStrength = 0.62f;
        prof.skin.poreFrequency = 0.74f;
        prof.skin.poreIntensity = 0.67f;
        prof.skin.microNormalStrength = 0.61f;
        prof.skin.fineDetailScale = 0.38f;
        prof.skin.macroColourVariation = 0.78f;
        prof.skin.follicleIntensity = 0.53f;
        prof.skin.freckleIntensity = 0.47f;
        prof.skin.region[static_cast<size_t>(CharacterRegion::Nose)]
            .poreIntensity = 1.55f;
        prof.skin.region[static_cast<size_t>(CharacterRegion::Nose)]
            .thickness = 0.72f;
        prof.skin.region[static_cast<size_t>(CharacterRegion::Nose)]
            .poreFrequency = 1.31f;
        prof.skin.region[static_cast<size_t>(CharacterRegion::Nose)]
            .microNormal = 0.91f;
        prof.skin.region[static_cast<size_t>(CharacterRegion::Nose)]
            .fineDetail = 1.14f;
        prof.skin.region[static_cast<size_t>(CharacterRegion::Nose)]
            .macroColour = 0.88f;
        prof.skin.region[static_cast<size_t>(CharacterRegion::Nose)]
            .follicle = 1.22f;
        prof.skin.region[static_cast<size_t>(CharacterRegion::Nose)]
            .freckle = 1.17f;
        prof.sanitize();
        geojson::Value json = prof.toJson();
        CharacterAnatomyProfile roundtrip;
        std::string jsonErr;
        const auto& noseRoundtrip =
            roundtrip.skin.region[static_cast<size_t>(CharacterRegion::Nose)];
        check(roundtrip.fromJson(json, &jsonErr) &&
                  closef(roundtrip.face.upperEyelashDensity, 0.75f) &&
                  closef(roundtrip.face.lowerEyelashDensity, 0.40f) &&
                  closef(roundtrip.face.eyelashLength, 0.65f) &&
                  closef(roundtrip.face.eyelashThickness, 0.50f) &&
                  closef(roundtrip.face.eyelashCurvature, 0.70f) &&
                  closef(roundtrip.face.eyelashVariation, 0.30f) &&
                  closef(roundtrip.face.eyelidFoldProminence, 0.72f) &&
                  closef(roundtrip.face.eyelidMarginDefinition, 0.63f) &&
                  closef(roundtrip.face.tearlineAppearance, 0.58f) &&
                  closef(roundtrip.leftHand.nailTransverseCurvature, 0.74f) &&
                  closef(roundtrip.leftHand.nailLongitudinalCurvature, 0.61f) &&
                  closef(roundtrip.leftHand.nailThickness, 0.57f) &&
                  closef(roundtrip.leftHand.nailFreeEdge, 0.66f) &&
                  closef(roundtrip.leftHand.nailRoughness, 0.42f) &&
                  closef(roundtrip.leftHand.nailLunulaVisibility, 0.83f) &&
                  closef(roundtrip.rightFoot.nailTransverseCurvature, 0.41f) &&
                  closef(roundtrip.rightFoot.nailLongitudinalCurvature, 0.52f) &&
                  closef(roundtrip.rightFoot.nailThickness, 0.68f) &&
                  closef(roundtrip.rightFoot.nailFreeEdge, 0.37f) &&
                  closef(roundtrip.rightFoot.nailRoughness, 0.71f) &&
                  closef(roundtrip.rightFoot.nailLunulaVisibility, 0.29f) &&
                  closef(roundtrip.skin.poreSize, 0.70f) &&
                  closef(roundtrip.skin.sssStrength, 0.62f) &&
                  closef(roundtrip.skin.poreFrequency, 0.74f) &&
                  closef(roundtrip.skin.poreIntensity, 0.67f) &&
                  closef(roundtrip.skin.microNormalStrength, 0.61f) &&
                  closef(roundtrip.skin.fineDetailScale, 0.38f) &&
                  closef(roundtrip.skin.macroColourVariation, 0.78f) &&
                  closef(roundtrip.skin.follicleIntensity, 0.53f) &&
                  closef(roundtrip.skin.freckleIntensity, 0.47f) &&
                  closef(noseRoundtrip.poreIntensity, 1.55f) &&
                  closef(noseRoundtrip.thickness, 0.72f) &&
                  closef(noseRoundtrip.poreFrequency, 1.31f) &&
                  closef(noseRoundtrip.microNormal, 0.91f) &&
                  closef(noseRoundtrip.fineDetail, 1.14f) &&
                  closef(noseRoundtrip.macroColour, 0.88f) &&
                  closef(noseRoundtrip.follicle, 1.22f) &&
                  closef(noseRoundtrip.freckle, 1.17f),
              "eyelash and skin v2 fields serialize/deserialize: " + jsonErr);
        check(roundtrip.contentHash() == prof.contentHash() &&
                  prof.contentHash() != base.contentHash(),
              "eyelash/skin edits participate in profile content hash");
        CharacterAnatomyProfile hashProbe = base;
        const uint64_t baseHash = hashProbe.contentHash();
        hashProbe.skin.freckleIntensity = 0.71f;
        check(hashProbe.contentHash() != baseHash,
              "new skin detail control participates in profile content hash");
        hashProbe = base;
        hashProbe.face.eyelidFoldProminence = 0.78f;
        const uint64_t foldHash = hashProbe.contentHash();
        hashProbe = base;
        hashProbe.face.tearlineAppearance = 0.77f;
        hashProbe = base;
        hashProbe.leftHand.nailLunulaVisibility = 0.88f;
        const uint64_t nailHash = hashProbe.contentHash();
        check(foldHash != baseHash && nailHash != baseHash,
              "eyelid and nail anatomy controls participate in profile hash");
        geojson::Value stripped = prof.toJson();
        if (geojson::Value* faceNode = documentJsonMutableMember(
                stripped, "face")) {
            if (faceNode->isObject()) {
                for (const char* key : {
                         "upperEyelashDensity", "lowerEyelashDensity",
                         "eyelashLength", "eyelashThickness",
                         "eyelashCurvature", "eyelashVariation",
                         "eyelidFoldProminence", "eyelidMarginDefinition",
                         "tearlineAppearance"}) {
                    auto& entries = faceNode->object;
                    entries.erase(std::remove_if(
                        entries.begin(), entries.end(),
                        [key](const auto& entry) { return entry.first == key; }),
                        entries.end());
                }
            }
        }
        auto stripNailKeys = [](geojson::Value& root, const char* key) {
            geojson::Value* node = documentJsonMutableMember(root, key);
            if (!node || !node->isObject()) return;
            auto& entries = node->object;
            for (const char* field : {
                     "nailTransverseCurvature", "nailLongitudinalCurvature",
                     "nailThickness", "nailFreeEdge", "nailRoughness",
                     "nailLunulaVisibility"}) {
                entries.erase(std::remove_if(
                    entries.begin(), entries.end(),
                    [field](const auto& entry) {
                        return entry.first == field;
                    }), entries.end());
            }
        };
        stripNailKeys(stripped, "leftHand");
        stripNailKeys(stripped, "rightFoot");
        if (geojson::Value* skinNode = documentJsonMutableMember(
                stripped, "skin")) {
            if (skinNode->isObject()) {
                for (const char* key : {
                         "poreFrequency", "poreIntensity",
                         "microNormalStrength", "fineDetailScale",
                         "macroColourVariation", "follicleIntensity",
                         "freckleIntensity"}) {
                    auto& entries = skinNode->object;
                    entries.erase(std::remove_if(
                        entries.begin(), entries.end(),
                        [key](const auto& entry) { return entry.first == key; }),
                        entries.end());
                }
                if (geojson::Value* regions = documentJsonMutableMember(
                        *skinNode, "regions")) {
                    auto stripRegion = [](geojson::Value& ro) {
                        if (!ro.isObject()) return;
                        auto& entries = ro.object;
                        for (const char* key : {
                                 "thickness", "poreFrequency",
                                 "poreIntensity", "microNormal",
                                 "fineDetail", "macroColour",
                                 "follicle", "freckle"}) {
                            entries.erase(std::remove_if(
                                entries.begin(), entries.end(),
                                [key](const auto& entry) {
                                    return entry.first == key;
                                }), entries.end());
                        }
                    };
                    if (regions->isArray()) {
                        for (geojson::Value& ro : regions->array)
                            stripRegion(ro);
                    } else if (regions->isObject()) {
                        for (auto& entry : regions->object)
                            stripRegion(entry.second);
                    }
                }
            }
        }
        CharacterAnatomyProfile older;
        check(older.fromJson(stripped, &jsonErr) &&
                  closef(older.face.upperEyelashDensity, 0.44f) &&
                  closef(older.face.lowerEyelashDensity, 0.22f) &&
                  closef(older.face.eyelashLength, 0.55f) &&
                  closef(older.face.eyelidFoldProminence, 0.50f) &&
                  closef(older.face.eyelidMarginDefinition, 0.50f) &&
                  closef(older.face.tearlineAppearance, 0.50f) &&
                  closef(older.leftHand.nailTransverseCurvature, 0.50f) &&
                  closef(older.leftHand.nailThickness, 0.50f) &&
                  closef(older.leftHand.nailRoughness, 0.35f) &&
                  closef(older.rightFoot.nailLunulaVisibility, 0.50f) &&
                  closef(older.skin.poreFrequency, 0.50f) &&
                  closef(older.skin.poreIntensity, 0.55f) &&
                  closef(older.skin.microNormalStrength, 0.55f) &&
                  closef(older.skin.fineDetailScale, 0.50f) &&
                  closef(older.skin.macroColourVariation, 0.45f) &&
                  closef(older.skin.follicleIntensity, 0.40f) &&
                  closef(older.skin.freckleIntensity, 0.25f) &&
                  closef(older.skin.region[static_cast<size_t>(
                             CharacterRegion::Nose)].poreIntensity, 1.35f) &&
                  closef(older.skin.region[static_cast<size_t>(
                             CharacterRegion::Nose)].thickness, 0.75f) &&
                  older.validate(&jsonErr),
              "older anatomy documents receive v2 skin/eyelash defaults");
        SkinParameters badSkin = base.skin;
        badSkin.microNormalStrength = 3.0f;
        check(!badSkin.valid(), "out-of-range micro-normal invalid");
        badSkin.sanitize();
        check(badSkin.valid() && badSkin.microNormalStrength == 1.0f,
              "skin v2 sanitize clamps to valid controls");
        FacialParameters badFace = base.face;
        badFace.upperEyelashDensity = 4.0f;
        check(!badFace.valid(), "out-of-range eyelash density invalid");
        badFace.sanitize();
        check(badFace.valid() && badFace.upperEyelashDensity == 1.0f,
              "eyelash sanitize clamps to valid controls");
    }

    // Muscle-specific anatomical trajectories and localized skin influence.
    {
        const auto muscles = MuscleCatalogue::createDefaultHuman();
        check(muscles.size() == 366,
              "muscle catalogue count expands to 230 with added anatomical heads/rotators and facial muscles (366 total)");
        const char* complexFamilies[] = {
            "pectoralis_major", "pectoralis_major_clavicular",
            "pectoralis_major_sternocostal", "deltoid_anterior",
            "deltoid_lateral", "deltoid_posterior", "triceps_long_head",
            "triceps_lateral_head", "biceps_long_head", "biceps_short_head",
            "infraspinatus", "supraspinatus", "latissimus_dorsi",
            "rhomboids", "erector_spinae", "rectus_abdominis",
            "obliques_external", "sartorius", "adductor_longus",
            "rectus_femoris", "vastus_medialis", "biceps_femoris",
            "gastrocnemius_medialis", "gastrocnemius_lateralis", "soleus",
            "forearm_flexor_carpi_radialis", "forearm_extensor_digitorum"};
        bool multiControl = true;
        bool mirroredPaths = true;
        bool complexCurved = true;
        for (const char* baseName : complexFamilies) {
            const std::string leftId =
                std::string("muscle.") + baseName + ".left";
            const std::string rightId =
                std::string("muscle.") + baseName + ".right";
            const MuscleDefinition* l =
                MuscleCatalogue::find(muscles, leftId.c_str());
            const MuscleDefinition* r =
                MuscleCatalogue::find(muscles, rightId.c_str());
            if (!l || !r) {
                multiControl = false;
                continue;
            }
            if (l->restPath.size() < 6 || r->restPath.size() < 6)
                multiControl = false;
            if (l->restPath.size() != r->restPath.size()) {
                mirroredPaths = false;
            } else {
                for (size_t i = 0; i < l->restPath.size(); ++i) {
                    const glm::vec3 expected(
                        -l->restPath[i].x, l->restPath[i].y,
                        l->restPath[i].z);
                    if (glm::length(expected - r->restPath[i]) > 1.0e-4f)
                        mirroredPaths = false;
                }
            }
            const glm::vec3 chord = l->restPath.back() -
                                    l->restPath.front();
            float maxDeviation = 0.0f;
            for (const glm::vec3& pt : l->restPath) {
                const float t = glm::length(chord) > 1.0e-5f
                    ? glm::clamp(glm::dot(pt - l->restPath.front(), chord) /
                                     (glm::length(chord) * glm::length(chord)),
                                 0.0f, 1.0f)
                    : 0.0f;
                const glm::vec3 onChord = l->restPath.front() + chord * t;
                maxDeviation = std::max(maxDeviation,
                                         glm::length(pt - onChord));
            }
            if (maxDeviation < 0.0025f) complexCurved = false;
            const glm::vec3 originWorld =
                glm::vec3(skeleton.restWorld()[static_cast<size_t>(
                              l->originBone)] *
                          glm::vec4(l->originLocal, 1.0f));
            const glm::vec3 insertionWorld =
                glm::vec3(skeleton.restWorld()[static_cast<size_t>(
                              l->insertionBone)] *
                          glm::vec4(l->insertionLocal, 1.0f));
            if (glm::length(l->restPath.front() - originWorld) > 1.0e-4f ||
                glm::length(l->restPath.back() - insertionWorld) > 1.0e-4f)
                multiControl = false;
        }
        check(multiControl,
              "complex muscles retain exact attachments with multi-control paths");
        check(mirroredPaths,
              "muscle-specific control trajectories mirror left/right");
        check(complexCurved,
              "complex muscle trajectories curve off the straight chord");
        const MuscleDefinition* pect = MuscleCatalogue::find(
            muscles, "muscle.pectoralis_major.left");
        const MuscleDefinition* clav = MuscleCatalogue::find(
            muscles, "muscle.pectoralis_major_clavicular.left");
        const MuscleDefinition* gastroM = MuscleCatalogue::find(
            muscles, "muscle.gastrocnemius_medialis.left");
        const MuscleDefinition* gastroL = MuscleCatalogue::find(
            muscles, "muscle.gastrocnemius_lateralis.left");
        const auto pathAtFraction = [](const std::vector<glm::vec3>& path,
                                       float t) {
            if (path.empty()) return glm::vec3(0.0f);
            if (path.size() == 1u) return path.front();
            float total = 0.0f;
            for (size_t i = 1u; i < path.size(); ++i)
                total += glm::length(path[i] - path[i - 1u]);
            const float target = glm::clamp(t, 0.0f, 1.0f) * total;
            float acc = 0.0f;
            for (size_t i = 1u; i < path.size(); ++i) {
                const float seg = glm::length(path[i] - path[i - 1u]);
                if (acc + seg >= target && seg > 1.0e-7f)
                    return glm::mix(path[i - 1u], path[i],
                                    (target - acc) / seg);
                acc += seg;
            }
            return path.back();
        };
        float pectDiff = 0.0f, gastroDiff = 0.0f;
        if (pect && clav) {
            for (int i = 1; i < 8; ++i) {
                const float t = static_cast<float>(i) / 8.0f;
                pectDiff = std::max(pectDiff,
                    glm::length(pathAtFraction(pect->restPath, t) -
                                pathAtFraction(clav->restPath, t)));
            }
        }
        if (gastroM && gastroL) {
            for (int i = 1; i < 8; ++i) {
                const float t = static_cast<float>(i) / 8.0f;
                gastroDiff = std::max(gastroDiff,
                    glm::length(pathAtFraction(gastroM->restPath, t) -
                                pathAtFraction(gastroL->restPath, t)));
            }
        }
        check(pectDiff > 0.004f && gastroDiff > 0.004f,
              "pectoralis and gastrocnemius heads have distinct trajectories");

        MuscleActivationState quiet;
        MuscleActivationState bicepsActive;
        bicepsActive.setActivation("muscle.biceps_brachii.left", 1.0f);
        const auto skinQuiet = CharacterAnatomyBuilder::buildAll(
            skeleton, base, SkeletonPose{}, &quiet, 0.0f, 0.0f);
        const auto skinActive = CharacterAnatomyBuilder::buildAll(
            skeleton, base, SkeletonPose{}, &bicepsActive, 0.0f, 0.0f);
        check(skinQuiet.size() == skinActive.size(),
              "muscle-to-skin contour modulation adds no skin primitives");
        float leftSkinShift = 0.0f, rightSkinShift = 0.0f;
        const auto countSkin = [](const std::vector<CharacterPrimitive>& list) {
            int c = 0;
            for (const CharacterPrimitive& p : list)
                if (p.layer == AnatomicalLayer::SkinEpidermis &&
                    p.style == CharacterMaterialStyle::SkinEpidermis)
                    ++c;
            return c;
        };
        check(countSkin(skinQuiet) == countSkin(skinActive) &&
                  countSkin(skinQuiet) > 50,
              "skin primitive count stays deterministic under activation");
        const size_t skinPairs = std::min(skinQuiet.size(), skinActive.size());
        for (size_t i = 0; i < skinPairs; ++i) {
            const CharacterPrimitive& a = skinQuiet[i];
            const CharacterPrimitive& b = skinActive[i];
            if (a.layer != AnatomicalLayer::SkinEpidermis ||
                a.style != CharacterMaterialStyle::SkinEpidermis ||
                a.region != b.region)
                continue;
            const float shift = glm::length(b.center - a.center);
            if (a.region == CharacterRegion::LeftUpperArm)
                leftSkinShift = std::max(leftSkinShift, shift);
            if (a.region == CharacterRegion::RightUpperArm)
                rightSkinShift = std::max(rightSkinShift, shift);
        }
        check(leftSkinShift > 0.0004f && leftSkinShift < 0.010f &&
                  rightSkinShift < 1.0e-5f,
              "left biceps activation locally deforms only its skin contour");
    }
}

static std::pair<float, float> lashRootStats(
    const std::vector<const CharacterPrimitive*>& lashes,
    const std::function<glm::vec3(const CharacterPrimitive&,
                                  const CharacterSweepSample&)>& worldPoint) {
    float upperY = 0.0f, lowerY = 0.0f;
    int upperCount = 0, lowerCount = 0;
    for (const CharacterPrimitive* p : lashes) {
        if (p->sweep.empty()) continue;
        const glm::vec3 root = worldPoint(*p, p->sweep.front());
        const glm::vec3 tip = worldPoint(*p, p->sweep.back());
        if (tip.y > root.y) {
            upperY += root.y;
            ++upperCount;
        } else {
            lowerY += root.y;
            ++lowerCount;
        }
    }
    return {upperCount > 0 ? upperY / static_cast<float>(upperCount) : 0.0f,
            lowerCount > 0 ? lowerY / static_cast<float>(lowerCount) : 0.0f};
}

static void testFacialAnatomyUpgrade() {
    // ── Structured facial actions, presets and parameter sync ───────────
    std::set<std::string> actionKeys;
    bool actionKeysValid = true;
    for (size_t i = 0; i < kFacialActionCount; ++i) {
        const auto action = static_cast<FacialAction>(i);
        const char* key = facialActionKey(action);
        const char* display = facialActionDisplayName(action);
        FacialAction parsed = FacialAction::Count;
        if (!key || !*key || !display || !*display ||
            !facialActionFromKey(key, parsed) || parsed != action)
            actionKeysValid = false;
        actionKeys.insert(key ? key : "");
    }
    check(actionKeysValid &&
              actionKeys.size() == static_cast<size_t>(kFacialActionCount) &&
              kFacialActionCount == 46u,
          "all 46 continuous facial actions have unique round-tripping keys");
    FacialAction unknownAction = FacialAction::Count;
    check(!facialActionFromKey("not-an-action", unknownAction) &&
              !facialActionFromKey(nullptr, unknownAction),
          "unknown facial action keys are rejected");

    const auto neutralWeights =
        facialExpressionActionWeights(FacialExpression::Neutral);
    bool neutralZero = true;
    for (float w : neutralWeights)
        if (std::abs(w) > 1.0e-7f) neutralZero = false;
    check(neutralZero, "neutral expression preset composes zero actions");

    std::set<std::string> expressionKeys;
    bool presetsValid = true;
    for (size_t i = 0; i < kFacialExpressionCount; ++i) {
        const auto expression = static_cast<FacialExpression>(i);
        const char* key = facialExpressionKey(expression);
        const char* display = facialExpressionDisplayName(expression);
        FacialExpression parsed = FacialExpression::Count;
        if (!key || !*key || !display || !*display ||
            !facialExpressionFromKey(key, parsed) || parsed != expression)
            presetsValid = false;
        expressionKeys.insert(key ? key : "");
        const auto weights = facialExpressionActionWeights(expression);
        float sum = 0.0f;
        bool finite = true;
        for (float w : weights) {
            if (!std::isfinite(w) || w < 0.0f || w > 1.0f) finite = false;
            sum += w;
        }
        if (!finite || (expression != FacialExpression::Neutral && sum < 0.5f))
            presetsValid = false;
    }
    check(presetsValid && expressionKeys.size() == kFacialExpressionCount &&
              kFacialExpressionCount == 18u,
          "all facial expression presets are unique action compositions");
    const char* legacyExpressionKeys[] = {"neutral", "smile", "frown",
        "surprise", "anger", "sadness", "blink-left", "blink-right",
        "squint", "speak", "chew"};
    bool legacyExpressionsPresent = true;
    for (const char* key : legacyExpressionKeys) {
        FacialExpression parsed = FacialExpression::Count;
        if (!facialExpressionFromKey(key, parsed)) legacyExpressionsPresent = false;
    }
    check(legacyExpressionsPresent,
          "legacy facial expression keys remain valid for backwards compatibility");
    const char* newPresetKeys[] = {"happy", "disgusted", "fearful",
        "skeptical", "confused", "relaxed", "asymmetric-smile"};
    bool newPresetsPresent = true;
    for (const char* key : newPresetKeys) {
        FacialExpression parsed = FacialExpression::Count;
        if (!facialExpressionFromKey(key, parsed)) newPresetsPresent = false;
    }
    check(newPresetsPresent,
          "extended expression preset keys cover happy/disgusted/fearful/skeptical/"
          "confused/relaxed/asymmetric-smile while legacy keys cover sad/angry/"
          "surprised");
    auto weightOf = [](FacialExpression expression, FacialAction action) {
        return facialExpressionActionWeights(expression)[
            static_cast<size_t>(action)];
    };
    check(weightOf(FacialExpression::Happy, FacialAction::SmileLeft) > 0.6f &&
              weightOf(FacialExpression::Happy, FacialAction::CheekRaiseRight) > 0.4f &&
              weightOf(FacialExpression::Disgusted, FacialAction::NoseWrinkle) > 0.6f &&
              weightOf(FacialExpression::Disgusted, FacialAction::UpperLipRaise) > 0.5f &&
              weightOf(FacialExpression::Fearful, FacialAction::WideEyes) > 0.6f &&
              weightOf(FacialExpression::Fearful, FacialAction::InnerBrowRaiseLeft) > 0.6f &&
              weightOf(FacialExpression::Skeptical, FacialAction::BrowRaiseLeft) > 0.4f &&
              weightOf(FacialExpression::Skeptical, FacialAction::BrowLowerRight) > 0.2f &&
              weightOf(FacialExpression::Confused, FacialAction::BrowFurrow) > 0.3f &&
              weightOf(FacialExpression::AsymmetricSmile, FacialAction::SmileLeft) >
                  weightOf(FacialExpression::AsymmetricSmile, FacialAction::SmileRight),
          "preset compositions encode their intended anatomical action patterns");

    FacialParameters face;
    check(face.valid(), "default facial parameters are valid");
    face.setFacialAction(FacialAction::SmileLeft, 0.85f);
    check(closef(face.facialAction(FacialAction::SmileLeft), 0.85f) &&
              face.zygomaticusMajor > 0.5f &&
              face.facialAction(FacialAction::SmileRight) < 1.0e-5f,
          "left smile action synchronizes legacy muscles without activating right");
    face.setFacialAction(FacialAction::SmileRight, 0.30f);
    check(face.facialAction(FacialAction::SmileRight) == 0.30f ||
              closef(face.facialAction(FacialAction::SmileRight), 0.30f),
          "right smile action is independent of left");
    face.blendFacialAction(FacialAction::SmileRight, 0.95f);
    check(closef(face.facialAction(FacialAction::SmileRight), 0.95f),
          "blendFacialAction keeps the maximum continuous action weight");
    face.setFacialAction(FacialAction::BlinkLeft, 1.0f);
    check(face.leftEyelidContact() && !face.rightEyelidContact() &&
              face.effectiveRightEyelidOpen() > 0.4f,
          "left blink action closes only the left eyelid to contact");
    face.setFacialAction(FacialAction::BlinkLeft, 2.0f);
    face.setFacialAction(FacialAction::BrowRaiseRight, -1.0f);
    check(face.facialAction(FacialAction::BlinkLeft) == 1.0f &&
              face.facialAction(FacialAction::BrowRaiseRight) == 0.0f,
          "facial action weights clamp to [0,1]");
    face.resetExpressions();
    bool cleared = true;
    for (size_t i = 0; i < kFacialActionCount; ++i)
        if (face.facialActions[i] != 0.0f) cleared = false;
    check(cleared && face.zygomaticusMajor == 0.0f && face.blinkLeft == 0.0f &&
              face.jawOpen == 0.0f,
          "resetExpressions clears both structured actions and legacy groups");
    face.setExpression(FacialExpression::Happy, 0.8f);
    check(face.facialAction(FacialAction::SmileLeft) > 0.5f &&
              face.zygomaticusMajor > 0.5f &&
              face.facialAction(FacialAction::BrowFurrow) == 0.0f,
          "setExpression composes presets from actions and resets prior state");
    face.blendExpression(FacialExpression::Anger, 0.7f);
    check(face.facialAction(FacialAction::BrowFurrow) > 0.5f &&
              face.facialAction(FacialAction::SmileLeft) > 0.5f,
          "blendExpression combines presets from their action components");
    face.setExpression(FacialExpression::Surprise, 1.0f);
    check(face.frontalis > 0.5f && face.jawOpen > 0.3f &&
              face.effectiveMouthOpen() > 0.15f,
          "surprise preset opens jaw and raises frontalis through actions");
    face.setExpression(FacialExpression::Neutral, 0.0f);
    check(face.expressionIntensity() == 0.0f,
          "neutral expression clears intensity");

    // ── Profile serialization and backwards compatibility ───────────────
    CharacterAnatomyProfile profile = CharacterAnatomyProfile::defaultHuman();
    profile.face.browProminence = 0.78f;
    profile.face.eyeDepth = 0.22f;
    profile.face.noseTipShape = 0.83f;
    profile.face.chinWidth = 0.21f;
    profile.face.faceWidth = 1.14f;
    profile.face.faceHeight = 0.93f;
    profile.face.foreheadHeight = 0.74f;
    profile.face.earProjection = 0.62f;
    profile.face.asymmetry = 0.27f;
    profile.face.setExpression(FacialExpression::Skeptical, 0.75f);
    profile.face.setFacialAction(FacialAction::JawOpen, 0.33f);
    std::string jsonError;
    CharacterAnatomyProfile roundtrip;
    check(roundtrip.fromJson(profile.toJson(), &jsonError),
          "facial action profile JSON round-trips: " + jsonError);
    check(closef(roundtrip.face.browProminence, 0.78f) &&
              closef(roundtrip.face.eyeDepth, 0.22f) &&
              closef(roundtrip.face.noseTipShape, 0.83f) &&
              closef(roundtrip.face.chinWidth, 0.21f) &&
              closef(roundtrip.face.faceWidth, 1.14f) &&
              closef(roundtrip.face.faceHeight, 0.93f) &&
              closef(roundtrip.face.foreheadHeight, 0.74f) &&
              closef(roundtrip.face.earProjection, 0.62f) &&
              closef(roundtrip.face.asymmetry, 0.27f),
          "new structural facial controls serialize and restore");
    bool actionRoundtrip = true;
    for (size_t i = 0; i < kFacialActionCount; ++i) {
        const auto action = static_cast<FacialAction>(i);
        const float expected = profile.face.facialAction(action);
        if (std::abs(roundtrip.face.facialAction(action) - expected) > 1.0e-4f)
            actionRoundtrip = false;
    }
    check(actionRoundtrip &&
              roundtrip.face.facialAction(FacialAction::JawOpen) > 0.3f &&
              roundtrip.face.facialAction(FacialAction::BrowRaiseLeft) > 0.3f,
          "all structured facial action weights serialize and restore");
    const uint64_t profileHashA = profile.contentHash();
    profile.face.setFacialAction(FacialAction::LipProtrude, 0.64f);
    check(profile.contentHash() != profileHashA,
          "facial action edits change the profile hash");
    geojson::Value legacyJson = profile.toJson();
    if (geojson::Value* faceNode = documentJsonMutableMember(legacyJson, "face")) {
        faceNode->object.erase(
            std::remove_if(faceNode->object.begin(), faceNode->object.end(),
                [](const auto& entry) { return entry.first == "actions"; }),
            faceNode->object.end());
    }
    CharacterAnatomyProfile legacyLoaded;
    check(legacyLoaded.fromJson(legacyJson, &jsonError),
          "profile without facial action block still loads: " + jsonError);
    bool legacyActionsZero = true;
    for (size_t i = 0; i < kFacialActionCount; ++i)
        if (legacyLoaded.face.facialActions[i] != 0.0f)
            legacyActionsZero = false;
    check(legacyActionsZero && legacyLoaded.face.zygomaticusMajor > 0.1f &&
              legacyLoaded.face.frontalis > 0.05f,
          "legacy profile JSON loads defaults for absent action block while "
          "preserving legacy muscle weights");

    // ── Coherent facial landmark system ─────────────────────────────────
    CharacterSkeleton skeleton;
    const float faceF = profile.morphology.faceFactor();
    const FacialParameters baseFace;
    const FacialLandmarks lm = FacialLandmarks::derive(baseFace, faceF);
    check(lm.valid() && finiteVec3(lm.vertex) && finiteVec3(lm.glabella) &&
              finiteVec3(lm.nasion) && finiteVec3(lm.nasalTip) &&
              finiteVec3(lm.oralCommissureLeft) &&
              finiteVec3(lm.mentalProminence) &&
              finiteVec3(lm.mandibularAngleRight) &&
              finiteVec3(lm.mastoidRight) && finiteVec3(lm.earBaseRight),
          "facial landmark set is valid and covers midline and paired anchors");
    check(std::abs(lm.eyeLineY - 1.634f) < 0.002f &&
              std::abs(lm.mouthLineY - 1.568f) < 0.002f &&
              lm.nasalTip.y > lm.oralCommissureLeft.y &&
              lm.oralCommissureLeft.y > lm.chinY &&
              lm.vertex.y > lm.foreheadTopY &&
              lm.browRidgeLeft.y > lm.orbitalCenterLeft.y &&
              lm.infraorbitalMarginLeft.y < lm.orbitalCenterLeft.y &&
              lm.mastoidLeft.z < lm.earBaseLeft.z &&
              std::abs(lm.oralCommissureLeft.x + lm.oralCommissureRight.x) < 1.0e-4f &&
              std::abs(lm.browRidgeLeft.y - lm.browRidgeRight.y) < 1.0e-5f,
          "facial landmarks are anatomically ordered and bilaterally coherent");
    check(glm::length(lm.zygomaticProminenceLeft - lm.templeLeft) > 0.02f &&
              glm::length(lm.alarBaseLeft - lm.nasolabialMidLeft) > 0.003f &&
              glm::length(lm.mandibularBodyLeft - lm.mandibularAngleLeft) > 0.02f &&
              glm::length(lm.mandibularAngleLeft - lm.mastoidLeft) > 0.01f,
          "coherent brow/orbit/zygoma/nasal/philtrum/mandible/mastoid chains exist");
    {
        FacialParameters p = baseFace;
        p.faceWidth = 1.22f;
        const FacialLandmarks wide = FacialLandmarks::derive(p, faceF);
        p.faceWidth = 0.82f;
        const FacialLandmarks narrow = FacialLandmarks::derive(p, faceF);
        check(wide.valid() && narrow.valid() &&
                  wide.zygomaticProminenceLeft.x > narrow.zygomaticProminenceLeft.x + 0.004f &&
                  wide.cheekCenterLeft.x > narrow.cheekCenterLeft.x + 0.004f &&
                  wide.earBaseLeft.x > narrow.earBaseLeft.x + 0.004f &&
                  wide.orbitalCenterLeft.x > narrow.orbitalCenterLeft.x + 0.004f &&
                  std::abs(wide.eyeLineY - narrow.eyeLineY) < 1.0e-4f,
              "faceWidth widens paired facial landmarks without shifting eye line");
    }
    {
        FacialParameters p = baseFace;
        p.faceHeight = 1.12f;
        const FacialLandmarks tall = FacialLandmarks::derive(p, faceF);
        p.faceHeight = 0.90f;
        const FacialLandmarks shortFace = FacialLandmarks::derive(p, faceF);
        check(tall.valid() && shortFace.valid() &&
                  tall.vertex.y > shortFace.vertex.y + 0.01f &&
                  tall.chinY < shortFace.chinY - 0.005f &&
                  tall.mouthLineY < shortFace.mouthLineY - 0.002f,
              "faceHeight scales vertex, mouth and chin landmarks coherently");
        p = baseFace;
        p.foreheadHeight = 0.92f;
        const FacialLandmarks highForehead = FacialLandmarks::derive(p, faceF);
        p.foreheadHeight = 0.08f;
        const FacialLandmarks lowForehead = FacialLandmarks::derive(p, faceF);
        check(highForehead.foreheadTopY > lowForehead.foreheadTopY + 0.008f,
              "foreheadHeight raises the forehead/trichion landmark");
    }
    {
        FacialParameters p = baseFace;
        p.browHeight = 0.9f;
        p.browProminence = 0.9f;
        const FacialLandmarks high = FacialLandmarks::derive(p, faceF);
        p.browHeight = 0.1f;
        p.browProminence = 0.1f;
        const FacialLandmarks low = FacialLandmarks::derive(p, faceF);
        check(high.browRidgeLeft.y > low.browRidgeLeft.y + 0.004f &&
                  high.browZ > low.browZ + 0.006f &&
                  high.glabella.y > low.glabella.y &&
                  high.nasion.y > low.nasion.y,
              "brow height/prominence move ridge, glabella and nasion together");
        p = baseFace;
        p.eyeSpacing = 1.3f;
        const FacialLandmarks spaced = FacialLandmarks::derive(p, faceF);
        p.eyeSpacing = 0.78f;
        const FacialLandmarks close = FacialLandmarks::derive(p, faceF);
        check(spaced.orbitalCenterLeft.x > close.orbitalCenterLeft.x + 0.005f &&
                  spaced.orbitalCenterRight.x < close.orbitalCenterRight.x - 0.005f,
              "eyeSpacing moves both orbital centers symmetrically");
        p = baseFace;
        p.eyeDepth = 0.95f;
        const FacialLandmarks deep = FacialLandmarks::derive(p, faceF);
        p.eyeDepth = 0.05f;
        const FacialLandmarks shallow = FacialLandmarks::derive(p, faceF);
        check(deep.orbitalCenterLeft.z < shallow.orbitalCenterLeft.z - 0.002f,
              "eyeDepth recesses the globe center within the orbit");
        p = baseFace;
        p.eyeSocketDepth = 0.9f;
        const FacialLandmarks socketDeep = FacialLandmarks::derive(p, faceF);
        p.eyeSocketDepth = 0.05f;
        const FacialLandmarks socketShallow = FacialLandmarks::derive(p, faceF);
        check(socketDeep.orbitalCenterLeft.z < socketShallow.orbitalCenterLeft.z - 0.002f &&
                  socketDeep.infraorbitalMarginLeft.z < socketShallow.infraorbitalMarginLeft.z,
              "eyeSocketDepth shifts globe and infraorbital rim together");
    }
    {
        FacialParameters p = baseFace;
        p.noseTipProjection = 0.95f;
        p.noseBridgeHeight = 0.9f;
        const FacialLandmarks projected = FacialLandmarks::derive(p, faceF);
        p.noseTipProjection = 0.05f;
        p.noseBridgeHeight = 0.1f;
        const FacialLandmarks flat = FacialLandmarks::derive(p, faceF);
        check(projected.nasalTip.z > flat.nasalTip.z + 0.008f &&
                  projected.nasalBridge.z > flat.nasalBridge.z + 0.004f &&
                  projected.nasalDorsumMid.z > flat.nasalDorsumMid.z + 0.006f,
              "nose tip projection/bridge height advance dorsum and tip coherently");
        p = baseFace;
        p.noseTipRotationDeg = 28.0f;
        const FacialLandmarks rotatedUp = FacialLandmarks::derive(p, faceF);
        p.noseTipRotationDeg = -28.0f;
        const FacialLandmarks rotatedDown = FacialLandmarks::derive(p, faceF);
        check(rotatedDown.nasalTip.y > rotatedUp.nasalTip.y + 0.002f,
              "noseTipRotation rotates tip height around the nasal base");
        p = baseFace;
        p.noseTipShape = 0.95f;
        const FacialLandmarks pointed = FacialLandmarks::derive(p, faceF);
        p.noseTipShape = 0.05f;
        const FacialLandmarks bulbous = FacialLandmarks::derive(p, faceF);
        check(pointed.noseTipHalfWidth < bulbous.noseTipHalfWidth &&
                  pointed.subnasale.y > bulbous.subnasale.y,
              "noseTipShape trades tip width for tip-to-columella length");
        p = baseFace;
        p.nostrilWidth = 0.95f;
        p.nostrilFlare = 0.9f;
        const FacialLandmarks wideNostrils = FacialLandmarks::derive(p, faceF);
        p.nostrilWidth = 0.05f;
        p.nostrilFlare = 0.0f;
        const FacialLandmarks narrowNostrils = FacialLandmarks::derive(p, faceF);
        check(wideNostrils.alarBaseLeft.x > narrowNostrils.alarBaseLeft.x + 0.003f &&
                  wideNostrils.alarHalfWidth > narrowNostrils.alarHalfWidth + 0.003f,
              "nostril width/flare spread the alar base landmarks");
        p = baseFace;
        p.noseBridgeWidth = 0.95f;
        CharacterAnatomyProfile wideBridgeProfile =
            CharacterAnatomyProfile::defaultHuman();
        wideBridgeProfile.microMotionEnabled = false;
        wideBridgeProfile.face = p;
        const auto wideBridgeNose = CharacterAnatomyBuilder::buildRegion(
            skeleton, wideBridgeProfile, CharacterRegion::Nose);
        p.noseBridgeWidth = 0.05f;
        CharacterAnatomyProfile narrowBridgeProfile =
            CharacterAnatomyProfile::defaultHuman();
        narrowBridgeProfile.microMotionEnabled = false;
        narrowBridgeProfile.face = p;
        const auto narrowBridgeNose = CharacterAnatomyBuilder::buildRegion(
            skeleton, narrowBridgeProfile, CharacterRegion::Nose);
        auto dorsumWidth = [](const std::vector<CharacterPrimitive>& list) {
            float best = 0.0f;
            for (const CharacterPrimitive& q : list)
                if (q.layer == AnatomicalLayer::SkinEpidermis &&
                    q.kind == CharacterPrimitiveKind::SweptTube &&
                    q.sweep.size() >= 8 && q.center.x > -0.002f &&
                    q.center.x < 0.002f)
                    best = std::max(best, q.sweep.front().radii.x);
            return best;
        };
        check(!wideBridgeNose.empty() && !narrowBridgeNose.empty() &&
                  wideBridgeNose.size() == narrowBridgeNose.size() &&
                  dorsumWidth(wideBridgeNose) >
                      dorsumWidth(narrowBridgeNose) + 0.0008f,
              "noseBridgeWidth widens the nasal dorsum sweep");
    }
    {
        FacialParameters p = baseFace;
        p.upperLipThickness = 0.9f;
        p.lowerLipThickness = 0.9f;
        p.mouthWidth = 0.9f;
        const FacialLandmarks fullLips = FacialLandmarks::derive(p, faceF);
        p.upperLipThickness = 0.1f;
        p.lowerLipThickness = 0.1f;
        p.mouthWidth = 0.1f;
        const FacialLandmarks thinLips = FacialLandmarks::derive(p, faceF);
        check(fullLips.mouthHalfWidth > thinLips.mouthHalfWidth + 0.004f &&
                  fullLips.oralCommissureLeft.x > thinLips.oralCommissureLeft.x + 0.004f &&
                  fullLips.upperLipBorder.y > thinLips.upperLipBorder.y + 0.002f &&
                  fullLips.lowerLipBorder.y < thinLips.lowerLipBorder.y - 0.002f,
              "lip thickness and mouth width expand vermilion borders and commissures");
        p = baseFace;
        p.chinProjection = 0.95f;
        p.chinHeight = 0.9f;
        p.chinWidth = 0.9f;
        const FacialLandmarks strongChin = FacialLandmarks::derive(p, faceF);
        p.chinProjection = 0.05f;
        p.chinHeight = 0.1f;
        p.chinWidth = 0.1f;
        const FacialLandmarks weakChin = FacialLandmarks::derive(p, faceF);
        check(strongChin.mentalProminence.z > weakChin.mentalProminence.z + 0.006f &&
                  strongChin.chinY < weakChin.chinY - 0.004f &&
                  strongChin.chinHalfWidth > weakChin.chinHalfWidth + 0.002f,
              "chin projection/height/width move the mental landmarks");
        p = baseFace;
        p.jawWidth = 0.9f;
        const FacialLandmarks wideJaw = FacialLandmarks::derive(p, faceF);
        p.jawWidth = 0.1f;
        const FacialLandmarks narrowJaw = FacialLandmarks::derive(p, faceF);
        check(wideJaw.jawHalfWidth > narrowJaw.jawHalfWidth + 0.005f &&
                  wideJaw.mandibularAngleLeft.x > narrowJaw.mandibularAngleLeft.x + 0.005f &&
                  wideJaw.mandibularBodyLeft.x > narrowJaw.mandibularBodyLeft.x + 0.002f,
              "jaw width spreads mandibular body, angle and chin landmarks");
        p = baseFace;
        p.cheekboneProminence = 0.95f;
        p.cheekFullness = 0.95f;
        const FacialLandmarks fullCheeks = FacialLandmarks::derive(p, faceF);
        p.cheekboneProminence = 0.05f;
        p.cheekFullness = 0.05f;
        const FacialLandmarks flatCheeks = FacialLandmarks::derive(p, faceF);
        check(fullCheeks.zygomaticProminenceLeft.x > flatCheeks.zygomaticProminenceLeft.x &&
                  fullCheeks.zygomaticProminenceLeft.z > flatCheeks.zygomaticProminenceLeft.z &&
                  fullCheeks.cheekCenterLeft.z > flatCheeks.cheekCenterLeft.z,
              "cheekbone prominence and cheek fullness advance malar/buccal landmarks");
        p = baseFace;
        p.earPosition = 0.9f;
        const FacialLandmarks highEars = FacialLandmarks::derive(p, faceF);
        p.earPosition = 0.1f;
        const FacialLandmarks lowEars = FacialLandmarks::derive(p, faceF);
        check(highEars.earBaseLeft.y > lowEars.earBaseLeft.y + 0.004f,
              "earPosition raises the ear base landmark");
        p = baseFace;
        p.asymmetry = 0.8f;
        const FacialLandmarks asym = FacialLandmarks::derive(p, faceF);
        check(asym.browRidgeLeft.x > std::abs(asym.browRidgeRight.x) &&
                  asym.zygomaticProminenceLeft.x > std::abs(asym.zygomaticProminenceRight.x) &&
                  asym.earBaseLeft.x > std::abs(asym.earBaseRight.x) &&
                  asym.mandibularAngleLeft.x > std::abs(asym.mandibularAngleRight.x),
              "facial asymmetry shifts paired landmarks with opposite signs");
    }

    // ── Built facial geometry: brows, eyes, nose, mouth, ears, cheeks ────
    CharacterAnatomyProfile base = CharacterAnatomyProfile::defaultHuman();
    base.microMotionEnabled = false;
    const auto allPrims = CharacterAnatomyBuilder::buildAll(skeleton, base);
    check(!allPrims.empty() && allPrims.size() < 5500,
          "facial anatomy builds a bounded analytic primitive set");
    bool allFinite = true;
    for (const CharacterPrimitive& p : allPrims) {
        if (!primitiveFinite(p) || !std::isfinite(p.blendRadius)) {
            allFinite = false;
            break;
        }
    }
    check(allFinite, "all facial anatomy primitives have finite parameters");

    auto countWhere = [](const std::vector<CharacterPrimitive>& list,
                         const std::function<bool(const CharacterPrimitive&)>& fn) {
        int n = 0;
        for (const CharacterPrimitive& p : list) if (fn(p)) ++n;
        return n;
    };
    const auto leftEye =
        CharacterAnatomyBuilder::buildRegion(skeleton, base, CharacterRegion::LeftEye);
    const auto rightEye =
        CharacterAnatomyBuilder::buildRegion(skeleton, base, CharacterRegion::RightEye);
    const int browHairsLeft = countWhere(leftEye, [](const CharacterPrimitive& p) {
        return p.layer == AnatomicalLayer::HairClothing &&
               p.style == CharacterMaterialStyle::Hair && !p.sweep.empty();
    });
    const int browHairsRight = countWhere(rightEye, [](const CharacterPrimitive& p) {
        return p.layer == AnatomicalLayer::HairClothing &&
               p.style == CharacterMaterialStyle::Hair && !p.sweep.empty();
    });
    const int lashesLeft = countWhere(leftEye, [](const CharacterPrimitive& p) {
        return p.style == CharacterMaterialStyle::Eyelash;
    });
    check(browHairsLeft >= 20 && browHairsRight >= 20 &&
              std::abs(browHairsLeft - browHairsRight) <= 2,
          "anatomical directional eyebrow hair geometry exists on both brows");
    check(lashesLeft >= 20,
          "existing procedural eyelash geometry is preserved alongside eyebrows");
    check(countWhere(leftEye, [](const CharacterPrimitive& p) {
              return p.style == CharacterMaterialStyle::EyeSclera &&
                     p.layer == AnatomicalLayer::Eye;
          }) == 1 &&
              countWhere(leftEye, [](const CharacterPrimitive& p) {
                  return p.style == CharacterMaterialStyle::EyeIris;
              }) >= 1 &&
              countWhere(leftEye, [](const CharacterPrimitive& p) {
                  return p.style == CharacterMaterialStyle::Mucosa &&
                         p.surfaceGroup == CharacterSurfaceGroupId::kMucosaEye;
              }) >= 1,
          "eye globe, iris and mucosal waterline/tearline anatomy are preserved");
    const CharacterPrimitive* leftSclera = nullptr;
    for (const CharacterPrimitive& p : leftEye)
        if (p.style == CharacterMaterialStyle::EyeSclera &&
            p.layer == AnatomicalLayer::Eye) {
            leftSclera = &p;
            break;
        }
    check(leftSclera && glm::length(leftSclera->center -
                                    lm.orbitalCenterLeft) < 2.0e-4f,
          "eye globe is positioned at the orbital landmark center");
    auto meanBrowY = [](const std::vector<CharacterPrimitive>& list) {
        float sum = 0.0f;
        int n = 0;
        for (const CharacterPrimitive& p : list) {
            if (p.layer != AnatomicalLayer::HairClothing ||
                p.style != CharacterMaterialStyle::Hair || p.sweep.empty())
                continue;
            for (const CharacterSweepSample& s : p.sweep) {
                sum += p.center.y + s.position.y;
                ++n;
            }
        }
        return n > 0 ? sum / static_cast<float>(n) : 0.0f;
    };
    const float defaultBrowYLeft = meanBrowY(leftEye);
    const float defaultBrowYRight = meanBrowY(rightEye);
    check(std::abs(defaultBrowYLeft - lm.browRidgeLeft.y) < 0.012f &&
              std::abs(defaultBrowYRight - lm.browRidgeRight.y) < 0.012f,
          "eyebrow hair rows are rooted on the supraorbital ridge landmarks");
    {
        CharacterAnatomyProfile raised = base;
        raised.face.setFacialAction(FacialAction::BrowRaiseLeft, 0.95f);
        const auto raisedLeft = CharacterAnatomyBuilder::buildRegion(
            skeleton, raised, CharacterRegion::LeftEye);
        const auto raisedRight = CharacterAnatomyBuilder::buildRegion(
            skeleton, raised, CharacterRegion::RightEye);
        check(meanBrowY(raisedLeft) > defaultBrowYLeft + 0.004f &&
                  std::abs(meanBrowY(raisedRight) - defaultBrowYRight) < 2.0e-4f,
              "unilateral brow raise lifts only the left eyebrow hair rows");
        raised.face.resetExpressions();
        raised.face.browProminence = 0.95f;
        const auto prominent = CharacterAnatomyBuilder::buildRegion(
            skeleton, raised, CharacterRegion::LeftEye);
        auto meanBrowZ = [](const std::vector<CharacterPrimitive>& list) {
            float sum = 0.0f; int n = 0;
            for (const CharacterPrimitive& p : list) {
                if (p.layer != AnatomicalLayer::HairClothing ||
                    p.style != CharacterMaterialStyle::Hair || p.sweep.empty())
                    continue;
                for (const CharacterSweepSample& s : p.sweep) {
                    sum += p.center.z + s.position.z; ++n;
                }
            }
            return n > 0 ? sum / static_cast<float>(n) : 0.0f;
        };
        raised.face.browProminence = 0.1f;
        const auto flat = CharacterAnatomyBuilder::buildRegion(
            skeleton, raised, CharacterRegion::LeftEye);
        check(meanBrowZ(prominent) > meanBrowZ(flat) + 0.004f,
              "brow prominence advances eyebrow geometry on the brow ridge");
    }

    // Nose: continuous dorsum, alar wings, columella, cartilage, CSG nostrils.
    const auto nose = CharacterAnatomyBuilder::buildRegion(
        skeleton, base, CharacterRegion::Nose);
    const auto noseCuts = filterPrimitives(nose, [](const CharacterPrimitive& p) {
        return p.subtractive;
    });
    check(noseCuts.size() == 2 &&
              noseCuts[0]->kind == CharacterPrimitiveKind::Ellipsoid &&
              noseCuts[1]->kind == CharacterPrimitiveKind::Ellipsoid &&
              noseCuts[0]->center.x * noseCuts[1]->center.x < 0.0f &&
              std::abs(noseCuts[0]->center.x + noseCuts[1]->center.x) < 1.0e-4f,
          "nose has paired CSG subtractive nostril openings on both sides");
    check(!noseCuts.empty() &&
              closef(noseCuts[0]->center.y, lm.subnasale.y + 0.0018f, 0.0015f),
          "nostril openings sit anatomically at the nasal base");
    int noseVestibules = 0, noseSkinSweeps = 0, noseCartilage = 0;
    for (const CharacterPrimitive& p : nose) {
        if (p.style == CharacterMaterialStyle::Mucosa &&
            p.surfaceGroup == CharacterSurfaceGroupId::kNasalVestibule)
            ++noseVestibules;
        if (p.layer == AnatomicalLayer::SkinEpidermis &&
            p.style == CharacterMaterialStyle::SkinEpidermis &&
            p.kind == CharacterPrimitiveKind::SweptTube)
            ++noseSkinSweeps;
        if (p.layer == AnatomicalLayer::FacialFatCartilage)
            ++noseCartilage;
    }
    check(noseVestibules == 2 &&
              noseSkinSweeps >= 7 && noseCartilage >= 4,
          "continuous nasal dorsum/tip/alar/columella sweeps, cartilage and "
          "recessed mucosal vestibules exist");
    {
        CharacterAnatomyProfile flared = base;
        flared.face.setFacialAction(FacialAction::NostrilFlareLeft, 0.95f);
        const auto flareNose = CharacterAnatomyBuilder::buildRegion(
            skeleton, flared, CharacterRegion::Nose);
        bool leftAlarMoved = false, rightAlarMoved = false;
        auto findAlar = [](const std::vector<CharacterPrimitive>& list, int sign) {
            const CharacterPrimitive* best = nullptr;
            for (const CharacterPrimitive& p : list) {
                if (p.style != CharacterMaterialStyle::SkinEpidermis ||
                    p.kind != CharacterPrimitiveKind::Ellipsoid ||
                    p.center.x * sign <= 0.0f) continue;
                if (p.center.y > 1.59f && p.center.y < 1.60f &&
                    p.radii.x > 0.003f && p.radii.z > 0.004f) {
                    if (!best || std::abs(p.center.x) > std::abs(best->center.x))
                        best = &p;
                }
            }
            return best;
        };
        const CharacterPrimitive* defL = findAlar(nose, 1);
        const CharacterPrimitive* defR = findAlar(nose, -1);
        const CharacterPrimitive* flL = findAlar(flareNose, 1);
        const CharacterPrimitive* flR = findAlar(flareNose, -1);
        if (defL && defR && flL && flR) {
            leftAlarMoved = std::abs(flL->center.x) >
                            std::abs(defL->center.x) + 0.0004f;
            rightAlarMoved = glm::length(flR->center - defR->center) > 0.0004f;
        }
        check(leftAlarMoved && !rightAlarMoved,
              "unilateral nostril flare expands only the left alar wing");
        flared = base;
        flared.face.setFacialAction(FacialAction::NoseWrinkle, 0.9f);
        const auto wrinkled = CharacterAnatomyBuilder::buildRegion(
            skeleton, flared, CharacterRegion::Nose);
        check(wrinkled.size() > nose.size(),
              "nose wrinkle action adds transverse nasal skin folds");
    }

    // Mouth: vermilion, Cupid's bow, mucosa, CSG oral cavity, teeth/tongue.
    const auto mouth = CharacterAnatomyBuilder::buildRegion(
        skeleton, base, CharacterRegion::Mouth);
    const auto mouthCuts = filterPrimitives(mouth, [](const CharacterPrimitive& p) {
        return p.subtractive && p.layer == AnatomicalLayer::SkinEpidermis &&
               p.style == CharacterMaterialStyle::SkinEpidermis;
    });
    const auto lipUpper = filterPrimitives(mouth, [](const CharacterPrimitive& p) {
        return p.style == CharacterMaterialStyle::LipVermilion &&
               p.surfaceGroup == CharacterSurfaceGroupId::kLipUpper;
    });
    const auto lipLower = filterPrimitives(mouth, [](const CharacterPrimitive& p) {
        return p.style == CharacterMaterialStyle::LipVermilion &&
               p.surfaceGroup == CharacterSurfaceGroupId::kLipLower;
    });
    check(lipUpper.size() == 1 && lipLower.size() == 1 &&
              lipUpper[0]->sweep.size() >= 15 &&
              lipLower[0]->sweep.size() >= 15,
          "upper/lower vermilion lips are continuous sculpted sweeps with "
          "distinct LipVermilion material style");
    if (!lipUpper.empty() && !lipLower.empty()) {
        const CharacterPrimitive& up = *lipUpper[0];
        const CharacterPrimitive& low = *lipLower[0];
        // Locate central dip and paramedian Cupid's-bow peaks along the arc.
        auto sampleAtX = [](const CharacterPrimitive& p, float x) {
            const CharacterSweepSample* best = nullptr;
            float bestD = 1.0e9f;
            for (const CharacterSweepSample& s : p.sweep) {
                const float d = std::abs(p.center.x + s.position.x - x);
                if (d < bestD) { bestD = d; best = &s; }
            }
            return best;
        };
        float peak = 0.0f;
        const float targetX = 0.24f * 0.023f;
        for (const CharacterSweepSample& s : up.sweep) {
            const float x = std::abs(up.center.x + s.position.x);
            if (std::abs(x - targetX) < 0.0015f)
                peak = std::max(peak, up.center.y + s.position.y + s.radii.x);
        }
        const CharacterSweepSample* center = sampleAtX(up, 0.0f);
        const float centerTop = center
            ? up.center.y + center->position.y + center->radii.x : 0.0f;
        check(peak > centerTop + 0.0002f,
              "upper lip vermilion forms a Cupid's bow with paramedian peaks");
        check(low.center.y < up.center.y &&
                  low.center.z > lm.lipCenterZ - 0.005f,
              "lower lip sits below the upper lip and aligns to the lip plane");
    }
    check(mouthCuts.size() == 1 &&
              mouthCuts[0]->kind == CharacterPrimitiveKind::Ellipsoid &&
              mouthCuts[0]->center.z < lm.lipCenterZ,
          "genuine CSG oral cavity cut is carved behind the vermilion");
    int oralCavityPrims = 0, teeth = 0, upperTeeth = 0, lowerTeeth = 0;
    int gums = 0, tonguePrims = 0, upperGums = 0, lowerGums = 0;
    for (const CharacterPrimitive& p : mouth) {
        if (p.style == CharacterMaterialStyle::Mucosa &&
            p.surfaceGroup == CharacterSurfaceGroupId::kOralCavity)
            ++oralCavityPrims;
        if (p.style == CharacterMaterialStyle::Teeth &&
            p.layer == AnatomicalLayer::TeethGums) {
            ++teeth;
            if (p.surfaceGroup == CharacterSurfaceGroupId::kUpperDentalArch)
                ++upperTeeth;
            if (p.surfaceGroup == CharacterSurfaceGroupId::kLowerDentalArch)
                ++lowerTeeth;
        }
        if (p.style == CharacterMaterialStyle::Gums) {
            ++gums;
            if (p.surfaceGroup == CharacterSurfaceGroupId::kGumsUpper)
                ++upperGums;
            if (p.surfaceGroup == CharacterSurfaceGroupId::kGumsLower)
                ++lowerGums;
        }
        if (p.style == CharacterMaterialStyle::Tongue &&
            p.surfaceGroup == CharacterSurfaceGroupId::kTongue)
            ++tonguePrims;
    }
    check(oralCavityPrims >= 3, "oral cavity wall and palatal mucosa exist");
    check(teeth == 32 && upperTeeth == 16 && lowerTeeth == 16,
          "curved dental arches carry 16 upper and 16 lower permanent teeth");
    check(gums == 2 && upperGums == 1 && lowerGums == 1 &&
              tonguePrims == 1,
          "upper/lower gingival arches and curved tongue exist");
    {
        CharacterAnatomyProfile open = base;
        open.face.setFacialAction(FacialAction::JawOpen, 1.0f);
        open.face.setFacialAction(FacialAction::LowerLipDepress, 0.4f);
        const auto openMouth = CharacterAnatomyBuilder::buildRegion(
            skeleton, open, CharacterRegion::Mouth);
        const auto openCuts = filterPrimitives(openMouth,
            [](const CharacterPrimitive& p) { return p.subtractive; });
        check(!mouthCuts.empty() && !openCuts.empty() &&
                  openCuts[0]->radii.y > mouthCuts[0]->radii.y * 1.8f,
              "oral cavity CSG cut expands substantially with jaw opening");
        auto lipSweepHalfWidth = [](const std::vector<CharacterPrimitive>& list) {
            float extent = 0.0f;
            for (const CharacterPrimitive& p : list) {
                if (p.style != CharacterMaterialStyle::LipVermilion) continue;
                for (const CharacterSweepSample& s : p.sweep)
                    extent = std::max(extent,
                        std::abs(p.center.x + s.position.x));
            }
            return extent;
        };
        check(lipSweepHalfWidth(mouth) > 0.020f &&
                  lipSweepHalfWidth(openMouth) > 0.020f,
              "vermilion lip sweeps span the mouth width");
        // Full build: jaw rotation moves lower teeth and lower lip, not upper.
        const auto fullClosed = CharacterAnatomyBuilder::buildAll(skeleton, base);
        const auto fullOpen = CharacterAnatomyBuilder::buildAll(skeleton, open);
        glm::vec3 upperBefore(0.0f), upperAfter(0.0f), lowerBefore(0.0f),
                   lowerAfter(0.0f);
        int upperCount = 0, lowerCount = 0;
        auto accumulateTeeth = [](const std::vector<CharacterPrimitive>& list,
                                  CharacterBoneId bone, glm::vec3& sum, int& n) {
            for (const CharacterPrimitive& p : list) {
                if (p.style == CharacterMaterialStyle::Teeth &&
                    p.layer == AnatomicalLayer::TeethGums && p.bone == bone) {
                    sum += p.center;
                    ++n;
                }
            }
        };
        accumulateTeeth(fullClosed, CharacterBoneId::Skull, upperBefore, upperCount);
        int upperAfterCount = 0, lowerAfterCount = 0;
        accumulateTeeth(fullOpen, CharacterBoneId::Skull, upperAfter, upperAfterCount);
        accumulateTeeth(fullClosed, CharacterBoneId::Mandible, lowerBefore, lowerCount);
        accumulateTeeth(fullOpen, CharacterBoneId::Mandible, lowerAfter, lowerAfterCount);
        const float upperShift = upperCount > 0
            ? glm::length((upperAfter - upperBefore) / static_cast<float>(upperCount))
            : 1.0f;
        const float lowerShift = lowerCount > 0
            ? glm::length((lowerAfter - lowerBefore) / static_cast<float>(lowerCount))
            : 0.0f;
        check(upperCount == 16 && lowerCount == 16 &&
                  upperAfterCount == 16 && lowerAfterCount == 16 &&
                  upperShift < 1.0e-5f && lowerShift > 0.001f,
              "jaw opening rotates the mandible lower teeth while maxillary teeth "
              "remain anchored to the skull");
    }
    {
        CharacterAnatomyProfile wide = base;
        wide.face.setFacialAction(FacialAction::MouthWiden, 0.9f);
        const auto wideMouth = CharacterAnatomyBuilder::buildRegion(
            skeleton, wide, CharacterRegion::Mouth);
        auto maxLipX = [](const std::vector<CharacterPrimitive>& list) {
            float m = 0.0f;
            for (const CharacterPrimitive& p : list)
                if (p.style == CharacterMaterialStyle::LipVermilion &&
                    !p.sweep.empty())
                    for (const CharacterSweepSample& s : p.sweep)
                        m = std::max(m, std::abs(p.center.x + s.position.x));
            return m;
        };
        check(maxLipX(wideMouth) > maxLipX(mouth) + 0.0010f,
              "mouth-widen action stretches the vermilion lip sweeps");
        wide = base;
        wide.face.setFacialAction(FacialAction::LipProtrude, 0.9f);
        const auto pucker = CharacterAnatomyBuilder::buildRegion(
            skeleton, wide, CharacterRegion::Mouth);
        float defaultLipZ = 0.0f, puckerLipZ = 0.0f;
        for (const CharacterPrimitive& p : mouth)
            if (p.style == CharacterMaterialStyle::LipVermilion)
                defaultLipZ = std::max(defaultLipZ, p.center.z);
        for (const CharacterPrimitive& p : pucker)
            if (p.style == CharacterMaterialStyle::LipVermilion)
                puckerLipZ = std::max(puckerLipZ, p.center.z);
        check(puckerLipZ > defaultLipZ + 0.0015f,
              "lip-protrude action advances the vermilion surface");
    }

    // Ears: helix, antihelix/crura, concha, tragus, antitragus, lobule, canal.
    for (int sign : {1, -1}) {
        const CharacterRegion region = sign > 0 ? CharacterRegion::LeftEar
                                                : CharacterRegion::RightEar;
        const auto ear = CharacterAnatomyBuilder::buildRegion(
            skeleton, base, region);
        const auto earCuts = filterPrimitives(ear, [](const CharacterPrimitive& p) {
            return p.subtractive;
        });
        check(earCuts.size() == 2 &&
                  earCuts[0]->center.x * sign > 0.0f &&
                  earCuts[1]->center.x * sign > 0.0f,
              "each ear has CSG concha and auditory canal recesses");
        const CharacterPrimitive* conchaCut = nullptr;
        const CharacterPrimitive* canalCut = nullptr;
        for (const CharacterPrimitive* cut : earCuts) {
            if (cut->radii.y > 0.006f) conchaCut = cut;
            else canalCut = cut;
        }
        check(conchaCut && canalCut &&
                  conchaCut->radii.y > canalCut->radii.y * 2.0f,
              "concha bowl cut is substantially larger than canal cut");
        int skinSweeps = 0, cartilage = 0, canalLining = 0, earEllipsoids = 0;
        for (const CharacterPrimitive& p : ear) {
            if (p.layer == AnatomicalLayer::SkinEpidermis &&
                p.style == CharacterMaterialStyle::SkinEpidermis &&
                p.kind == CharacterPrimitiveKind::SweptTube)
                ++skinSweeps;
            if (p.layer == AnatomicalLayer::FacialFatCartilage) ++cartilage;
            if (p.layer == AnatomicalLayer::SkinDermis &&
                (p.surfaceGroup == CharacterSurfaceGroupId::kEarCanalLeft ||
                 p.surfaceGroup == CharacterSurfaceGroupId::kEarCanalRight))
                ++canalLining;
            if (p.style == CharacterMaterialStyle::SkinEpidermis &&
                p.kind == CharacterPrimitiveKind::Ellipsoid)
                ++earEllipsoids;
        }
        check(skinSweeps >= 4 && cartilage >= 1 && canalLining == 1 &&
                  earEllipsoids >= 4,
              "ear anatomy includes helix/antihelix/crura sweeps, shell/tragus/"
              "antitragus/lobule ellipsoids, cartilage and canal lining");
        // Identify ear shell ellipsoid and verify CSG cavities in the model.
        const CharacterPrimitive* shell = nullptr;
        for (const CharacterPrimitive& p : ear) {
            if (p.style == CharacterMaterialStyle::SkinEpidermis &&
                p.kind == CharacterPrimitiveKind::Ellipsoid &&
                p.radii.x > 0.005f && p.radii.y > 0.02f) {
                shell = &p;
                break;
            }
        }
        check(shell != nullptr, "integrated external ear shell exists");
    }
    {
        CharacterAnatomyProfile big = base;
        big.face.earSize = 0.95f;
        big.face.earProjection = 0.9f;
        const auto bigEar = CharacterAnatomyBuilder::buildRegion(
            skeleton, big, CharacterRegion::LeftEar);
        big.face.earSize = 0.05f;
        big.face.earProjection = 0.05f;
        const auto smallEar = CharacterAnatomyBuilder::buildRegion(
            skeleton, big, CharacterRegion::LeftEar);
        glm::vec3 bigMin, bigMax, smallMin, smallMax;
        computeBounds(bigEar, &bigMin, &bigMax);
        computeBounds(smallEar, &smallMin, &smallMax);
        check(bigMax.y - bigMin.y > smallMax.y - smallMin.y + 0.004f &&
                  bigMax.x > smallMax.x + 0.003f,
              "ear size and projection scale/project the external ear geometry");
    }

    // Cheeks/jaw/chin/brow structural controls drive landmark geometry.
    {
        CharacterAnatomyProfile wide = base;
        wide.face.faceWidth = 1.2f;
        const auto wideEye = CharacterAnatomyBuilder::buildRegion(
            skeleton, wide, CharacterRegion::LeftEye);
        const CharacterPrimitive* wideSclera = nullptr;
        for (const CharacterPrimitive& p : wideEye)
            if (p.style == CharacterMaterialStyle::EyeSclera &&
                p.layer == AnatomicalLayer::Eye)
                wideSclera = &p;
        check(leftSclera && wideSclera &&
                  wideSclera->center.x > leftSclera->center.x + 0.003f,
              "face width moves eye geometry with the landmark skeleton");
        wide = base;
        wide.face.eyeDepth = 0.95f;
        const auto deepEye = CharacterAnatomyBuilder::buildRegion(
            skeleton, wide, CharacterRegion::LeftEye);
        const CharacterPrimitive* deepSclera = nullptr;
        for (const CharacterPrimitive& p : deepEye)
            if (p.style == CharacterMaterialStyle::EyeSclera &&
                p.layer == AnatomicalLayer::Eye)
                deepSclera = &p;
        check(leftSclera && deepSclera &&
                  deepSclera->center.z < leftSclera->center.z - 0.001f,
              "eye depth recesses eye geometry inside the socket");
        wide = base;
        wide.face.earProjection = 0.9f;
        const auto projectedEar = CharacterAnatomyBuilder::buildRegion(
            skeleton, wide, CharacterRegion::LeftEar);
        glm::vec3 baseMin, baseMax, projMin, projMax;
        const auto baseEar = CharacterAnatomyBuilder::buildRegion(
            skeleton, base, CharacterRegion::LeftEar);
        computeBounds(baseEar, &baseMin, &baseMax);
        computeBounds(projectedEar, &projMin, &projMax);
        check(projMax.x > baseMax.x + 0.002f,
              "ear projection moves the ear laterally from the mastoid");
    }

    // ── CSG mouth/ear regions, Lipschitz and CPU/GPU packed parity ───────
    const uint32_t skinOnlyMask = anatomicalLayerBit(
        AnatomicalLayer::SkinEpidermis);
    std::vector<CharacterPrimitive> skinDomain;
    for (const CharacterPrimitive& p : allPrims) {
        if (p.layer == AnatomicalLayer::SkinEpidermis &&
            p.style == CharacterMaterialStyle::SkinEpidermis)
            skinDomain.push_back(p);
    }
    CharacterSdfModel skinModel;
    skinModel.build(skinDomain);
    bool nostrilCarved = noseCuts.size() == 2;
    bool nostrilRimSkin = false;
    for (const CharacterPrimitive* cut : noseCuts) {
        const float hole = skinModel.evaluate(cut->center, skinOnlyMask);
        if (!(hole > 1.0e-5f)) nostrilCarved = false;
        const int side = cut->center.x > 0.0f ? 1 : -1;
        for (const CharacterPrimitive& p : nose) {
            if (p.style == CharacterMaterialStyle::SkinEpidermis &&
                p.kind == CharacterPrimitiveKind::Ellipsoid &&
                p.center.x * side > 0.0f && p.radii.x > 0.003f &&
                p.center.y > 1.59f && p.center.y < 1.60f &&
                p.radii.z > 0.004f) {
                if (skinModel.evaluate(p.center, skinOnlyMask) < -1.0e-4f)
                    nostrilRimSkin = true;
                break;
            }
        }
    }
    check(nostrilCarved && nostrilRimSkin,
          "CSG nostril openings are genuinely carved air cavities surrounded "
          "by intact alar skin");
    bool mouthCarved = false;
    if (!mouthCuts.empty()) {
        const float hole = skinModel.evaluate(mouthCuts[0]->center, skinOnlyMask);
        mouthCarved = hole > 1.0e-4f;
    }
    check(mouthCarved,
          "CSG oral cavity cut is genuinely open through the skin domain");
    for (int sign : {1, -1}) {
        const CharacterRegion region = sign > 0 ? CharacterRegion::LeftEar
                                                : CharacterRegion::RightEar;
        const auto ear = CharacterAnatomyBuilder::buildRegion(
            skeleton, base, region);
        bool bothCutsHole = true, shellSkin = false;
        int earCutCount = 0;
        for (const CharacterPrimitive& p : ear) {
            if (!p.subtractive) continue;
            ++earCutCount;
            if (!(skinModel.evaluate(p.center, skinOnlyMask) > 1.0e-5f))
                bothCutsHole = false;
            for (const CharacterPrimitive& q : ear) {
                if (q.subtractive) continue;
                if (q.style == CharacterMaterialStyle::SkinEpidermis &&
                    q.kind == CharacterPrimitiveKind::Ellipsoid &&
                    q.radii.x > 0.005f && q.radii.y > 0.02f &&
                    skinModel.evaluate(q.center, skinOnlyMask) < -1.0e-4f)
                    shellSkin = true;
            }
        }
        check(earCutCount == 2 && bothCutsHole && shellSkin,
              "both ear concha and canal cuts are genuine CSG recesses inside "
              "the shell");
    }
    int totalCuts = countWhere(allPrims, [](const CharacterPrimitive& p) {
        return p.subtractive && p.layer == AnatomicalLayer::SkinEpidermis;
    });
    check(totalCuts == 7,
          "all facial CSG recess cuts fit the compact 8-cut GPU budget");

    std::vector<glm::vec4> gpuWords;
    CharacterSdfPackedField packedField;
    CharacterSdfModel fullModel;
    fullModel.build(allPrims);
    fullModel.packGpuWords(gpuWords, packedField);
    check(packedField.valid && !gpuWords.empty(),
          "facial field packs into GPU word records");
    bool packedCutMeta = false, cutRangeValid = true;
    if (packedField.groupOffset + packedField.groupCount * 4u <= gpuWords.size()) {
        for (uint32_t g = 0; g < packedField.groupCount; ++g) {
            const glm::vec4 meta =
                gpuWords[packedField.groupOffset + g * 4u + 3u];
            const uint32_t packed = static_cast<uint32_t>(meta.w + 0.5f);
            const uint32_t cutStart = packed >> 8u;
            const uint32_t cutCount = packed & 0xffu;
            if (cutCount > 0u) {
                if (cutCount == static_cast<uint32_t>(totalCuts))
                    packedCutMeta = true;
                if (cutStart + cutCount > packedField.primitiveCount ||
                    cutStart * 7u + cutCount * 7u >
                        gpuWords.size() - packedField.sweepOffset)
                    cutRangeValid = false;
            } else if (cutStart != 0u) {
                cutRangeValid = false;
            }
        }
    }
    check(packedCutMeta && cutRangeValid,
          "packed GPU group metadata carries a valid subtractive cut range");
    bool packedParity = true;
    std::vector<glm::vec3> probePoints;
    for (const CharacterPrimitive* cut : noseCuts) {
        probePoints.push_back(cut->center);
        probePoints.push_back(cut->center + glm::vec3(0.0f, 0.0f, 0.008f));
    }
    if (!mouthCuts.empty()) {
        probePoints.push_back(mouthCuts[0]->center);
        probePoints.push_back({0.0f, lm.mouthLineY, lm.lipCenterZ});
    }
    for (const CharacterPrimitive& p : allPrims) {
        if (p.subtractive &&
            (p.region == CharacterRegion::LeftEar ||
             p.region == CharacterRegion::RightEar))
            probePoints.push_back(p.center);
    }
    probePoints.push_back({0.0f, lm.nasalTip.y, lm.nasalTip.z + 0.015f});
    probePoints.push_back({lm.cheekCenterLeft.x, lm.cheekCenterLeft.y,
                           0.095f});
    probePoints.push_back({lm.earBaseLeft.x + 0.006f, lm.earBaseLeft.y, 0.0f});
    for (const glm::vec3& pt : probePoints) {
        const float direct = fullModel.evaluate(pt, kAllAnatomicalLayersMask);
        CharacterMaterialStyle packedStyle = CharacterMaterialStyle::Skin;
        AnatomicalLayer packedLayer = AnatomicalLayer::SkinEpidermis;
        uint32_t packedGroup = 0u;
        const float packed = CharacterSdfModel::evaluatePackedWords(
            gpuWords, packedField, pt, kAllAnatomicalLayersMask, &packedStyle,
            &packedLayer, &packedGroup);
        if (!std::isfinite(direct) || !std::isfinite(packed) ||
            std::abs(direct - packed) > 2.0e-4f)
            packedParity = false;
    }
    check(packedParity,
          "packed GPU layout evaluates CSG cuts with CPU/GPU SDF parity");
    bool lipschitzOk = true;
    const float step = 0.0008f;
    std::vector<glm::vec3> lipProbes = {{0.006f, 1.610f, 0.090f}};
    for (const CharacterPrimitive& p : allPrims)
        if (p.subtractive) lipProbes.push_back(p.center);
    for (const glm::vec3& basePoint : lipProbes) {
        const float baseValue = skinModel.evaluate(basePoint, skinOnlyMask);
        for (int axis = 0; axis < 3; ++axis) {
            for (int sgn : {-1, 1}) {
                glm::vec3 q = basePoint;
                q[axis] += sgn * step;
                const float v = skinModel.evaluate(q, skinOnlyMask);
                if (std::abs(v - baseValue) > step * 1.30f + 1.0e-4f)
                    lipschitzOk = false;
            }
        }
    }
    check(lipschitzOk,
          "cut facial SDF remains bounded-1-Lipschitz around every cut");

    // ── Extended facial muscles and non-straight circular muscles ───────
    const auto muscles = MuscleCatalogue::createDefaultHuman();
    const char* newMuscles[] = {"muscle.corrugator_supercilii.left",
        "muscle.corrugator_supercilii.right", "muscle.procerus",
        "muscle.levator_labii_superioris.left",
        "muscle.levator_labii_superioris.right",
        "muscle.levator_labii_superioris_alaeque_nasi.left",
        "muscle.levator_labii_superioris_alaeque_nasi.right",
        "muscle.levator_anguli_oris.left", "muscle.levator_anguli_oris.right",
        "muscle.depressor_labii_inferioris.left",
        "muscle.depressor_labii_inferioris.right"};
    bool newMuscleRoutesValid = true;
    for (const char* id : newMuscles) {
        const MuscleDefinition* m = MuscleCatalogue::find(muscles, id);
        if (!m || m->restPath.size() < 4 || !m->valid() ||
            m->originAttachmentExtent.x <= 0.0f ||
            m->insertionAttachmentExtent.x <= 0.0f)
            newMuscleRoutesValid = false;
    }
    check(newMuscleRoutesValid && muscles.size() == 366,
          "corrugator, procerus, levator labii superioris/alaeque nasi/anguli "
          "oris and depressor labii inferioris muscles exist with routes");
    const char* circularIds[] = {"muscle.orbicularis_oculi.left",
                                 "muscle.orbicularis_oculi.right",
                                 "muscle.orbicularis_oris.left",
                                 "muscle.orbicularis_oris.right"};
    bool circularCurved = true;
    for (const char* id : circularIds) {
        const MuscleDefinition* m = MuscleCatalogue::find(muscles, id);
        if (!m || m->restPath.size() < 4) { circularCurved = false; continue; }
        const glm::vec3 chord = m->restPath.back() - m->restPath.front();
        float maxDev = 0.0f;
        for (const glm::vec3& p : m->restPath) {
            const float len2 = glm::dot(chord, chord);
            const float t = len2 > 1.0e-8f
                ? std::clamp(glm::dot(p - m->restPath.front(), chord) / len2,
                             0.0f, 1.0f) : 0.0f;
            maxDev = std::max(maxDev,
                glm::length(p - (m->restPath.front() + chord * t)));
        }
        if (maxDev < 0.0020f) circularCurved = false;
    }
    check(circularCurved,
          "orbicularis oculi and orbicularis oris follow curved non-straight paths");

    // ── Expression geometry actually deforms face primitives ─────────────
    {
        auto faceFingerprint = [&](const FacialParameters& fp) {
            CharacterAnatomyProfile p = base;
            p.face = fp;
            const auto prims = CharacterAnatomyBuilder::buildRegion(
                skeleton, p, CharacterRegion::Mouth);
            double acc = 0.0;
            for (const CharacterPrimitive& q : prims) {
                if (q.layer != AnatomicalLayer::SkinEpidermis &&
                    q.layer != AnatomicalLayer::HairClothing) continue;
                acc += q.center.x * 0.13 + q.center.y * 17.0 +
                       q.center.z * 31.0 + q.radii.x * 7.0;
                for (const CharacterSweepSample& s : q.sweep)
                    acc += s.position.y * 5.0 + s.radii.x * 3.0;
            }
            return acc;
        };
        const FacialParameters neutral;
        const double neutralFp = faceFingerprint(neutral);
        bool allPresetsDeform = true;
        for (size_t i = 1; i < kFacialExpressionCount; ++i) {
            FacialParameters fp;
            fp.setExpression(static_cast<FacialExpression>(i), 1.0f);
            if (std::abs(faceFingerprint(fp) - neutralFp) < 1.0e-6)
                allPresetsDeform = false;
        }
        check(allPresetsDeform,
              "every facial expression preset deforms mouth/face geometry");
        FacialParameters leftSmile, rightSmile;
        leftSmile.setFacialAction(FacialAction::SmileLeft, 1.0f);
        rightSmile.setFacialAction(FacialAction::SmileRight, 1.0f);
        check(std::abs(faceFingerprint(leftSmile) -
                       faceFingerprint(rightSmile)) > 1.0e-5,
              "left/right smile actions produce distinct facial geometry");
        // Compute actual left/right tip geometry shift for unilateral smile.
        auto lipCornerYs = [&](const FacialParameters& fp) {
            CharacterAnatomyProfile p = base;
            p.face = fp;
            const auto prims = CharacterAnatomyBuilder::buildRegion(
                skeleton, p, CharacterRegion::Mouth);
            std::pair<float, float> corners{0.0f, 0.0f};
            for (const CharacterPrimitive& q : prims) {
                if (q.style != CharacterMaterialStyle::LipVermilion ||
                    q.surfaceGroup != CharacterSurfaceGroupId::kLipUpper ||
                    q.sweep.empty()) continue;
                const CharacterSweepSample& a = q.sweep.front();
                const CharacterSweepSample& b = q.sweep.back();
                const float ya = q.center.y + a.position.y;
                const float yb = q.center.y + b.position.y;
                if (q.center.x + a.position.x <= q.center.x + b.position.x)
                    corners = {ya, yb};
                else
                    corners = {yb, ya};
            }
            return corners;
        };
        const auto neutralCorners = lipCornerYs(neutral);
        const auto leftCorners = lipCornerYs(leftSmile);
        const auto rightCorners = lipCornerYs(rightSmile);
        check(leftCorners.second > neutralCorners.second + 0.001f &&
                  rightCorners.first > neutralCorners.first + 0.001f &&
                  std::abs(leftCorners.first - neutralCorners.first) < 0.0008f &&
                  std::abs(rightCorners.second - neutralCorners.second) < 0.0008f,
              "unilateral smile lifts only its own commissure geometry");
        auto lipExtents = [&](const FacialParameters& fp) {
            CharacterAnatomyProfile p = base;
            p.face = fp;
            const auto prims = CharacterAnatomyBuilder::buildRegion(
                skeleton, p, CharacterRegion::Mouth);
            float minX = 1.0f, maxX = -1.0f;
            for (const CharacterPrimitive& q : prims) {
                if (q.style != CharacterMaterialStyle::LipVermilion) continue;
                for (const CharacterSweepSample& sample : q.sweep) {
                    const float x = q.center.x + sample.position.x;
                    minX = std::min(minX, x);
                    maxX = std::max(maxX, x);
                }
            }
            return std::pair<float, float>{minX, maxX};
        };
        const auto neutralExtents = lipExtents(neutral);
        const auto leftExtents = lipExtents(leftSmile);
        const auto rightExtents = lipExtents(rightSmile);
        check(leftExtents.second > neutralExtents.second + 0.0006f &&
                  std::abs(leftExtents.first - neutralExtents.first) < 0.0003f &&
                  rightExtents.first < neutralExtents.first - 0.0006f &&
                  std::abs(rightExtents.second - neutralExtents.second) < 0.0003f,
              "unilateral smile stretches only the ipsilateral lip corner in X");

        // Unilateral blink must not activate the contralateral orbicularis
        // oculi through mirrored legacy weights.
        const auto eyeMuscleStats = [&](const std::vector<CharacterPrimitive>& list,
                                        CharacterRegion region) {
            float width = 0.0f;
            int n = 0;
            for (const CharacterPrimitive& q : list) {
                if (q.layer != AnatomicalLayer::Muscle ||
                    q.region != region) continue;
                width += q.radii.x + q.radii.y + q.radii.z;
                ++n;
            }
            return n > 0 ? width / static_cast<float>(n) : 0.0f;
        };
        CharacterAnatomyProfile neutralMuscleProfile = base;
        const auto neutralAll = CharacterAnatomyBuilder::buildAll(
            skeleton, neutralMuscleProfile);
        CharacterAnatomyProfile blinkProfile = base;
        blinkProfile.face.setFacialAction(FacialAction::BlinkLeft, 1.0f);
        const auto blinkAll = CharacterAnatomyBuilder::buildAll(
            skeleton, blinkProfile);
        const float neutralLeftOrb = eyeMuscleStats(
            neutralAll, CharacterRegion::LeftEye);
        const float neutralRightOrb = eyeMuscleStats(
            neutralAll, CharacterRegion::RightEye);
        const float blinkLeftOrb = eyeMuscleStats(
            blinkAll, CharacterRegion::LeftEye);
        const float blinkRightOrb = eyeMuscleStats(
            blinkAll, CharacterRegion::RightEye);
        check(neutralLeftOrb > 0.0f && neutralRightOrb > 0.0f &&
                  std::abs(blinkLeftOrb - neutralLeftOrb) > 1.0e-5f &&
                  std::abs(blinkRightOrb - neutralRightOrb) < 1.0e-6f,
              "unilateral blink does not leak to contralateral facial muscle");

        // Teeth follow the gingival arch for non-default faceWidth values.
        for (float width : {0.82f, 1.22f}) {
            CharacterAnatomyProfile wp = base;
            wp.face.faceWidth = width;
            const auto prims = CharacterAnatomyBuilder::buildRegion(
                skeleton, wp, CharacterRegion::Mouth);
            float toothExtent = 0.0f, gumExtent = 0.0f;
            for (const CharacterPrimitive& q : prims) {
                if (q.style == CharacterMaterialStyle::Teeth)
                    toothExtent = std::max(toothExtent,
                        std::abs(q.center.x) + q.radii.x);
                if (q.style == CharacterMaterialStyle::Gums &&
                    !q.sweep.empty())
                    for (const CharacterSweepSample& sample : q.sweep)
                        gumExtent = std::max(gumExtent,
                            std::abs(q.center.x + sample.position.x) +
                                sample.radii.y);
            }
            check(gumExtent > 0.01f && toothExtent > gumExtent &&
                      toothExtent - gumExtent < 0.0025f * width,
                  "teeth align with the gingival arch at non-default faceWidth");
        }

        // GPU cut budget: controlled 32-cut extension preserves a 9-cut
        // domain and reports any >32-cut truncation explicitly.
        std::vector<CharacterPrimitive> manyCuts;
        CharacterPrimitive baseSphere = makeTestSphere(
            {0.0f, 0.0f, 0.0f}, 0.02f, CharacterMaterialStyle::SkinEpidermis,
            AnatomicalLayer::SkinEpidermis, CharacterRegion::Face,
            CharacterBoneId::Skull);
        baseSphere.surfaceGroup = CharacterSurfaceGroupId::kSkinBody;
        manyCuts.push_back(baseSphere);
        for (int i = 0; i < 9; ++i) {
            CharacterPrimitive cut = makeTestSphere(
                {0.0f, -0.012f + 0.003f * i, 0.017f}, 0.0015f,
                CharacterMaterialStyle::SkinEpidermis,
                AnatomicalLayer::SkinEpidermis, CharacterRegion::Face,
                CharacterBoneId::Skull);
            cut.subtractive = true;
            cut.surfaceGroup = CharacterSurfaceGroupId::kSkinBody;
            manyCuts.push_back(cut);
        }
        CharacterSdfModel cutModel;
        cutModel.build(manyCuts);
        std::vector<glm::vec4> cutWords;
        CharacterSdfPackedField cutField;
        cutModel.packGpuWords(cutWords, cutField);
        uint32_t packedCutCount = 0u;
        if (cutField.groupOffset + 4u <= cutWords.size()) {
            packedCutCount = static_cast<uint32_t>(
                cutWords[cutField.groupOffset + 3u].w + 0.5f) & 0xffu;
        }
        check(packedCutCount == 9u &&
                  cutModel.csgCutCapacityPerDomain() == 32u &&
                  cutModel.truncatedCsgCutCount() == 0u,
              "GPU cut metadata preserves 9 cuts within the 32-cut domain cap");
        bool cutCapParity = true;
        for (int i : {0, 7, 8}) {
            const glm::vec3 probe = manyCuts[static_cast<size_t>(i + 1)].center;
            const float direct = cutModel.evaluate(probe, kAllAnatomicalLayersMask);
            const float packed = CharacterSdfModel::evaluatePackedWords(
                cutWords, cutField, probe, kAllAnatomicalLayersMask);
            if (std::abs(direct - packed) > 1.0e-5f) cutCapParity = false;
        }
        check(cutCapParity,
              ">8-cut domain evaluates identically in CPU and GPU words");
        std::vector<CharacterPrimitive> overCuts = manyCuts;
        for (int i = 0; i < 24; ++i) {
            CharacterPrimitive cut = makeTestSphere(
                {0.0f, -0.030f + 0.002f * i, -0.017f}, 0.0012f,
                CharacterMaterialStyle::SkinEpidermis,
                AnatomicalLayer::SkinEpidermis, CharacterRegion::Face,
                CharacterBoneId::Skull);
            cut.subtractive = true;
            cut.surfaceGroup = CharacterSurfaceGroupId::kSkinBody;
            overCuts.push_back(cut);
        }
        CharacterSdfModel overModel;
        overModel.build(overCuts);
        check(overModel.truncatedCsgCutCount() == 1u,
              ">32-cut domain reports explicit truncation instead of silent loss");

        // The canal dermis lining is the visible surface inside the carved
        // ear canal (skin cuts must not hide it behind skin/cartilage).
        bool canalLiningVisible = true;
        int canalLinings = 0;
        CharacterSdfModel fullFaceModel;
        fullFaceModel.build(allPrims);
        for (const CharacterPrimitive& q : allPrims) {
            if (q.layer != AnatomicalLayer::SkinDermis) continue;
            const bool leftCanal =
                q.surfaceGroup == CharacterSurfaceGroupId::kEarCanalLeft;
            const bool rightCanal =
                q.surfaceGroup == CharacterSurfaceGroupId::kEarCanalRight;
            if (!leftCanal && !rightCanal) continue;
            ++canalLinings;
            const glm::quat rot = glm::normalize(q.rotation);
            const float sign = leftCanal ? 1.0f : -1.0f;
            const glm::vec3 probe = q.center +
                rot * glm::vec3(sign * 0.0012f, 0.0f, 0.0f);
            AnatomicalLayer layer = AnatomicalLayer::SkinEpidermis;
            CharacterMaterialStyle style = CharacterMaterialStyle::Skin;
            uint32_t group = 0u;
            fullFaceModel.evaluateWithLayerAndStyle(probe,
                characterVisualizationLayerMask(
                    CharacterVisualizationMode::Complete),
                layer, style, group);
            if (group != q.surfaceGroup || style != CharacterMaterialStyle::SkinDermis)
                canalLiningVisible = false;
        }
        check(canalLinings == 2 && canalLiningVisible,
              "ear canal dermis lining is the exposed surface inside both canals");
    }
}

static void testBiomechanicsIntegration() {
    CharacterSkeleton skeleton;
    CharacterAnatomyProfile profile = CharacterAnatomyProfile::defaultHuman();
    SkeletonPose restPose;

    // Persistent biomechanics profile: defaults, serialization, hashing,
    // migration and sanitization.
    CharacterAnatomyProfile custom = profile;
    custom.biomechanics.poseActivationGain = 1.35f;
    custom.biomechanics.antagonistCoContraction = 0.24f;
    custom.biomechanics.softTissueCompliance = 0.72f;
    custom.biomechanics.jointFoldStrength = 0.68f;
    custom.biomechanics.skinTensionCoupling = 0.40f;
    custom.biomechanics.correctiveConstraintStrength = 0.82f;
    custom.biomechanics.automaticActivationEnabled = false;
    custom.biomechanics.correctiveConstraintsEnabled = false;
    check(custom.validate() &&
              custom.contentHash() != profile.contentHash(),
          "biomechanics controls validate and participate in profile hash");
    CharacterAnatomyProfile roundtripBio;
    check(roundtripBio.fromJson(custom.toJson()) &&
              closef(roundtripBio.biomechanics.poseActivationGain, 1.35f) &&
              closef(roundtripBio.biomechanics.antagonistCoContraction, 0.24f) &&
              closef(roundtripBio.biomechanics.softTissueCompliance, 0.72f) &&
              closef(roundtripBio.biomechanics.jointFoldStrength, 0.68f) &&
              closef(roundtripBio.biomechanics.skinTensionCoupling, 0.40f) &&
              closef(roundtripBio.biomechanics.correctiveConstraintStrength,
                     0.82f) &&
              !roundtripBio.biomechanics.automaticActivationEnabled &&
              !roundtripBio.biomechanics.correctiveConstraintsEnabled &&
              roundtripBio.contentHash() == custom.contentHash(),
          "biomechanics controls serialize, round-trip and hash deterministically");
    geojson::Value older = profile.toJson();
    if (older.isObject()) {
        auto& members = older.object;
        members.erase(std::remove_if(members.begin(), members.end(),
            [](const auto& entry) { return entry.first == "biomechanics"; }),
            members.end());
    }
    CharacterAnatomyProfile migratedBio;
    check(migratedBio.fromJson(older) &&
              closef(migratedBio.biomechanics.poseActivationGain, 1.0f) &&
              closef(migratedBio.biomechanics.antagonistCoContraction, 0.16f) &&
              migratedBio.biomechanics.automaticActivationEnabled,
          "older profiles receive default biomechanics controls");
    CharacterAnatomyProfile invalidBio = profile;
    invalidBio.biomechanics.poseActivationGain = 4.0f;
    check(!invalidBio.validate(),
          "out-of-range biomechanics control is rejected");
    invalidBio.sanitize();
    check(invalidBio.validate() &&
              closef(invalidBio.biomechanics.poseActivationGain, 2.0f),
          "biomechanics sanitize clamps controls to valid ranges");

    // Coherent anatomical coordinate transforms.
    const auto restWorld = skeleton.restWorld();
    for (CharacterBoneId bone : {CharacterBoneId::LeftElbow,
                                 CharacterBoneId::LeftWrist,
                                 CharacterBoneId::LeftThumbDistal,
                                 CharacterBoneId::Head,
                                 CharacterBoneId::RightAnkle}) {
        const glm::vec3 local(0.01f, -0.02f, 0.03f);
        const glm::vec3 world = skeleton.boneLocalPointToWorld(
            restWorld, bone, local);
        const glm::vec3 back =
            skeleton.worldPointToBoneLocal(restWorld, bone, world);
        check(glm::length(back - local) < 1.0e-5f &&
                  finiteVec3(world),
              "bone-local/world coordinate round-trip is stable");
    }
    for (auto [left, right] : {
             std::pair{CharacterBoneId::LeftShoulder,
                       CharacterBoneId::RightShoulder},
             std::pair{CharacterBoneId::LeftElbow,
                       CharacterBoneId::RightElbow},
             std::pair{CharacterBoneId::LeftWrist,
                       CharacterBoneId::RightWrist},
             std::pair{CharacterBoneId::LeftHip,
                       CharacterBoneId::RightHip},
             std::pair{CharacterBoneId::LeftKnee,
                       CharacterBoneId::RightKnee},
             std::pair{CharacterBoneId::LeftAnkle,
                       CharacterBoneId::RightAnkle}}) {
        const glm::vec3 l = skeleton.boneLocalPointToWorld(
            restWorld, left, glm::vec3(0.0f));
        const glm::vec3 r = skeleton.boneLocalPointToWorld(
            restWorld, right, glm::vec3(0.0f));
        check(closef(l.x, -r.x, 1.0e-4f) && closef(l.y, r.y, 1.0e-4f) &&
                  closef(l.z, r.z, 1.0e-4f),
              "left/right rest anatomical frames mirror coherently");
    }
    SkeletonPose rootPose;
    rootPose.rootPosition = {0.30f, -0.10f, 0.40f};
    rootPose.rootRotation =
        glm::angleAxis(glm::radians(35.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    const auto rootWorld = skeleton.evaluateWorld(rootPose);
    const auto rootDeltas = skeleton.evaluateBoneDeltas(rootPose);
    const auto muscles = MuscleCatalogue::createDefaultHuman();
    const MuscleDefinition* biceps = MuscleCatalogue::find(
        muscles, "muscle.biceps_brachii.left");
    if (biceps) {
        const glm::vec3 originWorld = skeleton.boneLocalPointToWorld(
            rootWorld, biceps->originBone, biceps->originLocal);
        const glm::vec3 expected = glm::vec3(rootWorld[
            static_cast<size_t>(biceps->originBone)] *
            glm::vec4(biceps->originLocal, 1.0f));
        const glm::vec3 restOrigin = skeleton.boneLocalPointToWorld(
            restWorld, biceps->originBone, biceps->originLocal);
        const glm::vec3 viaDelta = glm::vec3(rootDeltas[
            static_cast<size_t>(biceps->originBone)] *
            glm::vec4(restOrigin, 1.0f));
        check(closef(originWorld.x, expected.x, 1.0e-4f) &&
                  closef(originWorld.y, expected.y, 1.0e-4f) &&
                  closef(originWorld.z, expected.z, 1.0e-4f) &&
                  closef(glm::length(originWorld - viaDelta), 0.0f, 1.0e-4f),
              "muscle attachments follow bone-local to world transforms and bone deltas");
    }
    // Deformer / instance coordinate contract under root motion.
    {
        CharacterGeometryLibrary lib;
        lib.createDefaultHumanTemplates();
        CharacterDefinition def = CharacterDefinition::defaultHuman();
        CharacterInstance inst;
        std::string err;
        check(inst.initialize(def, lib, &err),
              "character instance initializes for coordinate contract");
        inst.pose() = rootPose;
        check(inst.updateAnatomy(nullptr, 0.0f, 0.0f, true),
              "root-translated anatomy update succeeds");
        const glm::vec3 localProbe(0.0f, 1.69f, 0.08f);
        const glm::vec3 worldProbe =
            rootPose.rootRotation * localProbe + rootPose.rootPosition;
        const float anatomy = inst.evaluateAnatomySdf(worldProbe);
        const auto posedPrims = inst.anatomyDeformer().primitives();
        const CharacterSdfModel& posedModel = inst.anatomyDeformer().sdfModel();
        check(std::isfinite(anatomy) &&
                  closef(posedModel.evaluate(worldProbe,
                                             kAllAnatomicalLayersMask),
                         anatomy, 1.0e-4f) &&
                  inst.evaluateAnatomyLayerSdf(
                      worldProbe, AnatomicalLayer::SkinEpidermis) < 0.12f,
              "anatomy evaluation uses the same posed world-space coordinate contract as GPU primitives");
        (void)posedPrims;
    }

    // Coupled skeletal articulation and corrective constraints.
    {
        HandParameters lh, rh;
        FacialParameters fp;
        SkeletonPose neutral;
        PosePresetCatalogue::apply(PosePreset::Neutral, neutral, &lh, &rh,
                                   &fp);
        uint32_t neutralCorrections = 999u;
        const SkeletonPose solvedNeutral = BiomechanicalPoseSolver::solve(
            skeleton, profile, neutral, &neutralCorrections);
        check(neutralCorrections == 0u && finiteQuat(solvedNeutral.rootRotation),
              "neutral standing pose needs no corrective constraint");
        SkeletonPose raised;
        PosePresetCatalogue::apply(PosePreset::ArmsRaised, raised, &lh, &rh,
                                   &fp);
        const SkeletonPose solvedRaised = BiomechanicalPoseSolver::solve(
            skeleton, profile, raised);
        const float clavL = glm::degrees(2.0f * std::acos(std::clamp(
            std::abs(solvedRaised.localRotations[static_cast<size_t>(
                CharacterBoneId::LeftClavicle)].w), 0.0f, 1.0f)));
        const float clavR = glm::degrees(2.0f * std::acos(std::clamp(
            std::abs(solvedRaised.localRotations[static_cast<size_t>(
                CharacterBoneId::RightClavicle)].w), 0.0f, 1.0f)));
        check(clavL > 2.0f && closef(clavL, clavR, 1.0f) &&
                  solvedRaised.localOffsets[static_cast<size_t>(
                      CharacterBoneId::LeftShoulder)].y > 0.001f &&
                  solvedRaised.localOffsets[static_cast<size_t>(
                      CharacterBoneId::RightShoulder)].x < 0.0f &&
                  solvedRaised.localOffsets[static_cast<size_t>(
                      CharacterBoneId::LeftShoulder)].x > 0.0f,
              "scapulothoracic rhythm couples symmetric clavicle/scapula elevation and glenoid offset");
        SkeletonPose spinePose;
        spinePose.localRotations[static_cast<size_t>(CharacterBoneId::Spine)] =
            glm::angleAxis(glm::radians(24.0f), glm::vec3(1.0f, 0.0f, 0.0f));
        const SkeletonPose solvedSpine =
            BiomechanicalPoseSolver::solve(skeleton, profile, spinePose);
        const float lumbarAngle = glm::degrees(2.0f * std::acos(std::clamp(
            std::abs(solvedSpine.localRotations[static_cast<size_t>(
                CharacterBoneId::Lumbar1)].w), 0.0f, 1.0f)));
        check(lumbarAngle > 1.0f && lumbarAngle < 24.0f,
              "vertebral detail segments follow part of the primary spine bend");
        SkeletonPose explicitDetail;
        explicitDetail.localRotations[static_cast<size_t>(
            CharacterBoneId::Lumbar2)] =
            glm::angleAxis(glm::radians(5.0f), glm::vec3(1.0f, 0.0f, 0.0f));
        const SkeletonPose solvedExplicit =
            BiomechanicalPoseSolver::solve(skeleton, profile, explicitDetail);
        const float explicitAngle = glm::degrees(2.0f * std::acos(std::clamp(
            std::abs(solvedExplicit.localRotations[static_cast<size_t>(
                CharacterBoneId::Lumbar2)].w), 0.0f, 1.0f)));
        check(closef(explicitAngle, 5.0f, 0.2f),
              "explicit detail-bone rotations are preserved by coupling");
        SkeletonPose twistPose;
        twistPose.localRotations[static_cast<size_t>(
            CharacterBoneId::LeftWrist)] =
            glm::angleAxis(glm::radians(40.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        const SkeletonPose solvedTwist =
            BiomechanicalPoseSolver::solve(skeleton, profile, twistPose);
        const float radiusAngle = glm::degrees(2.0f * std::acos(std::clamp(
            std::abs(solvedTwist.localRotations[static_cast<size_t>(
                CharacterBoneId::LeftRadius)].w), 0.0f, 1.0f)));
        const float ulnaAngle = glm::degrees(2.0f * std::acos(std::clamp(
            std::abs(solvedTwist.localRotations[static_cast<size_t>(
                CharacterBoneId::LeftUlna)].w), 0.0f, 1.0f)));
        check(radiusAngle > 15.0f && ulnaAngle > 8.0f &&
                  radiusAngle > ulnaAngle &&
                  closef(glm::degrees(BiomechanicalPoseSolver::
                                          forearmTwistRadians(solvedTwist, true)),
                         40.0f, 0.5f),
              "forearm pronation couples wrist twist into radius and ulna");
        SkeletonPose kneePose;
        kneePose.localRotations[static_cast<size_t>(CharacterBoneId::LeftKnee)] =
            glm::angleAxis(glm::radians(90.0f), glm::vec3(1.0f, 0.0f, 0.0f));
        const SkeletonPose solvedKnee =
            BiomechanicalPoseSolver::solve(skeleton, profile, kneePose);
        const float patellaAngle = glm::degrees(2.0f * std::acos(std::clamp(
            std::abs(solvedKnee.localRotations[static_cast<size_t>(
                CharacterBoneId::LeftPatella)].w), 0.0f, 1.0f)));
        check(patellaAngle > 10.0f &&
                  solvedKnee.localOffsets[static_cast<size_t>(
                      CharacterBoneId::LeftPatella)].z > 0.001f,
              "patella tracks knee flexion with anterior glide");
        SkeletonPose crossing;
        crossing.localRotations[static_cast<size_t>(
            CharacterBoneId::LeftShoulder)] =
            glm::angleAxis(glm::radians(-72.0f), glm::vec3(0.0f, 0.0f, 1.0f));
        uint32_t corrections = 0u;
        const SkeletonPose corrected = BiomechanicalPoseSolver::solve(
            skeleton, profile, crossing, &corrections);
        CharacterAnatomyProfile noCorrect = profile;
        noCorrect.biomechanics.correctiveConstraintsEnabled = false;
        uint32_t uncorrectedCount = 0u;
        const SkeletonPose uncorrected = BiomechanicalPoseSolver::solve(
            skeleton, noCorrect, crossing, &uncorrectedCount);
        const auto corrWorld = skeleton.evaluateWorld(corrected);
        const auto rawWorld = skeleton.evaluateWorld(uncorrected);
        const glm::vec3 corrElbow = skeleton.boneWorldPosition(
            corrWorld, CharacterBoneId::LeftElbow);
        const glm::vec3 rawElbow = skeleton.boneWorldPosition(
            rawWorld, CharacterBoneId::LeftElbow);
        check(corrections > 0u && uncorrectedCount == 0u &&
                  corrElbow.x > rawElbow.x + 0.02f,
              "corrective constraint offsets arm-torso crossing while preserving disable control");
    }

    // Activation model: explicit overrides, pose facilitation, antagonists,
    // co-contraction and special facial/diaphragm exclusion.
    {
        auto quiet = CharacterMuscleActivationSolver::resolve(
            skeleton, profile, restPose, nullptr);
        check(quiet.effective.size() > 150u &&
                  quiet.effective.size() < 340u &&
                  !quiet.effective.hasActivation("muscle.diaphragm") &&
                  !quiet.effective.hasActivation("muscle.orbicularis_oris.left") &&
                  quiet.explicitCount == 0u,
              "activation solver resolves body muscles and leaves facial/diaphragm pathways untouched");
        MuscleActivationState bicepsState;
        bicepsState.setActivation("muscle.biceps_brachii.left", 1.0f);
        auto active = CharacterMuscleActivationSolver::resolve(
            skeleton, profile, restPose, &bicepsState);
        const float bicepsRest = quiet.effective.activation(
            "muscle.biceps_brachii.left");
        const float bicepsActive = active.effective.activation(
            "muscle.biceps_brachii.left");
        const float tricepsQuiet = quiet.effective.activation(
            "muscle.triceps_long_head.left");
        const float tricepsActive = active.effective.activation(
            "muscle.triceps_long_head.left");
        const float rightTricepsQuiet = quiet.effective.activation(
            "muscle.triceps_long_head.right");
        const float rightTricepsActive = active.effective.activation(
            "muscle.triceps_long_head.right");
        check(closef(bicepsRest, 0.06f, 1.0e-4f) &&
                  closef(bicepsActive, 1.0f, 1.0e-5f) &&
                  tricepsActive > tricepsQuiet + 0.05f &&
                  closef(rightTricepsActive, rightTricepsQuiet, 1.0e-5f) &&
                  active.explicitCount == 1u &&
                  active.antagonistContributions > 0u,
              "explicit biceps activation overrides auto value and drives ipsilateral triceps co-contraction");
        MuscleActivationState bothState = bicepsState;
        bothState.setActivation("muscle.triceps_long_head.left", 0.93f);
        auto both = CharacterMuscleActivationSolver::resolve(
            skeleton, profile, restPose, &bothState);
        check(closef(both.effective.activation(
                         "muscle.triceps_long_head.left"), 0.93f, 1.0e-5f),
              "explicit antagonist override is preserved exactly");
        CharacterAnatomyProfile noCo = profile;
        noCo.biomechanics.antagonistCoContraction = 0.0f;
        auto noCoActive = CharacterMuscleActivationSolver::resolve(
            skeleton, noCo, restPose, &bicepsState);
        check(closef(noCoActive.effective.activation(
                         "muscle.triceps_long_head.left"),
                     tricepsQuiet, 1.0e-5f),
              "co-contraction control disables antagonist coupling");
        SkeletonPose flexed;
        flexed.localRotations[static_cast<size_t>(CharacterBoneId::LeftElbow)] =
            glm::angleAxis(glm::radians(-105.0f), glm::vec3(1.0f, 0.0f, 0.0f));
        auto flexResolved = CharacterMuscleActivationSolver::resolve(
            skeleton, profile, flexed, nullptr);
        float maxAutoIncrease = 0.0f;
        for (const MuscleDefinition& m : muscles) {
            if (CharacterMuscleActivationSolver::isSpecialActivationMuscle(m))
                continue;
            const float base = quiet.effective.activation(m.id);
            const float posed = flexResolved.effective.activation(m.id);
            maxAutoIncrease = std::max(maxAutoIncrease, posed - base);
        }
        check(maxAutoIncrease > 0.02f,
              "elbow flexion automatically facilitates shortened arm muscles");
        CharacterAnatomyProfile gainZero = profile;
        gainZero.biomechanics.poseActivationGain = 0.0f;
        auto gainZeroResolved = CharacterMuscleActivationSolver::resolve(
            skeleton, gainZero, flexed, nullptr);
        float maxGainZeroDelta = 0.0f;
        for (const MuscleDefinition& m : muscles) {
            if (CharacterMuscleActivationSolver::isSpecialActivationMuscle(m))
                continue;
            maxGainZeroDelta = std::max(maxGainZeroDelta,
                std::abs(gainZeroResolved.effective.activation(m.id) -
                         quiet.effective.activation(m.id)));
        }
        check(maxGainZeroDelta < 1.0e-4f,
              "zero pose-activation gain keeps rest activation invariant under pose");
    }

    // Partial pose rebuilds, activation-local rebuilds, soft tissue, folds and
    // forearm twist deformation.
    {
        CharacterAnatomyDeformer deformer;
        deformer.configure(skeleton, profile);
        check(deformer.update(restPose, nullptr, 0.0f, 0.0f, false),
              "biomechanics deformer initial update succeeds");
        const uint64_t version0 = deformer.diagnostics().version;
        const uint32_t totalRegions = kCharacterRegionCount;
        check(deformer.diagnostics().lastRebuiltRegionCount == totalRegions &&
                  deformer.diagnostics().fullUnitaryRebuilds == 1u,
              "initial deformer update is one full rebuild");
        const auto rightHandRest = deformer.regionPrimitives(
            CharacterRegion::RightHand);
        const auto leftHandRest = deformer.regionPrimitives(
            CharacterRegion::LeftHand);
        SkeletonPose elbowPose;
        elbowPose.localRotations[static_cast<size_t>(CharacterBoneId::LeftElbow)] =
            glm::angleAxis(glm::radians(-70.0f), glm::vec3(1.0f, 0.0f, 0.0f));
        check(deformer.update(elbowPose, nullptr, 0.0f, 0.0f, false),
              "partial pose update succeeds");
        const auto& poseDiag = deformer.diagnostics();
        check(poseDiag.version == version0 + 1u &&
                  poseDiag.lastRebuiltRegionCount > 0u &&
                  poseDiag.lastRebuiltRegionCount < totalRegions &&
                  poseDiag.partialPoseRebuilds >= 1u,
              "pose change rebuilds only affected regions");
        check(primitivesEqual(
                  deformer.regionPrimitives(CharacterRegion::RightHand),
                  rightHandRest) &&
                  !primitivesEqual(
                      deformer.regionPrimitives(CharacterRegion::LeftHand),
                      leftHandRest),
              "partial pose rebuild keeps contralateral hand untouched");
        const uint64_t version1 = poseDiag.version;
        check(deformer.update(elbowPose, nullptr, 0.0f, 0.0f, false) &&
                  deformer.diagnostics().lastRebuiltRegionCount == 0u &&
                  deformer.diagnostics().version == version1,
              "unchanged pose update performs no region rebuild");
        MuscleActivationState activeBiceps;
        activeBiceps.setActivation("muscle.biceps_brachii.left", 1.0f);
        check(deformer.update(elbowPose, &activeBiceps, 0.0f, 0.0f, false),
              "activation-only update succeeds");
        check(deformer.diagnostics().version == version1 + 1u &&
                  deformer.diagnostics().lastRebuiltRegionCount >= 1u &&
                  deformer.diagnostics().lastRebuiltRegionCount < totalRegions &&
                  primitivesEqual(
                      deformer.regionPrimitives(CharacterRegion::RightHand),
                      rightHandRest),
              "activation change rebuilds only its local muscle region");
        bool partialFinite = true;
        for (const CharacterPrimitive& p : deformer.primitives())
            if (!primitiveFinite(p)) partialFinite = false;
        check(partialFinite,
              "partially rebuilt posed primitives remain finite");

        const auto restDefault = CharacterAnatomyBuilder::buildAll(
            skeleton, profile, SkeletonPose{}, nullptr, 0.0f, 0.0f);
        CharacterAnatomyProfile noFold = profile;
        noFold.biomechanics.jointFoldStrength = 0.0f;
        CharacterAnatomyProfile noCompliance = profile;
        noCompliance.biomechanics.softTissueCompliance = 0.0f;
        const auto restNoFold = CharacterAnatomyBuilder::buildAll(
            skeleton, noFold, SkeletonPose{}, nullptr, 0.0f, 0.0f);
        const auto restNoCompliance = CharacterAnatomyBuilder::buildAll(
            skeleton, noCompliance, SkeletonPose{}, nullptr, 0.0f, 0.0f);
        check(primitivesEqual(restDefault, restNoFold) &&
                  primitivesEqual(restDefault, restNoCompliance),
              "soft-tissue and joint-fold controls preserve rest-pose geometry");
        const auto elbowDefault = CharacterAnatomyBuilder::buildAll(
            skeleton, profile, elbowPose, nullptr, 0.0f, 0.0f);
        const auto elbowNoFold = CharacterAnatomyBuilder::buildAll(
            skeleton, noFold, elbowPose, nullptr, 0.0f, 0.0f);
        const auto elbowNoCompliance = CharacterAnatomyBuilder::buildAll(
            skeleton, noCompliance, elbowPose, nullptr, 0.0f, 0.0f);
        check(elbowDefault.size() > elbowNoFold.size() &&
                  !primitivesEqual(elbowDefault, elbowNoCompliance),
              "elbow flexion adds fold contours and compliance-driven soft-tissue deformation");
        int elbowFoldInForearm = 0;
        for (const CharacterPrimitive& p : elbowDefault)
            if (p.region == CharacterRegion::LeftForearm &&
                p.kind == CharacterPrimitiveKind::TaperedCapsule &&
                p.style == CharacterMaterialStyle::SkinEpidermis)
                ++elbowFoldInForearm;
        int elbowFoldOff = 0;
        for (const CharacterPrimitive& p : elbowNoFold)
            if (p.region == CharacterRegion::LeftForearm &&
                p.kind == CharacterPrimitiveKind::TaperedCapsule &&
                p.style == CharacterMaterialStyle::SkinEpidermis)
                ++elbowFoldOff;
        check(elbowFoldInForearm > elbowFoldOff,
              "elbow fold primitive appears only when joint-fold strength is enabled");
        SkeletonPose kneePose;
        kneePose.localRotations[static_cast<size_t>(CharacterBoneId::LeftKnee)] =
            glm::angleAxis(glm::radians(95.0f), glm::vec3(1.0f, 0.0f, 0.0f));
        const auto kneeDefault = CharacterAnatomyBuilder::buildRegion(
            skeleton, profile, CharacterRegion::LeftLowerLeg, kneePose,
            nullptr, 0.0f, 0.0f);
        const auto kneeNoFold = CharacterAnatomyBuilder::buildRegion(
            skeleton, noFold, CharacterRegion::LeftLowerLeg, kneePose,
            nullptr, 0.0f, 0.0f);
        check(kneeDefault.size() > kneeNoFold.size(),
              "knee flexion adds patellar and popliteal fold contours");
        SkeletonPose twistPose;
        twistPose.localRotations[static_cast<size_t>(
            CharacterBoneId::LeftWrist)] =
            glm::angleAxis(glm::radians(40.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        const auto twistRegion = CharacterAnatomyBuilder::buildRegion(
            skeleton, profile, CharacterRegion::LeftForearm, twistPose,
            nullptr, 0.0f, 0.0f);
        const auto noTwistRegion = CharacterAnatomyBuilder::buildRegion(
            skeleton, profile, CharacterRegion::LeftForearm, SkeletonPose{},
            nullptr, 0.0f, 0.0f);
        check(!primitivesEqual(twistRegion, noTwistRegion),
              "forearm pronation twists forearm skin and muscle primitives");
        bool twistFinite = true;
        for (const CharacterPrimitive& p : twistRegion)
            if (!primitiveFinite(p)) twistFinite = false;
        check(twistFinite,
              "pronated forearm primitives remain finite and non-degenerate");
    }

    // Self-intersection diagnostics: rest/pose cleanliness, synthetic
    // severe overlaps by anatomical class, deterministic reports.
    {
        const auto restPrims = CharacterAnatomyBuilder::buildAll(
            skeleton, profile, SkeletonPose{}, nullptr, 0.0f, 0.0f);
        const auto restReport = CharacterIntersectionDetector::analyze(
            restPrims, &skeleton, nullptr, 1.0f);
        const auto restReport2 = CharacterIntersectionDetector::analyze(
            restPrims, &skeleton, nullptr, 1.0f);
        check(!restReport.severe() && restReport.issues.empty() &&
                  restReport.sampledPrimitives > 100u &&
                  restReport2.issues.size() == restReport.issues.size() &&
                  closef(restReport2.maxPenetration,
                         restReport.maxPenetration, 1.0e-6f),
              "rest anatomy reports zero severe intersections deterministically");
        bool allPosesIntersectionFree = true;
        for (size_t pi = 0; pi < kPosePresetCount; ++pi) {
            SkeletonPose pose;
            HandParameters lhp, rhp;
            FacialParameters fp;
            PosePresetCatalogue::apply(static_cast<PosePreset>(pi), pose,
                                       &lhp, &rhp, &fp);
            const auto posed = CharacterAnatomyBuilder::buildAll(
                skeleton, profile, pose, nullptr, 0.0f, 0.0f);
            const auto report = CharacterIntersectionDetector::analyze(
                posed, &skeleton, &pose, 1.0f);
            if (report.severe()) allPosesIntersectionFree = false;
        }
        check(allPosesIntersectionFree,
              "all pose presets avoid severe surface intersections");
        auto sphereAt = [](glm::vec3 center, float radius,
                           CharacterRegion region) {
            return makeTestSphere(center, radius,
                CharacterMaterialStyle::SkinEpidermis,
                AnatomicalLayer::SkinEpidermis, region,
                CharacterBoneId::LeftWrist);
        };
        std::vector<CharacterPrimitive> fingerOverlap = {
            sphereAt({0.0f, 0.0f, 0.0f}, 0.025f,
                     CharacterRegion::LeftIndexFinger),
            sphereAt({0.022f, 0.0f, 0.0f}, 0.025f,
                     CharacterRegion::LeftMiddleFinger)};
        auto fingerReport = CharacterIntersectionDetector::analyze(
            fingerOverlap, nullptr, nullptr, 1.0f);
        fingerOverlap[1].center = {0.12f, 0.0f, 0.0f};
        auto fingerSeparated = CharacterIntersectionDetector::analyze(
            fingerOverlap, nullptr, nullptr, 1.0f);
        check(fingerReport.severe() &&
                  fingerReport.issueCountForPair("finger_finger") > 0u &&
                  fingerReport.maxPenetration > 0.01f &&
                  fingerSeparated.issues.empty(),
              "detector reports severe adjacent finger overlap and ignores separated fingers");
        std::vector<CharacterPrimitive> armTorso = {
            sphereAt({0.0f, 1.3f, 0.0f}, 0.12f, CharacterRegion::Thorax),
            sphereAt({0.02f, 1.3f, 0.0f}, 0.05f,
                     CharacterRegion::LeftUpperArm)};
        auto armReport = CharacterIntersectionDetector::analyze(
            armTorso, nullptr, nullptr, 1.0f);
        check(armReport.issueCountForPair("arm_torso") > 0u,
              "detector reports severe arm-torso penetration");
        std::vector<CharacterPrimitive> jawNeck = {
            sphereAt({0.0f, 1.5f, 0.0f}, 0.08f, CharacterRegion::Neck),
            sphereAt({0.0f, 1.54f, 0.0f}, 0.05f, CharacterRegion::Mouth)};
        auto jawReport = CharacterIntersectionDetector::analyze(
            jawNeck, nullptr, nullptr, 1.0f);
        check(jawReport.issueCountForPair("jaw_neck") > 0u,
              "detector reports severe jaw-neck penetration");
        std::vector<CharacterPrimitive> facialOverlap = {
            sphereAt({0.0f, 1.6f, 0.0f}, 0.05f, CharacterRegion::Nose),
            sphereAt({0.02f, 1.61f, 0.0f}, 0.04f,
                     CharacterRegion::LeftEye)};
        auto facialReport = CharacterIntersectionDetector::analyze(
            facialOverlap, nullptr, nullptr, 1.0f);
        check(facialReport.issueCountForPair("facial_components") > 0u,
              "detector reports severe facial component penetration");
    }
}

int main() {
    testStableIdsAndSkeleton();
    testCatalogues();
    testFatSkinFaceHandsFeetPosture();
    testProfileVisualizationAndPresets();
    testMultilayerSdfAndDeformation();
    testSweptAnatomySdf();
    testGroupedCompositionAndGpuModel();
    testMorphologyAndAnatomicalContinuity();
    testExtendedGait();
    testAnthropometricQualityUpgrade();
    testMuscleAnatomyUpgrade();
    testFacialSkinNailsAndMuscleUpgrade();
    testFacialAnatomyUpgrade();
    testBiomechanicsIntegration();
    std::cout << "human_anatomy_test: " << gChecks << " checks, "
              << gFailures << " failures\n";
    return gFailures == 0 ? 0 : 1;
}
