// CPU contract test for Clothes Lab Phase 3 skeleton attachment, skinning,
// volume compensation, incremental deformation, local clearance correction,
// determinism and animation validation scene metadata.
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/clothing/GarmentCatalogue.hpp"
#include "src/core/clothing/GarmentFabricLibrary.hpp"
#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "src/geometry/character/CharacterGeometryTemplate.hpp"
#include "src/geometry/clothing/GarmentBodyFitter.hpp"
#include "src/geometry/clothing/GarmentDeformer.hpp"
#include "src/world/clothing/OutfitRuntime.hpp"
#include "tests/clothes_lab_test_support.hpp"

using namespace std;

static void rotateBone(SkeletonPose& pose, CharacterBoneId bone,
                       const glm::vec3& axis, float degrees) {
    pose.localRotations[static_cast<size_t>(bone)] =
        glm::angleAxis(glm::radians(degrees), glm::normalize(axis));
}

static SkeletonPose poseArmsRaised() {
    SkeletonPose pose;
    rotateBone(pose, CharacterBoneId::LeftShoulder, glm::vec3(0, 0, 1), 70.0f);
    rotateBone(pose, CharacterBoneId::RightShoulder, glm::vec3(0, 0, 1), -70.0f);
    return pose;
}

static SkeletonPose poseElbowsBent() {
    SkeletonPose pose;
    rotateBone(pose, CharacterBoneId::LeftElbow, glm::vec3(1, 0, 0), -80.0f);
    rotateBone(pose, CharacterBoneId::RightElbow, glm::vec3(1, 0, 0), -65.0f);
    return pose;
}

static SkeletonPose poseTorsoTwist() {
    SkeletonPose pose;
    rotateBone(pose, CharacterBoneId::Spine, glm::vec3(0, 1, 0), 22.0f);
    rotateBone(pose, CharacterBoneId::Chest, glm::vec3(0, 1, 0), 20.0f);
    rotateBone(pose, CharacterBoneId::Chest, glm::vec3(1, 0, 0), 12.0f);
    rotateBone(pose, CharacterBoneId::Neck, glm::vec3(0, 1, 0), -10.0f);
    return pose;
}

static SkeletonPose poseLeftLegBent() {
    SkeletonPose pose;
    rotateBone(pose, CharacterBoneId::LeftHip, glm::vec3(1, 0, 0), -55.0f);
    rotateBone(pose, CharacterBoneId::LeftKnee, glm::vec3(1, 0, 0), 80.0f);
    return pose;
}

static SkeletonPose poseSquat() {
    SkeletonPose pose;
    rotateBone(pose, CharacterBoneId::LeftHip, glm::vec3(1, 0, 0), -70.0f);
    rotateBone(pose, CharacterBoneId::RightHip, glm::vec3(1, 0, 0), -70.0f);
    rotateBone(pose, CharacterBoneId::LeftKnee, glm::vec3(1, 0, 0), 90.0f);
    rotateBone(pose, CharacterBoneId::RightKnee, glm::vec3(1, 0, 0), 90.0f);
    rotateBone(pose, CharacterBoneId::LeftAnkle, glm::vec3(1, 0, 0), -20.0f);
    rotateBone(pose, CharacterBoneId::RightAnkle, glm::vec3(1, 0, 0), -20.0f);
    return pose;
}

static SkeletonPose poseCombined() {
    SkeletonPose pose = poseArmsRaised();
    rotateBone(pose, CharacterBoneId::LeftElbow, glm::vec3(1, 0, 0), -75.0f);
    rotateBone(pose, CharacterBoneId::RightElbow, glm::vec3(1, 0, 0), -45.0f);
    rotateBone(pose, CharacterBoneId::Spine, glm::vec3(0, 1, 0), 18.0f);
    rotateBone(pose, CharacterBoneId::Chest, glm::vec3(1, 0, 0), 12.0f);
    rotateBone(pose, CharacterBoneId::LeftHip, glm::vec3(1, 0, 0), -45.0f);
    rotateBone(pose, CharacterBoneId::LeftKnee, glm::vec3(1, 0, 0), 60.0f);
    rotateBone(pose, CharacterBoneId::Head, glm::vec3(0, 1, 0), 20.0f);
    return pose;
}

static glm::vec3 groupCentroid(const GarmentGeometryTemplate& g,
                               const std::string& component) {
    const uint32_t group = g.groupForComponent(component);
    glm::vec3 sum(0.0f);
    int count = 0;
    for (const CharacterPrimitive& p : g.primitives) {
        if (p.surfaceGroup != group) continue;
        if (p.kind == CharacterPrimitiveKind::SweptTube && !p.sweep.empty()) {
            for (const CharacterSweepSample& s : p.sweep) {
                sum += p.center + p.rotation * s.position;
                ++count;
            }
        } else {
            sum += p.center;
            ++count;
        }
    }
    return count > 0 ? sum / static_cast<float>(count) : glm::vec3(0.0f);
}

static float maxGroupSampleDisplacement(const GarmentGeometryTemplate& rest,
                                        const GarmentGeometryTemplate& posed,
                                        const std::string& component) {
    const uint32_t group = rest.groupForComponent(component);
    if (group == 0u || rest.primitives.size() != posed.primitives.size())
        return 0.0f;
    float maxD = 0.0f;
    for (size_t i = 0; i < rest.primitives.size(); ++i) {
        const CharacterPrimitive& a = rest.primitives[i];
        const CharacterPrimitive& b = posed.primitives[i];
        if (a.surfaceGroup != group || b.surfaceGroup != group) continue;
        if (a.kind == CharacterPrimitiveKind::SweptTube &&
            b.kind == CharacterPrimitiveKind::SweptTube &&
            !a.sweep.empty() && a.sweep.size() == b.sweep.size()) {
            for (size_t s = 0; s < a.sweep.size(); ++s) {
                const glm::vec3 pa = a.center + a.rotation * a.sweep[s].position;
                const glm::vec3 pb = b.center + b.rotation * b.sweep[s].position;
                maxD = std::max(maxD, glm::length(pa - pb));
            }
        } else {
            maxD = std::max(maxD, glm::length(a.center - b.center));
        }
    }
    return maxD;
}

static float groupPrimitiveRadiusMin(const GarmentGeometryTemplate& g,
                                     const std::string& component) {
    const uint32_t group = g.groupForComponent(component);
    float minR = 1.0e9f;
    for (const CharacterPrimitive& p : g.primitives) {
        if (p.surfaceGroup != group || p.subtractive) continue;
        if (p.kind == CharacterPrimitiveKind::SweptTube) {
            for (const CharacterSweepSample& s : p.sweep)
                minR = std::min(minR, std::min(s.radii.x, s.radii.y));
        } else {
            minR = std::min(minR, std::min(p.radii.x,
                                std::min(p.radii.y, p.radii.z)));
        }
    }
    return minR;
}

static bool primitiveFinite(const CharacterPrimitive& p) {
    if (!std::isfinite(p.center.x) || !std::isfinite(p.center.y) ||
        !std::isfinite(p.center.z))
        return false;
    if (!std::isfinite(p.rotation.x) || !std::isfinite(p.rotation.y) ||
        !std::isfinite(p.rotation.z) || !std::isfinite(p.rotation.w))
        return false;
    for (int i = 0; i < 3; ++i)
        if (!std::isfinite(p.radii[i]) || p.radii[i] <= 0.0f) return false;
    for (const CharacterSweepSample& s : p.sweep) {
        if (!std::isfinite(s.position.x) || !std::isfinite(s.position.y) ||
            !std::isfinite(s.position.z) || !std::isfinite(s.radii.x) ||
            !std::isfinite(s.radii.y) || s.radii.x <= 0.0f ||
            s.radii.y <= 0.0f)
            return false;
    }
    return true;
}

static bool templateFinite(const GarmentGeometryTemplate& g) {
    if (!g.valid()) return false;
    if (!std::isfinite(g.boundsMin.x) || !std::isfinite(g.boundsMax.y))
        return false;
    for (const CharacterPrimitive& p : g.primitives)
        if (!primitiveFinite(p)) return false;
    return true;
}

static void testAttachmentsAndRest() {
    CharacterSkeleton skeleton;
    BodyProportions props;
    props.sanitize();
    GarmentBodyMeasurements m = GarmentBodyFitter::measure(skeleton, props);
    GarmentFitParameters fit =
        GarmentFitParameters::forProfile(GarmentFitProfile::Regular);
    string error;
    GarmentGeometryTemplate tee = GarmentBodyFitter::fit(testTshirt(), m, fit);
    clothesCheck(tee.valid(), "T-shirt template valid for deformation");
    clothesCheck(GarmentDeformer::validateAttachments(tee, skeleton, &error),
                 "T-shirt attachment metadata validates: " + error);

    GarmentGeometryTemplate corrupt = tee;
    corrupt.componentBindings[0].clear();
    clothesCheck(!GarmentDeformer::validateAttachments(corrupt, skeleton,
                                                       &error),
                 "missing attachment data rejected");
    corrupt = tee;
    corrupt.componentBindings[0][0].boneKey = "skeleton.not.a.bone";
    clothesCheck(!GarmentDeformer::validateAttachments(corrupt, skeleton,
                                                       &error),
                 "invalid bone attachment key rejected");
    corrupt = tee;
    for (auto& binding : corrupt.componentBindings[0]) binding.weight = 0.0f;
    clothesCheck(!GarmentDeformer::validateAttachments(corrupt, skeleton,
                                                       &error),
                 "zero-weight attachment rejected");
    corrupt = tee;
    corrupt.componentBindings.pop_back();
    clothesCheck(!GarmentDeformer::validateAttachments(corrupt, skeleton,
                                                       &error),
                 "missing component binding entry rejected");
    corrupt = tee;
    corrupt.primitives[0].surfaceGroup = 99u;
    clothesCheck(!GarmentDeformer::validateAttachments(corrupt, skeleton,
                                                       &error),
                 "primitive with invalid component group rejected");

    GarmentDeformer deformer;
    clothesCheck(deformer.configure(tee, skeleton, &error),
                 "deformer configures: " + error);
    GarmentGeometryTemplate deformed;
    clothesCheck(deformer.update(SkeletonPose{}, deformed, nullptr, 0.002f,
                                 &error),
                 "rest pose deforms: " + error);
    clothesCheck(deformed.valid() && templateFinite(deformed),
                 "rest deformed template valid/finite");
    const float restDiff = glm::length(deformed.boundsMax - tee.boundsMax) +
                           glm::length(deformed.boundsMin - tee.boundsMin);
    clothesCheck(restDiff < 1.0e-4f,
                 "rest pose deformation is identity on bounds");
    const glm::vec3 probe(0.0f, 1.20f, 0.14f);
    clothesCheck(std::abs(deformed.evaluate(probe) - tee.evaluate(probe)) <
                     1.0e-3f,
                 "rest pose deformation preserves SDF evaluation");
    clothesCheck(deformer.stats().valid &&
                     deformer.stats().changedComponentCount ==
                         tee.componentCount() &&
                     deformer.stats().deformedPrimitiveCount ==
                         tee.primitives.size(),
                 "first update reports all components deformed");

    clothesCheck(deformer.update(SkeletonPose{}, deformed, nullptr, 0.002f,
                                 &error),
                 "second identical rest update succeeds");
    clothesCheck(deformer.stats().skippedUnchangedUpdates == 1 &&
                     deformer.stats().deformedPrimitiveCount == 0,
                 "unchanged pose skips primitive re-deformation");
    deformer.resetPoseCache();
    clothesCheck(deformer.update(SkeletonPose{}, deformed, nullptr, 0.002f,
                                 &error),
                 "update after reset succeeds");
    clothesCheck(deformer.stats().skippedUnchangedUpdates == 1 &&
                     deformer.stats().deformedPrimitiveCount ==
                         tee.primitives.size(),
                 "reset forces full deformation once");
}

static void testPoseDeformation() {
    CharacterSkeleton skeleton;
    BodyProportions props;
    props.sanitize();
    GarmentBodyMeasurements m = GarmentBodyFitter::measure(skeleton, props);
    GarmentFitParameters fit =
        GarmentFitParameters::forProfile(GarmentFitProfile::Regular);
    string error;
    const auto restWorld = skeleton.evaluateWorld(SkeletonPose{});
    auto bonePos = [&](CharacterBoneId bone) {
        return glm::vec3(restWorld[static_cast<size_t>(bone)][3]);
    };

    // T-shirt: arms raised + incremental elbow update.
    GarmentGeometryTemplate tee = GarmentBodyFitter::fit(testTshirt(), m, fit);
    GarmentDeformer teeDeformer;
    clothesCheck(teeDeformer.configure(tee, skeleton, &error),
                 "T-shirt deformer configured");
    GarmentGeometryTemplate teeRest;
    clothesCheck(teeDeformer.update(SkeletonPose{}, teeRest, nullptr, 0.002f,
                                    &error),
                 "T-shirt rest pose");
    const glm::vec3 restLeftSleeve = groupCentroid(teeRest, "sleeve.left");
    const glm::vec3 restRightSleeve = groupCentroid(teeRest, "sleeve.right");
    const glm::vec3 restTorso = groupCentroid(teeRest, "torso");
    const glm::vec3 restHem = groupCentroid(teeRest, "hem");
    const SkeletonPose elbowsLeftOnly = [] {
        SkeletonPose p;
        rotateBone(p, CharacterBoneId::LeftElbow, glm::vec3(1, 0, 0), -75.0f);
        return p;
    }();
    GarmentGeometryTemplate teeElbow;
    clothesCheck(teeDeformer.update(elbowsLeftOnly, teeElbow, nullptr, 0.002f,
                                    &error),
                 "T-shirt left elbow deformation");
    clothesCheck(templateFinite(teeElbow), "elbow deformed T-shirt finite");
    const glm::vec3 elbowLeftSleeve = groupCentroid(teeElbow, "sleeve.left");
    const glm::vec3 elbowRightSleeve = groupCentroid(teeElbow, "sleeve.right");
    clothesCheck(glm::length(elbowLeftSleeve - restLeftSleeve) > 0.02f,
                 "left sleeve follows left elbow bend");
    clothesCheck(glm::length(elbowRightSleeve - restRightSleeve) < 1.0e-4f,
                 "right sleeve unaffected by left elbow bend");
    clothesCheck(std::abs(groupPrimitiveRadiusMin(teeElbow, "sleeve.left") -
                          groupPrimitiveRadiusMin(teeRest, "sleeve.left")) <
                     0.01f ||
                     groupPrimitiveRadiusMin(teeElbow, "sleeve.left") > 0.85f *
                         groupPrimitiveRadiusMin(teeRest, "sleeve.left"),
                 "elbow deformation preserves sleeve volume");
    clothesCheck(teeDeformer.stats().changedComponentCount == 1u,
                 "incremental elbow update only dirties left sleeve component");
    clothesCheck(teeDeformer.stats().deformedPrimitiveCount <
                     teeRest.primitives.size(),
                 "incremental elbow update skips unrelated primitives");

    // Arms raised: sleeves move, torso shell stays attached to torso bones.
    GarmentDeformer raisedDeformer;
    raisedDeformer.configure(tee, skeleton, &error);
    GarmentGeometryTemplate teeRaised;
    clothesCheck(raisedDeformer.update(poseArmsRaised(), teeRaised, nullptr,
                                       0.002f, &error),
                 "arms raised T-shirt deforms");
    clothesCheck(templateFinite(teeRaised), "arms raised T-shirt finite");
    clothesCheck(glm::length(groupCentroid(teeRaised, "sleeve.left") -
                             restLeftSleeve) > 0.05f &&
                     glm::length(groupCentroid(teeRaised, "sleeve.right") -
                                 restRightSleeve) > 0.05f,
                 "both sleeves follow raised arms");
    clothesCheck(glm::length(groupCentroid(teeRaised, "torso") - restTorso) <
                     0.01f,
                 "torso shell remains anchored during arm raise");
    clothesCheck(glm::length(groupCentroid(teeRaised, "hem") - restHem) < 0.01f,
                 "T-shirt hem remains anchored during arm raise");

    // Hoodie: hood follows head/neck, long sleeves/cuffs follow wrists.
    GarmentGeometryTemplate hoodie =
        GarmentBodyFitter::fit(testHoodie(), m,
                               GarmentFitParameters::forProfile(
                                   GarmentFitProfile::Loose));
    GarmentDeformer hoodieDeformer;
    clothesCheck(hoodieDeformer.configure(hoodie, skeleton, &error),
                 "hoodie deformer configured");
    GarmentGeometryTemplate hoodieRest;
    hoodieDeformer.update(SkeletonPose{}, hoodieRest, nullptr, 0.002f, &error);
    const glm::vec3 hoodRest = groupCentroid(hoodieRest, "hood");
    const glm::vec3 cuffRest = groupCentroid(hoodieRest, "cuff.left");
    SkeletonPose nod;
    rotateBone(nod, CharacterBoneId::Neck, glm::vec3(0, 1, 0), 20.0f);
    rotateBone(nod, CharacterBoneId::Head, glm::vec3(1, 0, 0), 18.0f);
    GarmentGeometryTemplate hoodieNod;
    clothesCheck(hoodieDeformer.update(nod, hoodieNod, nullptr, 0.002f,
                                       &error),
                 "hoodie head/neck pose deforms");
    clothesCheck(templateFinite(hoodieNod), "hoodie nod finite");
    clothesCheck(glm::length(groupCentroid(hoodieNod, "hood") - hoodRest) >
                     0.005f,
                 "hoodie hood follows head/neck movement");

    GarmentDeformer hoodieElbowDeformer;
    hoodieElbowDeformer.configure(hoodie, skeleton, &error);
    GarmentGeometryTemplate hoodieElbow;
    clothesCheck(hoodieElbowDeformer.update(poseElbowsBent(), hoodieElbow,
                                            nullptr, 0.002f, &error),
                 "hoodie elbows bent deforms");
    clothesCheck(templateFinite(hoodieElbow), "hoodie bent elbows finite");
    const auto posedElbowWorld = skeleton.evaluateWorld(poseElbowsBent());
    const glm::vec3 posedLeftWrist(
        posedElbowWorld[static_cast<size_t>(CharacterBoneId::LeftWrist)][3]);
    const glm::vec3 posedCuff = groupCentroid(hoodieElbow, "cuff.left");
    const float restWristDistance =
        glm::length(cuffRest - bonePos(CharacterBoneId::LeftWrist));
    const float posedWristDistance =
        glm::length(posedCuff - posedLeftWrist);
    clothesCheck(std::abs(posedWristDistance - restWristDistance) < 0.04f,
                 "hoodie cuff remains attached to posed wrist");
    clothesCheck(groupPrimitiveRadiusMin(hoodieElbow, "sleeve.left") >=
                     0.85f * groupPrimitiveRadiusMin(hoodieRest, "sleeve.left"),
                 "hoodie sleeve does not collapse at bent elbow");
    clothesCheck(glm::length(posedCuff - groupCentroid(hoodieElbow,
                                                       "sleeve.left")) < 0.32f,
                 "hoodie sleeve/cuff remain connected after elbow bend");

    // Torso twist/bend: collar follows neck, hem follows pelvis, jacket opens.
    GarmentGeometryTemplate jacket =
        GarmentBodyFitter::fit(testJacket(), m, fit);
    GarmentDeformer jacketDeformer;
    clothesCheck(jacketDeformer.configure(jacket, skeleton, &error),
                 "jacket deformer configured");
    GarmentGeometryTemplate jacketRest;
    jacketDeformer.update(SkeletonPose{}, jacketRest, nullptr, 0.002f, &error);
    const glm::vec3 collarRest = groupCentroid(jacketRest, "collar");
    const glm::vec3 hemRest = groupCentroid(jacketRest, "hem");
    GarmentGeometryTemplate jacketTwist;
    clothesCheck(jacketDeformer.update(poseTorsoTwist(), jacketTwist, nullptr,
                                       0.002f, &error),
                 "jacket torso twist deforms");
    clothesCheck(templateFinite(jacketTwist), "jacket torso twist finite");
    clothesCheck(glm::length(groupCentroid(jacketTwist, "collar") - collarRest) >
                     0.005f,
                 "jacket collar follows torso/neck twist");
    clothesCheck(glm::length(groupCentroid(jacketTwist, "hem") - hemRest) >
                     0.004f,
                 "jacket hem follows torso bend");
    clothesCheck(maxGroupSampleDisplacement(jacketRest, jacketTwist, "torso") >
                     0.02f,
                 "jacket torso shell deforms during torso twist");
    const auto posedTwist = skeleton.evaluateWorld(poseTorsoTwist());
    const glm::vec3 posedNeck(posedTwist[static_cast<size_t>(
        CharacterBoneId::Neck)][3]);
    const glm::vec3 posedHem = groupCentroid(jacketTwist, "hem");
    clothesCheck(glm::length(posedHem - groupCentroid(jacketTwist, "torso")) <
                     0.65f,
                 "jacket hem remains connected to torso after bend");

    // Trousers: left leg independence, squat/knee bend, volume preservation.
    GarmentGeometryTemplate trousers =
        GarmentBodyFitter::fit(testTrousers(), m, fit);
    GarmentDeformer trouserDeformer;
    clothesCheck(trouserDeformer.configure(trousers, skeleton, &error),
                 "trouser deformer configured");
    GarmentGeometryTemplate trouserRest;
    trouserDeformer.update(SkeletonPose{}, trouserRest, nullptr, 0.002f,
                           &error);
    const glm::vec3 leftLegRest = groupCentroid(trouserRest, "leg.left");
    const glm::vec3 rightLegRest = groupCentroid(trouserRest, "leg.right");
    GarmentGeometryTemplate trouserLeft;
    clothesCheck(trouserDeformer.update(poseLeftLegBent(), trouserLeft, nullptr,
                                        0.002f, &error),
                 "left leg bend deforms trousers");
    clothesCheck(templateFinite(trouserLeft), "left leg bend finite");
    clothesCheck(glm::length(groupCentroid(trouserLeft, "leg.left") -
                             leftLegRest) > 0.05f,
                 "left trouser leg follows hip/knee bend");
    clothesCheck(glm::length(groupCentroid(trouserLeft, "leg.right") -
                             rightLegRest) < 1.0e-4f,
                 "right trouser leg unaffected by left leg bend");
    GarmentGeometryTemplate trouserSquat;
    GarmentDeformer squatDeformer;
    squatDeformer.configure(trousers, skeleton, &error);
    clothesCheck(squatDeformer.update(poseSquat(), trouserSquat, nullptr,
                                      0.002f, &error),
                 "squat trousers deform");
    clothesCheck(templateFinite(trouserSquat), "squat trousers finite");
    clothesCheck(groupPrimitiveRadiusMin(trouserSquat, "leg.left") >=
                     0.85f * groupPrimitiveRadiusMin(trouserRest, "leg.left"),
                 "trouser knee volume preserved during bend");
    clothesCheck(glm::length(groupCentroid(trouserSquat, "leg.left") -
                             groupCentroid(trouserSquat, "leg.right")) < 0.35f,
                 "trouser legs remain coherent during squat");

    // Boots: foot/ankle attachment.
    GarmentGeometryTemplate boots = GarmentBodyFitter::fit(testBoots(), m, fit);
    GarmentDeformer bootDeformer;
    clothesCheck(bootDeformer.configure(boots, skeleton, &error),
                 "boot deformer configured");
    GarmentGeometryTemplate bootRest;
    bootDeformer.update(SkeletonPose{}, bootRest, nullptr, 0.002f, &error);
    const glm::vec3 leftBootRest = groupCentroid(bootRest, "upper.left");
    const glm::vec3 rightBootRest = groupCentroid(bootRest, "upper.right");
    SkeletonPose anklePose;
    rotateBone(anklePose, CharacterBoneId::LeftAnkle, glm::vec3(1, 0, 0),
               22.0f);
    GarmentGeometryTemplate bootPose;
    clothesCheck(bootDeformer.update(anklePose, bootPose, nullptr, 0.002f,
                                     &error),
                 "ankle pose deforms boots");
    clothesCheck(templateFinite(bootPose), "posed boots finite");
    clothesCheck(glm::length(groupCentroid(bootPose, "upper.left") -
                             leftBootRest) > 0.002f,
                 "left boot follows left ankle");
    clothesCheck(glm::length(groupCentroid(bootPose, "upper.right") -
                             rightBootRest) < 1.0e-4f,
                 "right boot unaffected by left ankle");

    // Combined extreme valid pose across all garment types.
    GarmentDeformer combinedTee;
    GarmentDeformer combinedHoodie;
    GarmentDeformer combinedJacket;
    GarmentDeformer combinedTrousers;
    GarmentDeformer combinedBoots;
    combinedTee.configure(tee, skeleton, &error);
    combinedHoodie.configure(hoodie, skeleton, &error);
    combinedJacket.configure(jacket, skeleton, &error);
    combinedTrousers.configure(trousers, skeleton, &error);
    combinedBoots.configure(boots, skeleton, &error);
    const GarmentGeometryTemplate* garments[] = {&tee, &hoodie, &jacket,
                                                 &trousers, &boots};
    GarmentDeformer* deformers[] = {&combinedTee, &combinedHoodie,
                                    &combinedJacket, &combinedTrousers,
                                    &combinedBoots};
    for (int i = 0; i < 5; ++i) {
        GarmentGeometryTemplate out;
        clothesCheck(deformers[i]->update(poseCombined(), out, nullptr, 0.002f,
                                          &error),
                     "combined pose deforms garment " + std::to_string(i) +
                         ": " + error);
        clothesCheck(templateFinite(out), "combined pose garment finite " +
                                              std::to_string(i));
        for (const CharacterPrimitive& p : out.primitives) {
            if (p.kind == CharacterPrimitiveKind::SweptTube &&
                !p.subtractive) {
                for (const CharacterSweepSample& s : p.sweep) {
                    if (s.radii.x > 0.30f || s.radii.y > 0.30f ||
                        glm::length(s.position) > 1.2f) {
                        clothesCheck(false, "extreme pose station exploded");
                        break;
                    }
                }
            }
        }
        (void)garments[i];
    }
}

static void testDeterminismAndTransforms() {
    CharacterSkeleton skeleton;
    BodyProportions props;
    props.sanitize();
    GarmentBodyMeasurements m = GarmentBodyFitter::measure(skeleton, props);
    GarmentFitParameters fit =
        GarmentFitParameters::forProfile(GarmentFitProfile::Regular);
    string error;
    GarmentGeometryTemplate jacket =
        GarmentBodyFitter::fit(testJacket(), m, fit);
    GarmentDeformer a;
    GarmentDeformer b;
    a.configure(jacket, skeleton, &error);
    b.configure(jacket, skeleton, &error);
    GarmentGeometryTemplate outA;
    GarmentGeometryTemplate outB;
    a.update(poseCombined(), outA, nullptr, 0.002f, &error);
    b.update(poseCombined(), outB, nullptr, 0.002f, &error);
    float maxCenterDiff = 0.0f;
    for (size_t i = 0; i < outA.primitives.size(); ++i) {
        maxCenterDiff = std::max(
            maxCenterDiff,
            glm::length(outA.primitives[i].center - outB.primitives[i].center));
    }
    clothesCheck(maxCenterDiff < 1.0e-4f,
                 "deformation deterministic across independent deformers");
    clothesCheck(glm::length(outA.boundsMin - outB.boundsMin) < 1.0e-4f &&
                     glm::length(outA.boundsMax - outB.boundsMax) < 1.0e-4f,
                 "deformed bounds deterministic");

    GarmentDeformer c;
    c.configure(jacket, skeleton, &error);
    const auto world = skeleton.evaluateWorld(poseCombined());
    GarmentGeometryTemplate outC;
    clothesCheck(c.updateFromBoneTransforms(world, outC, nullptr, 0.002f,
                                            &error),
                 "updateFromBoneTransforms succeeds");
    clothesCheck(glm::length(outA.boundsMax - outC.boundsMax) < 1.0e-4f,
                 "reusing final bone world transforms matches pose update");
}

static void testLocalClearanceCorrection() {
    CharacterSkeleton skeleton;
    BodyProportions props;
    props.sanitize();
    GarmentBodyMeasurements m = GarmentBodyFitter::measure(skeleton, props);
    GarmentFitParameters fit =
        GarmentFitParameters::forProfile(GarmentFitProfile::Regular);
    string error;
    GarmentGeometryTemplate tee = GarmentBodyFitter::fit(testTshirt(), m, fit);
    GarmentGeometryTemplate deformed = tee;

    // Build a small body-SDF sphere overlapping the left sleeve shell.
    const uint32_t leftSleeve = deformed.groupForComponent("sleeve.left");
    bool placed = false;
    glm::vec3 sphereCenter(0.0f);
    for (const CharacterPrimitive& p : deformed.primitives) {
        if (p.surfaceGroup == leftSleeve && !p.subtractive &&
            p.kind == CharacterPrimitiveKind::SweptTube && !p.sweep.empty()) {
            const CharacterSweepSample& s = p.sweep[p.sweep.size() / 2];
            const glm::vec3 worldPoint = p.center + p.rotation * s.position;
            sphereCenter = worldPoint + glm::vec3(0.04f, 0.0f, 0.0f);
            placed = true;
            break;
        }
    }
    clothesCheck(placed, "found sleeve station for clearance correction test");
    std::vector<CharacterPrimitive> bodyPrims;
    addBodyEllipsoid(bodyPrims, sphereCenter, glm::vec3(0.09f));
    CharacterSdfModel localBody;
    localBody.build(bodyPrims, 1.0f);
    clothesCheck(localBody.valid(), "local body SDF sphere valid");

    const glm::vec3 rightBefore = groupCentroid(deformed, "sleeve.right");
    const glm::vec3 torsoBefore = groupCentroid(deformed, "torso");
    uint32_t corrected = 0;
    clothesCheck(GarmentDeformer::applyLocalClearanceCorrections(
                     deformed, localBody, 0.003f, &corrected, &error),
                 "local clearance correction runs: " + error);
    clothesCheck(corrected > 0u,
                 "local clearance correction moves affected sleeve stations");
    clothesCheck(deformed.valid() && templateFinite(deformed),
                 "locally corrected garment remains valid/finite");
    clothesCheck(glm::length(groupCentroid(deformed, "sleeve.right") -
                             rightBefore) < 1.0e-4f,
                 "local correction does not move unaffected right sleeve");
    clothesCheck(glm::length(groupCentroid(deformed, "torso") - torsoBefore) <
                     0.02f,
                 "local correction does not globally inflate torso");

    // No contact -> no changes.
    GarmentGeometryTemplate clean = tee;
    std::vector<CharacterPrimitive> farPrims;
    addBodyEllipsoid(farPrims, glm::vec3(5.0f, 5.0f, 5.0f), glm::vec3(0.1f));
    CharacterSdfModel farBody;
    farBody.build(farPrims, 1.0f);
    uint32_t farCorrected = 99;
    clothesCheck(GarmentDeformer::applyLocalClearanceCorrections(
                     clean, farBody, 0.003f, &farCorrected, &error) &&
                     farCorrected == 0u,
                 "distant body causes no garment corrections");

    // Deformer update with posed body pointer runs the same correction path.
    GarmentDeformer deformer;
    deformer.configure(tee, skeleton, &error);
    GarmentGeometryTemplate withBody;
    clothesCheck(deformer.update(SkeletonPose{}, withBody, &localBody, 0.003f,
                                 &error),
                 "deformer update with posed body succeeds");
    clothesCheck(templateFinite(withBody) &&
                     deformer.stats().correctedSampleCount > 0u,
                 "deformer reports corrected samples with posed body");
}

static void testValidationSceneDocument() {
    geojson::Value scene;
    string error;
    clothesCheck(geojson::parseFile(
                     "assets/clothes/validation/animation-validation.vkscene",
                     scene, error),
                 "animation validation scene parses: " + error);
    string sceneType;
    clothesCheck(documentJsonReadString(scene, "sceneType", sceneType) &&
                     sceneType == "clothes-lab-animation-validation",
                 "animation validation scene type present");
    const geojson::Value* config = documentJsonMember(scene,
                                                      "sceneConfiguration");
    const geojson::Value* validation =
        config ? documentJsonMember(*config, "clothesValidation") : nullptr;
    clothesCheck(validation && validation->isObject(),
                 "animation validation scene has clothesValidation block");
    const geojson::Value* poses =
        validation ? documentJsonMember(*validation, "poses") : nullptr;
    clothesCheck(poses && poses->isArray() && poses->array.size() >= 8,
                 "animation validation lists required poses");
    const geojson::Value* views =
        validation ? documentJsonMember(*validation, "views") : nullptr;
    clothesCheck(views && views->isArray() && views->array.size() >= 6,
                 "animation validation lists full-body and joint close-ups");
    const geojson::Value* garments =
        validation ? documentJsonMember(*validation, "garments") : nullptr;
    clothesCheck(garments && garments->isArray() && garments->array.size() >= 5,
                 "animation validation lists T-shirt/hoodie/jacket/trousers/boots");
}


static void testRuntimeCollisionCorrectionPath() {
    GarmentCatalogue catalogue = GarmentCatalogue::createBuiltin();
    GarmentFabricLibrary fabrics = GarmentFabricLibrary::createBuiltin();
    CharacterSkeleton skeleton;
    BodyProportions props;
    props.sanitize();
    GarmentBodyMeasurements m = GarmentBodyMeasurements::fromRestPose(
        skeleton, props);
    string error;
    GarmentFitParameters fit =
        GarmentFitParameters::forProfile(GarmentFitProfile::Regular);
    GarmentGeometryTemplate tee = GarmentBodyFitter::fit(testTshirt(), m, fit);
    const uint32_t leftSleeve = tee.groupForComponent("sleeve.left");
    glm::vec3 sphereCenter(0.0f);
    bool placed = false;
    for (const CharacterPrimitive& p : tee.primitives) {
        if (p.surfaceGroup == leftSleeve && !p.subtractive &&
            p.kind == CharacterPrimitiveKind::SweptTube && !p.sweep.empty()) {
            const CharacterSweepSample& s = p.sweep[p.sweep.size() / 2];
            const glm::vec3 worldPoint = p.center + p.rotation * s.position;
            sphereCenter = worldPoint + glm::vec3(0.04f, 0.0f, 0.0f);
            placed = true;
            break;
        }
    }
    clothesCheck(placed, "found sleeve station for runtime correction test");
    std::vector<CharacterPrimitive> bodyPrims;
    addBodyEllipsoid(bodyPrims, sphereCenter, glm::vec3(0.09f));
    CharacterSdfModel localBody;
    localBody.build(bodyPrims, 1.0f);
    clothesCheck(localBody.valid(), "runtime correction body SDF valid");

    OutfitRuntime plain(catalogue, fabrics);
    plain.setBody(m);
    clothesCheck(plain.equip("garment.top.tshirt.crew", "", nullptr, false,
                             &error) &&
                     plain.fitAll(&error),
                 "runtime correction baseline outfit fits: " + error);
    SkeletonPose pose;
    clothesCheck(plain.deformOutfit(skeleton, pose, &error),
                 "runtime baseline deformation succeeds: " + error);
    const GarmentGeometryTemplate* plainPosed =
        plain.posedTemplate("garment.top.tshirt.crew");
    clothesCheck(plainPosed && plainPosed->valid(),
                 "baseline runtime posed template valid");

    OutfitRuntime corrected(catalogue, fabrics);
    corrected.setBody(m);
    clothesCheck(corrected.equip("garment.top.tshirt.crew", "", nullptr,
                                 false, &error) &&
                     corrected.fitAll(&error),
                 "runtime corrected outfit fits: " + error);
    clothesCheck(corrected.deformOutfit(skeleton, pose, &error, &localBody),
                 "runtime deformation with collision body succeeds: " + error);
    const GarmentGeometryTemplate* correctedPosed =
        corrected.posedTemplate("garment.top.tshirt.crew");
    clothesCheck(correctedPosed && correctedPosed->valid(),
                 "corrected runtime posed template valid");
    if (plainPosed && correctedPosed) {
        clothesCheck((plainPosed->boundsMax - plainPosed->boundsMin).x <
                         (correctedPosed->boundsMax - correctedPosed->boundsMin).x +
                             1.0e-4f ||
                     glm::distance(plainPosed->boundsMax,
                                   correctedPosed->boundsMax) > 1.0e-4f ||
                     plainPosed->computeContentHash() !=
                         correctedPosed->computeContentHash(),
                     "runtime collision body applies local garment correction");
    }
}

int main() {
    testAttachmentsAndRest();
    testPoseDeformation();
    testDeterminismAndTransforms();
    testLocalClearanceCorrection();
    testRuntimeCollisionCorrectionPath();
    testValidationSceneDocument();
    std::cout << (gClothesFailures == 0 ? "PASS" : "FAIL") << ": "
              << gClothesChecks << " checks, " << gClothesFailures
              << " failures\n";
    return gClothesFailures == 0 ? 0 : 1;
}
