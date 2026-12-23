// CPU contract test for the Human Character Studio foundation: stable
// anatomical identifiers, articulated skeleton and joint constraints, shared
// geometry templates with reference counting/COW, conservative SDF evaluation
// and transforms, deterministic walking gait with planted feet, and the
// native four-second Animation Studio walking project.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <unordered_map>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/animation/AnimationClock.hpp"
#include "src/core/animation/OverlayLayer.hpp"
#include "src/core/animation/AnimationProject.hpp"
#include "src/core/animation/AnimationPropertyRegistry.hpp"
#include "src/core/animation/AnimationSequence.hpp"
#include "src/core/animation/AnimationTrack.hpp"
#include "src/core/character/AnatomicalId.hpp"
#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/CharacterDefinition.hpp"
#include "src/core/character/CharacterGaitParameters.hpp"
#include "src/core/character/CharacterRegion.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/character/GeometryTemplateKey.hpp"
#include "src/core/character/JointConstraint.hpp"
#include "src/core/character/JointType.hpp"
#include "src/core/character/SkeletonPose.hpp"
#include "src/core/io/DocumentJson.hpp"
#include "src/geometry/character/CharacterGeometryLibrary.hpp"
#include "src/geometry/character/CharacterGeometryTemplate.hpp"
#include "src/world/characters/CharacterGait.hpp"
#include "src/world/characters/CharacterInstance.hpp"
#include "src/world/characters/CharacterPropertyChannels.hpp"
#include "src/world/characters/HumanWalkAnimation.hpp"

static int gChecks = 0;
static int gFailures = 0;

static void check(bool condition, const std::string& message) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        if (gFailures <= 80) std::cout << "FAIL: " << message << "\n";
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

static float ellipsoidWorldLowestY(const glm::vec3& center,
                                    const glm::quat& rotation,
                                    const glm::vec3& radii) {
    const glm::vec3 ax = rotation * glm::vec3(1.0f, 0.0f, 0.0f);
    const glm::vec3 ay = rotation * glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::vec3 az = rotation * glm::vec3(0.0f, 0.0f, 1.0f);
    const float extent = std::sqrt(
        std::pow(radii.x * ax.y, 2) + std::pow(radii.y * ay.y, 2) +
        std::pow(radii.z * az.y, 2));
    return center.y - extent;
}

static void testIdentifiersAndSkeleton() {
    AnatomicalId a("skeleton.pelvis");
    AnatomicalId b("skeleton.pelvis");
    AnatomicalId c("skeleton.head");
    check(a == b && a != c && a.path() == "skeleton.pelvis",
          "anatomical id stable equality/path");
    check(a.cachedHash() != 0 && a.cachedHash() == b.cachedHash() &&
              a.cachedHash() != c.cachedHash(),
          "anatomical id deterministic cached hash");

    check(kCharacterLegacyBoneCount == 18 && kCharacterBoneCount >= 100,
          "default skeleton preserves 18 legacy bones and adds detail bones");
    check(kCharacterLegacyRegionCount == 17 && kCharacterRegionCount >= 30,
          "character preserves 17 legacy regions and adds granular regions");
    check(static_cast<uint32_t>(CharacterBoneId::LeftShoulder) == 6 &&
              static_cast<uint32_t>(CharacterBoneId::RightAnkle) == 17,
          "legacy bone enum values remain stable");
    check(static_cast<uint32_t>(CharacterRegion::Head) == 0 &&
              static_cast<uint32_t>(CharacterRegion::RightFoot) == 16,
          "legacy region enum values remain stable");
    bool uniqueBoneKeys = true;
    bool uniqueRegionIds = true;
    for (size_t i = 0; i < kCharacterBoneCount; ++i) {
        const auto bone = static_cast<CharacterBoneId>(i);
        CharacterBoneId parsed = CharacterBoneId::Root;
        check(characterBoneFromKey(characterBoneKey(bone), parsed) &&
                  parsed == bone,
              "bone stable key round-trip");
        for (size_t j = i + 1; j < kCharacterBoneCount; ++j)
            if (std::string(characterBoneKey(bone)) ==
                characterBoneKey(static_cast<CharacterBoneId>(j)))
                uniqueBoneKeys = false;
    }
    for (size_t i = 0; i < kCharacterRegionCount; ++i) {
        const auto region = static_cast<CharacterRegion>(i);
        CharacterRegion parsed = CharacterRegion::Head;
        check(characterRegionFromId(characterRegionId(region), parsed) &&
                  parsed == region,
              "region stable id round-trip");
        for (size_t j = i + 1; j < kCharacterRegionCount; ++j)
            if (std::string(characterRegionId(region)) ==
                characterRegionId(static_cast<CharacterRegion>(j)))
                uniqueRegionIds = false;
    }
    check(uniqueBoneKeys, "bone keys are unique");
    check(uniqueRegionIds, "region ids are unique");

    CharacterSkeleton skeleton;
    check(skeleton.boneCount() == kCharacterBoneCount,
          "skeleton hierarchy builds all bones");
    check(skeleton.bone(CharacterBoneId::Pelvis)->parent ==
              skeleton.indexOf(CharacterBoneId::Root),
          "pelvis parented to root");
    check(skeleton.bone(CharacterBoneId::Head)->parent ==
              skeleton.indexOf(CharacterBoneId::Neck),
          "head parented through neck");
    check(skeleton.bone(CharacterBoneId::LeftElbow)->parent ==
              skeleton.indexOf(CharacterBoneId::LeftShoulder),
          "left elbow parented to shoulder");
    check(skeleton.bone(CharacterBoneId::LeftKnee)->parent ==
              skeleton.indexOf(CharacterBoneId::LeftHip),
          "left knee parented to hip");
    check(skeleton.bone(CharacterBoneId::LeftAnkle)->parent ==
              skeleton.indexOf(CharacterBoneId::LeftKnee),
          "left ankle parented to knee");
    check(skeleton.bone(CharacterBoneId::LeftShoulder)->joint.type ==
              JointType::BallAndSocket,
          "shoulder is a ball-and-socket joint");
    check(skeleton.bone(CharacterBoneId::LeftElbow)->joint.type ==
              JointType::Hinge,
          "elbow is a hinge joint");
    check(skeleton.bone(CharacterBoneId::LeftKnee)->joint.type ==
              JointType::Hinge,
          "knee is a hinge joint");
    check(skeleton.bone(CharacterBoneId::LeftWrist)->joint.type ==
              JointType::Condyloid,
          "wrist is a condyloid joint");
    check(skeleton.bone(CharacterBoneId::Chest)->joint.type ==
              JointType::Vertebral,
          "spine/chest use vertebral articulations");

    // Independent limb transforms: rotating the left shoulder moves the left
    // wrist but not the right wrist or pelvis.
    SkeletonPose base;
    const auto baseWorld = skeleton.evaluateWorld(base);
    const glm::vec3 baseLeftWrist = skeleton.boneWorldPosition(
        baseWorld, CharacterBoneId::LeftWrist);
    const glm::vec3 baseRightWrist = skeleton.boneWorldPosition(
        baseWorld, CharacterBoneId::RightWrist);
    SkeletonPose posed = base;
    posed.localRotations[static_cast<size_t>(CharacterBoneId::LeftShoulder)] =
        glm::angleAxis(glm::radians(-35.0f), glm::vec3(1.0f, 0.0f, 0.0f));
    const auto posedWorld = skeleton.evaluateWorld(posed);
    const glm::vec3 posedLeftWrist = skeleton.boneWorldPosition(
        posedWorld, CharacterBoneId::LeftWrist);
    const glm::vec3 posedRightWrist = skeleton.boneWorldPosition(
        posedWorld, CharacterBoneId::RightWrist);
    check(glm::length(posedLeftWrist - baseLeftWrist) > 0.08f,
          "left shoulder rotation moves left wrist independently");
    check(glm::length(posedRightWrist - baseRightWrist) < 1.0e-5f,
          "left shoulder rotation leaves right wrist unchanged");

    // Spine transforms propagate to chest, neck, head and shoulders.
    SkeletonPose spinePose = base;
    spinePose.localRotations[static_cast<size_t>(CharacterBoneId::Spine)] =
        glm::angleAxis(glm::radians(12.0f), glm::vec3(0.0f, 0.0f, 1.0f));
    const auto spineWorld = skeleton.evaluateWorld(spinePose);
    check(glm::length(skeleton.boneWorldPosition(
                          spineWorld, CharacterBoneId::Head) -
                      skeleton.boneWorldPosition(baseWorld,
                                                 CharacterBoneId::Head)) >
              0.05f,
          "flexible spine transforms propagate to head");

    // Joint constraints clamp out-of-range rotations.
    JointConstraint hinge;
    hinge.type = JointType::Hinge;
    hinge.constrained = true;
    hinge.limitMinDeg = glm::vec3(-120.0f, 0.0f, 0.0f);
    hinge.limitMaxDeg = glm::vec3(0.0f, 0.0f, 0.0f);
    hinge.sanitize();
    const glm::quat over = glm::angleAxis(glm::radians(-170.0f),
                                          glm::vec3(1.0f, 0.0f, 0.0f));
    const glm::quat clamped = hinge.clampRotation(over);
    const glm::vec3 clampedEuler =
        glm::degrees(glm::eulerAngles(clamped));
    check(clampedEuler.x >= -120.5f && clampedEuler.x <= 0.5f,
          "hinge constraint clamps local rotation to limit range");
    SkeletonPose clampedPose = base;
    clampedPose.localRotations[static_cast<size_t>(CharacterBoneId::LeftElbow)] =
        glm::angleAxis(glm::radians(45.0f), glm::vec3(1.0f, 0.0f, 0.0f));
    skeleton.clampPose(clampedPose);
    const glm::vec3 elbowEuler = glm::degrees(glm::eulerAngles(
        clampedPose.localRotations[static_cast<size_t>(
            CharacterBoneId::LeftElbow)]));
    check(elbowEuler.x <= 0.5f && elbowEuler.x >= -150.5f,
          "clampPose enforces elbow hinge limits");
}

static void testGeometryLibrary() {
    CharacterGeometryLibrary library;
    library.createDefaultHumanTemplates();
    check(library.uniqueTemplateCount() == 11,
          "default human uses 11 unique shared templates for 17 regions");
    check(library.reuseRatio(kCharacterRegionCount) > 1.5,
          "default template reuse ratio exceeds 1.5x");

    CharacterDefinition def = CharacterDefinition::defaultHuman();
    std::string error;
    check(def.validate(&error), "default character definition validates");
    const geojson::Value json = def.toJson();
    CharacterDefinition roundtrip;
    check(roundtrip.fromJson(json, &error),
          "character definition JSON round-trip loads: " + error);
    check(roundtrip.id == def.id && roundtrip.name == def.name &&
              roundtrip.heightScale == def.heightScale,
          "character definition JSON preserves identity");
    check(roundtrip.contentHash() == def.contentHash(),
          "character definition content hash deterministic");
    check(roundtrip.anatomy.contentHash() == def.anatomy.contentHash() &&
              def.anatomy.validate(),
          "character definition carries validated anatomy profile");

    CharacterInstance instance;
    check(instance.initialize(def, library, &error),
          "character instance binds all region templates: " + error);
    check(library.totalReferences() == kCharacterRegionCount,
          "every region instance retains one template reference");
    const GeometryTemplateKey upperArm = instance.regionTemplate(
        CharacterRegion::LeftUpperArm);
    const GeometryTemplateKey rightUpperArm = instance.regionTemplate(
        CharacterRegion::RightUpperArm);
    check(upperArm == rightUpperArm,
          "left and right upper arms share one immutable template");
    check(library.referenceCount(upperArm) == 2,
          "shared template reference count reflects both arms");

    // Duplicate detection returns the same key.
    const CharacterGeometryTemplate* tmpl = library.find(upperArm);
    check(tmpl != nullptr, "shared template resolves from library");
    if (tmpl) {
        const GeometryTemplateKey duplicate = library.createTemplate(
            upperArm.nameSpace, upperArm.name, upperArm.schemaVersion,
            tmpl->primitives);
        check(duplicate == upperArm &&
                  library.uniqueTemplateCount() == 11,
              "identical template content deduplicates to existing key");
    }

    // Copy-on-write: derived template has a new version/key and only the
    // rebound region changes; other instances keep the original.
    CharacterInstance other;
    check(other.initialize(def, library, &error),
          "second character instance binds shared templates");
    check(library.referenceCount(upperArm) == 4,
          "two characters reference shared upper-arm templates");
    if (tmpl) {
        std::vector<CharacterPrimitive> edited = tmpl->primitives;
        if (!edited.empty()) edited[0].radii.x *= 1.12f;
        const GeometryTemplateKey derived =
            library.cloneForEdit(upperArm, edited, "upper-arm-custom");
        check(derived.valid() && derived != upperArm &&
                  derived.schemaVersion == upperArm.schemaVersion + 1,
              "COW clone creates a new versioned template key");
        check(library.uniqueTemplateCount() == 12,
              "COW clone adds one derived template");
        const GeometryTemplateKey originalRight = instance.regionTemplate(
            CharacterRegion::RightUpperArm);
        check(instance.setRegionTemplate(CharacterRegion::LeftUpperArm,
                                         derived),
              "character rebinds one region to the COW template");
        check(instance.regionTemplate(CharacterRegion::LeftUpperArm) ==
                  derived,
              "edited region uses derived template");
        check(instance.regionTemplate(CharacterRegion::RightUpperArm) ==
                  originalRight && originalRight == upperArm,
              "other arm keeps original shared template");
        check(other.regionTemplate(CharacterRegion::LeftUpperArm) == upperArm,
              "other character keeps original shared template");
        check(library.referenceCount(upperArm) == 3,
              "original template references decremented after rebind");
        check(library.referenceCount(derived) == 1,
              "derived template has one reference");
    }

    // Conservative SDF: ellipsoid field underestimates distance and normal
    // transforms correctly under rotation, non-uniform and mirrored scale.
    const GeometryTemplateKey headKey = def.regionTemplates[
        static_cast<size_t>(CharacterRegion::Head)];
    const CharacterGeometryTemplate* head = library.find(headKey);
    check(head != nullptr, "head template exists");
    if (head) {
        glm::vec3 localMin(0.0f), localMax(0.0f);
        for (const CharacterPrimitive& p : head->primitives) {
            glm::vec3 a(0.0f), b(0.0f);
            CharacterGeometryTemplate::computePrimitiveBounds(p, a, b);
            localMin = glm::min(localMin, a);
            localMax = glm::max(localMax, b);
        }
        check(head->localBoundsMin.x <= localMin.x &&
                  head->localBoundsMax.x >= localMax.x,
              "template conservative bounds enclose primitives");
        const float outside = head->evaluateLocal(
            head->localBoundsMax + glm::vec3(0.25f));
        check(outside > 0.0f && std::isfinite(outside),
              "template SDF positive outside bounds");
        const float inside = head->evaluateLocal(glm::vec3(0.0f, 0.095f, 0.005f));
        check(inside < 0.0f, "template SDF negative inside cranium");
        const float step = CharacterGeometryLibrary::conservativeStep(
            0.42f, 0.07f, 2.0f);
        check(closef(step, 0.175f), "conservative step subtracts error and divides by Lipschitz");
        check(closef(CharacterGeometryLibrary::conservativeStep(0.05f, 0.1f, 1.0f), 0.0f),
              "conservative step clamps to zero when error exceeds distance");

        const glm::vec3 position(0.0f, 1.6f, 0.0f);
        const glm::vec3 scale(1.0f);
        const glm::vec3 localPoint = head->localBoundsMax + glm::vec3(0.3f);
        const glm::vec3 worldPoint = position + localPoint;
        float localDist = 0.0f;
        const float worldDist = library.evaluateWorld(
            headKey, worldPoint, position, glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
            scale, &localDist);
        check(closef(worldDist, localDist, 1.0e-4f),
              "unit-scale world distance equals local conservative distance");
        const glm::vec3 scaled(2.0f, 1.0f, 0.5f);
        const glm::vec3 scaledWorld = position + localPoint * scaled;
        const float scaledDist = library.evaluateWorld(
            headKey, scaledWorld, position, glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
            scaled, &localDist);
        check(scaledDist <= localDist + 1.0e-4f &&
                  closef(scaledDist, localDist * 0.5f, 1.0e-3f),
              "non-uniform scale uses minimum-axis conservative distance");

        // Mirrored instance: local +X maps to world -X and the normal flips.
        glm::vec3 normal(0.0f);
        const glm::vec3 mirrorProbeLocal(0.30f, 0.095f, 0.005f);
        const glm::vec3 mirrorProbeWorld = position +
            glm::vec3(-mirrorProbeLocal.x, mirrorProbeLocal.y, mirrorProbeLocal.z);
        const float unmirroredProbeDist = library.evaluateWorld(
            headKey, position + mirrorProbeLocal, position,
            glm::quat(1.0f, 0.0f, 0.0f, 0.0f), scale);
        check(library.normalWorld(
                  headKey, mirrorProbeWorld, position,
                  glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
                  glm::vec3(-1.0f, 1.0f, 1.0f), normal),
              "mirrored instance normal evaluates");
        check(normal.x < -0.5f && finiteVec3(normal),
              "mirrored instance normal flips X direction");
        const float mirroredDist = library.evaluateWorld(
            headKey, mirrorProbeWorld, position,
            glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
            glm::vec3(-1.0f, 1.0f, 1.0f));
        check(closef(mirroredDist, unmirroredProbeDist, 1.0e-3f),
              "mirrored instance preserves conservative distance");

        // Rotation transform.
        const glm::quat rot = glm::angleAxis(glm::radians(35.0f),
                                             glm::vec3(0.0f, 1.0f, 0.0f));
        const glm::vec3 rotatedWorld = position + rot * localPoint;
        const float rotatedDist = library.evaluateWorld(
            headKey, rotatedWorld, position, rot, scale);
        check(closef(rotatedDist, worldDist, 1.0e-3f),
              "rigid rotation preserves conservative distance");
        check(library.normalWorld(headKey, rotatedWorld, position, rot, scale,
                                  normal) &&
                  finiteVec3(normal) && closef(glm::length(normal), 1.0f),
              "rotated instance normal is finite and unit length");
    }

    // Combined articulated character SDF evaluates finite values and obeys
    // conservative steps.
    const float footDistance = instance.evaluateSdf(glm::vec3(0.08f, 0.02f, 0.06f));
    check(std::isfinite(footDistance) && footDistance < 0.05f,
          "articulated character SDF near foot is finite and near surface");
    const float farDistance = instance.evaluateSdf(glm::vec3(0.0f, 3.0f, 0.0f));
    check(farDistance > 0.5f, "articulated character SDF positive far away");
    glm::vec3 normal(0.0f);
    check(instance.evaluateNormal(glm::vec3(0.0f, 3.0f, 0.0f), normal) &&
              finiteVec3(normal) && closef(glm::length(normal), 1.0f),
          "character normal is finite and unit length");
    check(instance.setRegionVisible(CharacterRegion::Head, false) &&
              !instance.isRegionVisible(CharacterRegion::Head),
          "region visibility toggles independently");
    instance.setRegionVisible(CharacterRegion::Head, true);
}

static void testGait() {
    CharacterGaitParameters params;
    check(params.valid(), "default gait parameters valid");
    CharacterSkeleton skeleton;
    CharacterGeometryLibrary library;
    library.createDefaultHumanTemplates();
    CharacterDefinition def = CharacterDefinition::defaultHuman();
    CharacterInstance instance;
    std::string err;
    check(instance.initialize(def, library, &err), "character init for gait");
    const GeometryTemplateKey footKey = def.regionTemplates[
        static_cast<size_t>(CharacterRegion::LeftFoot)];
    const CharacterGeometryTemplate* footTemplate = library.find(footKey);

    const int frameCount = 120;
    float minLeftAnkleY = 1.0e9f;
    float minRightAnkleY = 1.0e9f;
    float minFootBottomY = 1.0e9f;
    float maxFootBottomY = -1.0e9f;
    float pelvisMinY = 1.0e9f;
    float pelvisMaxY = -1.0e9f;
    float kneeMin = 1.0e9f, kneeMax = -1.0e9f;
    float ankleMin = 1.0e9f, ankleMax = -1.0e9f;
    float headYawMax = 0.0f;
    float prevRootZ = -1.0e9f;
    bool monotonicRoot = true;
    int leftOnly = 0, rightOnly = 0, bothContact = 0, neitherContact = 0;
    int oppositeArmFrames = 0, sampledArmFrames = 0;
    int leftStanceFrames = 0, rightStanceFrames = 0;
    bool leftPlantStable = true, rightPlantStable = true;
    bool finiteAll = true;
    bool kneePositive = true;
    float prevLeftPlant = 0.0f, prevRightPlant = 0.0f;
    bool havePrevLeft = false, havePrevRight = false;
    bool prevLeftStance = false, prevRightStance = false;

    for (int frame = 0; frame <= frameCount; ++frame) {
        const float t = static_cast<float>(frame) / 30.0f;
        SkeletonPose pose;
        GaitSample sample;
        if (!CharacterGait::evaluate(skeleton, params, t, pose, &sample)) {
            check(false, "gait evaluation succeeds");
            return;
        }
        check(finiteVec3(sample.leftAnkleTarget) &&
                  finiteVec3(sample.rightAnkleTarget) &&
                  std::isfinite(sample.leftFootPlantZ) &&
                  std::isfinite(sample.rightFootPlantZ),
              "gait samples finite");
        for (size_t i = 0; i < kCharacterBoneCount; ++i) {
            if (!finiteQuat(pose.localRotations[i])) finiteAll = false;
        }
        if (!finiteVec3(pose.rootPosition)) finiteAll = false;
        if (frame > 0 && sample.rootZ <= prevRootZ) monotonicRoot = false;
        prevRootZ = sample.rootZ;

        if (sample.leftStance && !sample.rightStance) ++leftOnly;
        if (sample.rightStance && !sample.leftStance) ++rightOnly;
        if (sample.leftStance && sample.rightStance) ++bothContact;
        if (!sample.leftStance && !sample.rightStance) ++neitherContact;

        if (sample.leftStance) {
            ++leftStanceFrames;
            if (havePrevLeft && prevLeftStance &&
                std::abs(sample.leftFootPlantZ - prevLeftPlant) > 1.0e-4f)
                leftPlantStable = false;
            prevLeftPlant = sample.leftFootPlantZ;
            prevLeftStance = true;
            havePrevLeft = true;
        } else {
            prevLeftStance = false;
        }
        if (sample.rightStance) {
            ++rightStanceFrames;
            if (havePrevRight && prevRightStance &&
                std::abs(sample.rightFootPlantZ - prevRightPlant) > 1.0e-4f)
                rightPlantStable = false;
            prevRightPlant = sample.rightFootPlantZ;
            prevRightStance = true;
            havePrevRight = true;
        } else {
            prevRightStance = false;
        }

        instance.pose() = pose;
        const auto world = skeleton.evaluateWorld(pose);
        const auto rotations = skeleton.evaluateWorldRotations(pose);
        const glm::vec3 leftAnkle = skeleton.boneWorldPosition(
            world, CharacterBoneId::LeftAnkle);
        const glm::vec3 rightAnkle = skeleton.boneWorldPosition(
            world, CharacterBoneId::RightAnkle);
        const glm::vec3 leftWrist = skeleton.boneWorldPosition(
            world, CharacterBoneId::LeftWrist);
        const glm::vec3 rightWrist = skeleton.boneWorldPosition(
            world, CharacterBoneId::RightWrist);
        const glm::vec3 pelvis = skeleton.boneWorldPosition(
            world, CharacterBoneId::Pelvis);
        minLeftAnkleY = std::min(minLeftAnkleY, leftAnkle.y);
        minRightAnkleY = std::min(minRightAnkleY, rightAnkle.y);
        pelvisMinY = std::min(pelvisMinY, pelvis.y);
        pelvisMaxY = std::max(pelvisMaxY, pelvis.y);

        // IK residual: evaluated ankles hit their planned targets closely.
        check(glm::length(leftAnkle - sample.leftAnkleTarget) < 0.015f,
              "left ankle IK target residual small at frame " +
                  std::to_string(frame));
        check(glm::length(rightAnkle - sample.rightAnkleTarget) < 0.015f,
              "right ankle IK target residual small at frame " +
                  std::to_string(frame));

        // Ground penetration check from the actual foot template primitives.
        if (footTemplate) {
            for (CharacterBoneId ankleBone :
                 {CharacterBoneId::LeftAnkle, CharacterBoneId::RightAnkle}) {
                const glm::vec3 bonePos =
                    skeleton.boneWorldPosition(world, ankleBone);
                const glm::quat boneRot =
                    rotations[static_cast<size_t>(ankleBone)];
                for (const CharacterPrimitive& prim :
                     footTemplate->primitives) {
                    const glm::vec3 center =
                        bonePos + boneRot * prim.center;
                    const glm::quat rotation =
                        glm::normalize(boneRot * prim.rotation);
                    const glm::vec3 radii = prim.radii;
                    const float lowest =
                        ellipsoidWorldLowestY(center, rotation, radii);
                    minFootBottomY = std::min(minFootBottomY, lowest);
                    maxFootBottomY = std::max(maxFootBottomY, lowest);
                }
            }
        }

        // Preferred gait phases: knee flexes during swing, ankle pitches.
        const glm::vec3 kneeEuler = glm::degrees(glm::eulerAngles(
            pose.localRotations[static_cast<size_t>(CharacterBoneId::LeftKnee)]));
        const glm::vec3 kneeEulerR = glm::degrees(glm::eulerAngles(
            pose.localRotations[static_cast<size_t>(CharacterBoneId::RightKnee)]));
        kneeMin = std::min(kneeMin, std::min(kneeEuler.x, kneeEulerR.x));
        kneeMax = std::max(kneeMax, std::max(kneeEuler.x, kneeEulerR.x));
        if (kneeEuler.x < -1.0f || kneeEulerR.x < -1.0f) kneePositive = false;
        const glm::vec3 ankleEuler = glm::degrees(glm::eulerAngles(
            pose.localRotations[static_cast<size_t>(CharacterBoneId::LeftAnkle)]));
        ankleMin = std::min(ankleMin, ankleEuler.x);
        ankleMax = std::max(ankleMax, ankleEuler.x);

        const glm::quat headWorld =
            rotations[static_cast<size_t>(CharacterBoneId::Head)];
        const glm::vec3 headEuler = glm::degrees(glm::eulerAngles(headWorld));
        headYawMax = std::max(headYawMax, std::abs(headEuler.y));

        const float legForward = leftAnkle.z - rightAnkle.z;
        const float armOpposition = rightWrist.z - leftWrist.z;
        if (std::abs(legForward) > 0.04f &&
            std::abs(armOpposition) > 0.02f) {
            ++sampledArmFrames;
            if (legForward * armOpposition > 0.0f) ++oppositeArmFrames;
        }
    }

    check(finiteAll, "all gait poses/quaternions finite");
    check(monotonicRoot && closef(prevRootZ - params.startZ,
                                  params.speed * 4.0f, 1.0e-3f),
          "root motion progresses forward exactly speed * 4 s");
    check(leftOnly > 0 && rightOnly > 0 && bothContact > 0 && neitherContact == 0,
          "alternating stance with double-support contact phases");
    check(leftStanceFrames > 40 && rightStanceFrames > 40,
          "both feet have substantial stance phases");
    check(leftPlantStable && rightPlantStable,
          "planted foot world position remains locked during stance");
    check(minLeftAnkleY > 0.05f && minRightAnkleY > 0.05f,
          "ankles stay above ground plane");
    check(minFootBottomY > -0.01f,
          "foot geometry never penetrates below ground plane (min bottom=" +
              std::to_string(minFootBottomY) + ")");
    check(minFootBottomY < 0.03f,
          "at least one stance foot contacts the ground closely");
    check(pelvisMaxY - pelvisMinY > 0.015f,
          "pelvis exhibits vertical oscillation");
    check(kneePositive && kneeMax > 20.0f && kneeMin >= -0.5f,
          "knees flex positively and extend to stance");
    check(ankleMax - ankleMin > 8.0f,
          "ankles exercise dorsiflexion/plantarflexion range");
    check(headYawMax < 20.0f, "head remains reasonably stable and forward-facing");
    check(sampledArmFrames > 60 &&
              oppositeArmFrames >= static_cast<int>(sampledArmFrames * 0.85),
          "arms swing opposite to legs");

    // In-place mode keeps joint cycle but root Z fixed.
    AnimationProject inPlace = HumanWalkAnimation::buildProject(
        "assets/scenes/human-character.vkscene", params, true,
        RenderSettings{});
    check(!inPlace.sequences.empty(), "in-place project builds");
    if (!inPlace.sequences.empty()) {
        AnimationValue start, end;
        check(inPlace.sequences[0].evaluateTrack("Character.Root.Position", 0.0, start) &&
                  inPlace.sequences[0].evaluateTrack("Character.Root.Position", 4.0, end),
              "in-place root position evaluates");
        check(closef(start.vec3().z, 0.0f, 1.0e-5f) &&
                  closef(end.vec3().z, 0.0f, 1.0e-5f),
              "in-place walk has no forward root translation");
        AnimationValue q0, q1;
        check(inPlace.sequences[0].evaluateTrack("Character.LeftHip.Rotation", 0.0, q0) &&
                  inPlace.sequences[0].evaluateTrack("Character.LeftHip.Rotation", 4.0, q1),
              "in-place hip rotation evaluates at loop ends");
        const float dot = std::abs(glm::dot(q0.quat(), q1.quat()));
        check(dot > 0.999f, "in-place cycle pose matches at loop boundary");
    }
}

static void testPropertyChannelsAndRegistry() {
    check(CharacterPropertyChannels::bonePropertyId(
              CharacterBoneId::LeftShoulder) ==
              "Character.LeftShoulder.Rotation",
          "bone property id uses stable compact display name");
    check(CharacterPropertyChannels::bonePropertyId(
              CharacterBoneId::LeftIndexProximal) ==
              "Character.LeftIndexProximal.Rotation",
          "detail finger property id stable");
    check(CharacterPropertyChannels::bonePropertyId(
              CharacterBoneId::LeftToe2Proximal) ==
              "Character.LeftToe2Proximal.Rotation",
          "detail toe property id stable");
    CharacterBoneId parsed = CharacterBoneId::Root;
    check(CharacterPropertyChannels::boneFromPropertySuffix(
              "LeftShoulder.Rotation", parsed) &&
              parsed == CharacterBoneId::LeftShoulder,
          "compact bone suffix resolves to shoulder");
    check(CharacterPropertyChannels::boneFromPropertySuffix(
              "Bone.arm.left.shoulder.Rotation", parsed) &&
              parsed == CharacterBoneId::LeftShoulder,
          "generic stable-key bone suffix resolves to shoulder");
    check(!CharacterPropertyChannels::boneFromPropertySuffix(
              "NotABone.Rotation", parsed),
          "unknown bone property suffix rejected");
    for (size_t i = 0; i < kCharacterBoneCount; ++i) {
        const auto bone = static_cast<CharacterBoneId>(i);
        const std::string suffix =
            CharacterPropertyChannels::bonePropertyId(bone).substr(10);
        CharacterBoneId roundtrip = CharacterBoneId::Root;
        check(CharacterPropertyChannels::boneFromPropertySuffix(suffix,
                                                               roundtrip) &&
                  roundtrip == bone,
              "bone property id round-trips for every skeleton bone");
    }
    AnimationPropertyRegistry registry;
    registry.registerBuiltins();
    for (size_t i = 0; i < kCharacterBoneCount; ++i) {
        const auto bone = static_cast<CharacterBoneId>(i);
        const std::string id = CharacterPropertyChannels::bonePropertyId(bone);
        check(registry.find(id) != nullptr,
              "registry registers articulated bone channel: " + id);
    }
    const char* facialAndMuscle[] = {
        "Character.Face.Jaw.Open", "Character.Face.LeftEye.Blink",
        "Character.Face.Gaze.Yaw", "Character.Muscles.BicepsLeft.Activation",
        "Character.Muscles.DeltoidLeft.Activation",
        "Character.Body.VisceralFat"};
    for (const char* id : facialAndMuscle) {
        const AnimationPropertyDescriptor* descriptor = registry.find(id);
        check(descriptor != nullptr && descriptor->category == "Character",
              std::string("Character anatomy property registered: ") + id);
    }
}

static void testWalkingProject() {
    CharacterGaitParameters params;
    const AnimationProject project = HumanWalkAnimation::buildProject(
        "assets/scenes/human-character.vkscene", params);
    check(!project.sequences.empty(), "walking project contains a sequence");
    if (project.sequences.empty()) return;
    check(closef(static_cast<float>(project.durationSeconds), 4.0f, 1.0e-6f),
          "project duration exactly 4.0 s");
    check(closef(static_cast<float>(project.frameRate()), 30.0f, 1.0e-6f),
          "project frame rate 30 FPS");
    AnimationClock clock;
    project.configureClock(clock);
    check(clock.frameCount() == 120, "project clock frame count is 120");
    check(closef(static_cast<float>(clock.frameDurationSeconds()), 1.0f / 30.0f, 1.0e-6f),
          "fixed frame duration 1/30 s");
    const AnimationSequence& seq = project.sequences[0];
    check(closef(static_cast<float>(seq.durationSeconds), 4.0f, 1.0e-6f),
          "active sequence duration exactly 4.0 s");
    check(seq.renderSettings.videoCodec == VideoCodec::H264 &&
              seq.renderSettings.outputMode == OutputMode::Mp4,
          "walking project exports H.264 MP4");
    check(seq.renderSettings.frameRangeAll &&
              seq.renderSettings.frameStart == -1 &&
              seq.renderSettings.frameEnd == -1,
          "walking project renders full 0..119 frame range");
    check(seq.renderSettings.videoPath == "human_walk_4s_banner.mp4" &&
              project.renderSettings.videoPath == "human_walk_4s_banner.mp4",
          "walking project exports the new banner MP4 path");
    check(seq.overlayLayers.size() == 1 &&
              seq.overlayLayers[0].id == "branding-banner" &&
              seq.overlayLayers[0].type == OverlayLayerType::Video &&
              seq.overlayLayers[0].chromaKey &&
              seq.overlayLayers[0].height == 480.0f &&
              seq.overlayLayers[0].videoPath ==
                  "assets/branding/developed-by-banner.mp4",
          "walking project keeps the default branding banner overlay");
    check(seq.tracks.size() == 150,
          "walking project has 150 tracks (full skeleton + anatomy channels + camera/env)");

    const char* requiredTracks[] = {
        "Character.Root.Position",
        "Character.Root.Rotation",
        "Character.Pelvis.Rotation",
        "Character.Pelvis.VerticalOffset",
        "Character.Spine.Rotation",
        "Character.Chest.Rotation",
        "Character.Neck.Rotation",
        "Character.Head.Rotation",
        "Character.LeftHip.Rotation",
        "Character.LeftKnee.Rotation",
        "Character.LeftAnkle.Rotation",
        "Character.RightHip.Rotation",
        "Character.RightKnee.Rotation",
        "Character.RightAnkle.Rotation",
        "Character.LeftShoulder.Rotation",
        "Character.LeftElbow.Rotation",
        "Character.LeftWrist.Rotation",
        "Character.RightShoulder.Rotation",
        "Character.RightElbow.Rotation",
        "Character.RightWrist.Rotation",
        "Character.LeftClavicle.Rotation",
        "Character.RightClavicle.Rotation",
        "Character.LeftScapula.Rotation",
        "Character.RightScapula.Rotation",
        "Character.Lumbar1.Rotation",
        "Character.Thoracic1.Rotation",
        "Character.Cervical1.Rotation",
        "Character.LeftIndexMiddle.Rotation",
        "Character.RightLittleDistal.Rotation",
        "Character.LeftThumbDistal.Rotation",
        "Character.LeftHalluxDistal.Rotation",
        "Character.RightToe5Distal.Rotation",
        "Character.Body.Breathing",
        "Character.Body.Heartbeat",
        "Character.Body.Fat",
        "Character.Body.SubcutaneousFat",
        "Character.Body.VisceralFat",
        "Character.LeftFoot.ToeCurl",
        "Character.RightFoot.ToeCurl",
        "Character.LeftFoot.Arch",
        "Character.RightFoot.Arch",
        "Character.LeftHand.TendonVisibility",
        "Character.RightHand.TendonVisibility",
        "Character.LeftHand.ThumbOpposition",
        "Character.RightHand.ThumbOpposition",
        "Character.Muscles.QuadricepsLeft.Activation",
        "Character.Muscles.QuadricepsRight.Activation",
        "Character.Muscles.HamstringsLeft.Activation",
        "Character.Muscles.GastrocnemiusRight.Activation",
        "Character.Muscles.SoleusLeft.Activation",
        "Character.Muscles.GluteusRight.Activation",
        "Character.Muscles.DeltoidLeft.Activation",
        "Character.Muscles.BicepsLeft.Activation",
        "Character.Muscles.TricepsRight.Activation",
        "Character.Muscles.RectusAbdominis.Activation",
        "Character.Muscles.ErectorSpinae.Activation",
        "Character.Muscles.Trapezius.Activation",
        "Character.Muscles.LatissimusDorsi.Activation",
        "Character.Muscles.PectoralisMajor.Activation",
        "Character.Muscles.Diaphragm.Activation",
        "Character.Muscles.ThenarLeft.Activation",
        "Character.Muscles.ThenarRight.Activation",
    };
    for (const char* id : requiredTracks) {
        const AnimationTrack* track = seq.findTrack(id);
        check(track != nullptr, std::string("required track present: ") + id);
        if (track) {
            check(track->keyframes.size() >= 121,
                  std::string("track sampled for all 120 frames: ") + id);
            check(track->keyframes.front().timeSeconds == 0.0 &&
                      closef(static_cast<float>(track->keyframes.back().timeSeconds),
                             4.0f, 1.0e-6f),
                  std::string("track spans 0..4 s: ") + id);
        }
    }
    const char* constantTracks[] = {
        "Character.Body.BreathRate", "Character.Body.PosturalSway",
        "Character.Face.Jaw.Open", "Character.Face.LeftEye.Blink",
        "Character.Face.RightEye.Blink", "Character.Face.Gaze.Yaw",
        "Character.Face.Gaze.Pitch", "Character.LeftShoulder.Abduction",
        "Character.RightShoulder.Abduction"};
    for (const char* id : constantTracks) {
        const AnimationTrack* track = seq.findTrack(id);
        check(track != nullptr && track->keyframes.size() == 2,
              std::string("constant anatomy track present: ") + id);
    }

    AnimationPropertyRegistry registry;
    registry.registerBuiltins();
    for (const AnimationTrack& track : seq.tracks) {
        if (track.propertyId.rfind("Character.", 0) != 0) continue;
        check(registry.find(track.propertyId) != nullptr,
              "every Character track is a registered property: " +
                  track.propertyId);
        if (track.propertyId.rfind("Character.Root.", 0) == 0) continue;
        const std::string suffix = track.propertyId.substr(10);
        if (suffix.size() > 9 &&
            suffix.compare(suffix.size() - 9, 9, ".Rotation") == 0) {
            CharacterBoneId bone = CharacterBoneId::Root;
            check(CharacterPropertyChannels::boneFromPropertySuffix(suffix, bone),
                  "every Rotation track maps to a controller bone: " +
                      track.propertyId);
        }
    }
    for (const char* id : requiredTracks)
        check(registry.find(id) != nullptr,
              std::string("property registered in Animation Studio: ") + id);

    // Every gait-articulated bone is animated by its generated track.
    const std::vector<CharacterBoneId> gaitBones =
        HumanWalkAnimation::gaitDrivenBones();
    check(gaitBones.size() == 86,
          "CharacterGait articulates 86 skeleton bones in the walk");
    for (CharacterBoneId bone : gaitBones) {
        const std::string id = CharacterPropertyChannels::bonePropertyId(bone);
        const AnimationTrack* track = seq.findTrack(id);
        check(track != nullptr && track->keyframes.size() == 121,
              "gait bone track present and sampled: " + id);
    }
    bool gaitTracksMatch = true;
    bool gaitTrackBonesVary = true;
    CharacterSkeleton skeleton;
    for (int frame : {0, 17, 30, 60, 91, 120}) {
        const double t = static_cast<double>(frame) / 30.0;
        SkeletonPose pose;
        if (!CharacterGait::evaluate(skeleton, params,
                                     static_cast<float>(t), pose)) {
            gaitTracksMatch = false;
            break;
        }
        for (CharacterBoneId bone : gaitBones) {
            const std::string id =
                CharacterPropertyChannels::bonePropertyId(bone);
            AnimationValue value;
            if (!seq.evaluateTrack(id, t, value) ||
                std::abs(glm::dot(
                    glm::normalize(value.quat()),
                    glm::normalize(pose.localRotations[
                        static_cast<size_t>(bone)]))) < 0.9999f) {
                gaitTracksMatch = false;
            }
        }
    }
    for (CharacterBoneId bone : gaitBones) {
        const std::string id = CharacterPropertyChannels::bonePropertyId(bone);
        const AnimationTrack* track = seq.findTrack(id);
        if (!track || track->keyframes.size() < 2) {
            gaitTrackBonesVary = false;
            continue;
        }
        bool varies = false;
        const glm::quat first = track->keyframes.front().value.quat();
        for (const AnimationKeyframe& key : track->keyframes) {
            if (std::abs(glm::dot(first, key.value.quat())) < 0.99999f) {
                varies = true;
                break;
            }
        }
        if (!varies) gaitTrackBonesVary = false;
    }
    check(gaitTracksMatch,
          "generated bone tracks match CharacterGait poses across the cycle");
    check(gaitTrackBonesVary,
          "every articulated gait bone track changes over the 4 s cycle");

    // Dynamic anatomy channels change over the 4 s cycle and stay in range.
    auto channelRange = [&](const char* id, float& minimum, float& maximum) {
        minimum = 1.0e9f;
        maximum = -1.0e9f;
        bool found = false;
        for (int frame = 0; frame <= 120; ++frame) {
            AnimationValue value;
            if (!seq.evaluateTrack(id, static_cast<double>(frame) / 30.0,
                                   value))
                continue;
            found = true;
            const float v = value.component(0);
            minimum = std::min(minimum, v);
            maximum = std::max(maximum, v);
        }
        if (!found) {
            minimum = 0.0f;
            maximum = 0.0f;
        }
        return found;
    };
    const char* muscleChannels[] = {
        "Character.Muscles.QuadricepsLeft.Activation",
        "Character.Muscles.QuadricepsRight.Activation",
        "Character.Muscles.HamstringsLeft.Activation",
        "Character.Muscles.HamstringsRight.Activation",
        "Character.Muscles.GastrocnemiusLeft.Activation",
        "Character.Muscles.GastrocnemiusRight.Activation",
        "Character.Muscles.SoleusLeft.Activation",
        "Character.Muscles.SoleusRight.Activation",
        "Character.Muscles.GluteusLeft.Activation",
        "Character.Muscles.GluteusRight.Activation",
        "Character.Muscles.DeltoidLeft.Activation",
        "Character.Muscles.DeltoidRight.Activation",
        "Character.Muscles.BicepsLeft.Activation",
        "Character.Muscles.BicepsRight.Activation",
        "Character.Muscles.TricepsLeft.Activation",
        "Character.Muscles.TricepsRight.Activation",
        "Character.Muscles.RectusAbdominis.Activation",
        "Character.Muscles.ErectorSpinae.Activation",
        "Character.Muscles.Trapezius.Activation",
        "Character.Muscles.LatissimusDorsi.Activation",
        "Character.Muscles.PectoralisMajor.Activation",
        "Character.Muscles.Diaphragm.Activation",
        "Character.Muscles.ThenarLeft.Activation",
        "Character.Muscles.ThenarRight.Activation"};
    for (const char* id : muscleChannels) {
        float lo = 0.0f, hi = 0.0f;
        check(channelRange(id, lo, hi),
              std::string("muscle activation track present: ") + id);
        check(lo >= -1.0e-4f && hi <= 1.0001f,
              std::string("muscle activation stays in [0,1]: ") + id);
        check(hi - lo > 0.005f,
              std::string("muscle activation varies over gait: ") + id);
    }
    float lo = 0.0f, hi = 0.0f;
    check(channelRange("Character.Muscles.QuadricepsLeft.Activation", lo, hi) &&
              hi - lo > 0.15f,
          "quadriceps activation has a strong gait range");
    check(channelRange("Character.Muscles.DeltoidLeft.Activation", lo, hi) &&
              hi - lo > 0.15f,
          "deltoid activation follows arm swing");
    check(channelRange("Character.Muscles.Diaphragm.Activation", lo, hi) &&
              hi - lo > 0.25f,
          "diaphragm activation follows breathing");
    check(channelRange("Character.LeftFoot.ToeCurl", lo, hi) &&
              lo < -0.1f && hi > 0.0f,
          "left toe curl exercises toe-off extension and swing curl");
    check(channelRange("Character.RightFoot.ToeCurl", lo, hi) &&
              lo < -0.1f,
          "right toe curl exercises opposite-phase toe-off");
    check(channelRange("Character.LeftFoot.Arch", lo, hi) && hi - lo > 0.08f,
          "left foot arch modulates across stance");
    check(channelRange("Character.LeftHand.TendonVisibility", lo, hi) &&
              hi - lo > 0.05f,
          "left hand tendon visibility follows finger curl");
    check(channelRange("Character.RightHand.ThumbOpposition", lo, hi) &&
              hi - lo > 0.03f,
          "right thumb opposition follows finger curl");
    check(channelRange("Character.Body.Fat", lo, hi) && hi - lo > 0.008f &&
              lo > 0.10f && hi < 0.22f,
          "body fat soft-tissue envelope modulates subtly");
    check(channelRange("Character.Body.Heartbeat", lo, hi) && hi - lo > 0.02f,
          "heartbeat amplitude varies");

    std::string error;
    check(project.validate(&error), "walking project validates: " + error);
    const std::string serialized = project.serialize();
    AnimationProject reopened;
    check(reopened.deserialize(serialized, &error),
          "walking project JSON deserializes: " + error);
    check(reopened.contentHash() == project.contentHash(),
          "reopened walking project has identical content hash");
    check(reopened.serialize() == serialized,
          "walking project deterministic round-trip byte identical");
    const AnimationProject again = HumanWalkAnimation::buildProject(
        "assets/scenes/human-character.vkscene", params);
    check(again.serialize() == serialized,
          "walking project generation is deterministic");
    check(project.sceneRecipe.sceneType == "referenced" &&
              project.sceneReferencePath().find("human-character.vkscene") !=
                  std::string::npos,
          "walking project references human-character.vkscene");
    bool hasAnatomyFeature = false;
    for (const std::string& feature : project.sceneRecipe.requiredFeatures)
        if (feature == "character-anatomy") hasAnatomyFeature = true;
    check(hasAnatomyFeature,
          "walking project requests the character-anatomy feature");

    // Deterministic track playback: root progresses, finite values, fixed
    // frame timestamps exactly k/30.
    double previousZ = -1.0e9;
    bool rootAdvance = true;
    bool allFinite = true;
    for (int frame = 0; frame < 120; ++frame) {
        const double t = clock.timeForFrame(frame);
        check(closef(static_cast<float>(t), static_cast<float>(frame) / 30.0f,
                     1.0e-6f),
              "frame timestamp exact");
        std::unordered_map<std::string, AnimationValue> values;
        seq.evaluate(t, values);
        const auto rootIt = values.find("Character.Root.Position");
        if (rootIt == values.end() ||
            !finiteVec3(rootIt->second.vec3())) {
            allFinite = false;
        } else {
            const double z = rootIt->second.vec3().z;
            if (z <= previousZ) rootAdvance = false;
            previousZ = z;
        }
        for (const auto& [id, value] : values) {
            if (id.rfind("Character.", 0) != 0) continue;
            if (value.type == AnimationValueType::Quat) {
                if (!finiteQuat(value.quat())) allFinite = false;
            } else if (value.type == AnimationValueType::Vec3) {
                if (!finiteVec3(value.vec3())) allFinite = false;
            } else if (!std::isfinite(value.component(0))) {
                allFinite = false;
            }
        }
    }
    check(rootAdvance, "walking playback root progresses monotonically forward");
    check(allFinite, "walking playback produces only finite values");
    check(closef(static_cast<float>(previousZ -
                                    params.startZ - params.speed * (119.0f / 30.0f)),
                 0.0f, 0.05f),
          "render frame 119 root matches speed * t");

    // In-place mode keeps the full joint/anatomy tracks and cycle while root Z
    // stays fixed; its saved video path is the separate in-place banner MP4.
    const AnimationProject inPlace = HumanWalkAnimation::buildProject(
        "assets/scenes/human-character.vkscene", params, true,
        RenderSettings{});
    check(!inPlace.sequences.empty(), "in-place project builds");
    if (!inPlace.sequences.empty()) {
        const AnimationSequence& inPlaceSeq = inPlace.sequences[0];
        check(inPlaceSeq.tracks.size() == 150,
              "in-place project keeps all 150 tracked channels");
        check(inPlace.renderSettings.videoPath ==
                  "human_walk_in_place_4s_banner.mp4" &&
                  inPlaceSeq.renderSettings.videoPath ==
                      "human_walk_in_place_4s_banner.mp4",
              "in-place project uses the in-place banner MP4 path");
        check(inPlaceSeq.overlayLayers.size() == 1 &&
                  inPlaceSeq.overlayLayers[0].id == "branding-banner",
              "in-place project keeps branding banner overlay");
        AnimationValue start, end;
        check(inPlaceSeq.evaluateTrack("Character.Root.Position", 0.0, start) &&
                  inPlaceSeq.evaluateTrack("Character.Root.Position", 4.0, end),
              "in-place root position evaluates");
        check(closef(start.vec3().z, 0.0f, 1.0e-5f) &&
                  closef(end.vec3().z, 0.0f, 1.0e-5f),
              "in-place walk has no forward root translation");
        for (const char* id : {"Character.LeftHip.Rotation",
                               "Character.RightHip.Rotation",
                               "Character.LeftIndexMiddle.Rotation",
                               "Character.LeftHalluxProximal.Rotation",
                               "Character.Lumbar1.Rotation",
                               "Character.Muscles.QuadricepsLeft.Activation",
                               "Character.Body.Breathing"}) {
            const AnimationTrack* track = inPlaceSeq.findTrack(id);
            check(track != nullptr && track->keyframes.size() >= 121,
                  std::string("in-place channel sampled: ") + id);
            if (!track) continue;
            if (track->valueType == AnimationValueType::Quat) {
                AnimationValue q0, q1;
                inPlaceSeq.evaluateTrack(id, 0.0, q0);
                inPlaceSeq.evaluateTrack(id, 4.0, q1);
                check(std::abs(glm::dot(q0.quat(), q1.quat())) > 0.999f,
                      std::string("in-place loop pose matches at boundary: ") +
                          id);
            }
        }
    }
}

int main() {
    testIdentifiersAndSkeleton();
    testGeometryLibrary();
    testGait();
    testPropertyChannelsAndRegistry();
    testWalkingProject();
    std::cout << "human_character_test: " << gChecks << " checks, "
              << gFailures << " failures\n";
    return gFailures == 0 ? 0 : 1;
}
