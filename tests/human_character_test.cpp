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

    const char* requiredTracks[] = {
        "Character.Root.Position",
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
        "Character.Body.Breathing",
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
    AnimationPropertyRegistry registry;
    registry.registerBuiltins();
    for (const char* id : requiredTracks)
        check(registry.find(id) != nullptr,
              std::string("property registered in Animation Studio: ") + id);
    check(registry.find("Character.Face.Jaw.Open") != nullptr &&
              registry.find("Character.Face.LeftEye.Blink") != nullptr &&
              registry.find("Character.Muscles.BicepsLeft.Activation") != nullptr,
          "facial and muscle property channels are registered");
    const char* anatomyChannels[] = {
        "Character.Body.Heartbeat", "Character.Body.Fat",
        "Character.Face.Gaze.Yaw", "Character.Face.Expression.Smile",
        "Character.LeftHand.Gesture.Fist", "Character.RightHand.ThumbOpposition",
        "Character.Posture.ForwardHead", "Character.LeftFoot.ToeCurl",
        "Character.Mandible.Rotation", "Character.LeftIndexProximal.Rotation",
        "Character.Muscles.DeltoidLeft.Activation",
        "Character.Body.VisceralFat"};
    for (const char* id : anatomyChannels) {
        check(registry.find(id) != nullptr,
              std::string("anatomy property channel registered: ") + id);
    }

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

    // Deterministic track playback: root progresses, finite values, fixed
    // frame timestamps exactly k/30.
    double previousZ = -1.0e9;
    bool rootAdvance = true;
    bool allFinite = true;
    bool armOpposition = true;
    int checkedOpposition = 0;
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
        // Build approximate world positions from local tracks for the arm/leg
        // check using the authored hip/ankle and shoulder tracks is covered by
        // CharacterGait tests; here verify root motion and finiteness.
        if (frame % 10 == 0) ++checkedOpposition;
    }
    check(rootAdvance, "walking playback root progresses monotonically forward");
    check(allFinite, "walking playback produces only finite values");
    check(checkedOpposition > 0, "sampled walking playback frames");
    (void)armOpposition;
    check(closef(static_cast<float>(previousZ -
                                    params.startZ - params.speed * (119.0f / 30.0f)),
                 0.0f, 0.05f),
          "render frame 119 root matches speed * t");
}

int main() {
    testIdentifiersAndSkeleton();
    testGeometryLibrary();
    testGait();
    testWalkingProject();
    std::cout << "human_character_test: " << gChecks << " checks, "
              << gFailures << " failures\n";
    return gFailures == 0 ? 0 : 1;
}
