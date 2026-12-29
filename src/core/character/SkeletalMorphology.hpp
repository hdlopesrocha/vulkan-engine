#pragma once

#include <cstdint>

#include <glm/glm.hpp>

#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/CharacterRegion.hpp"
#include "src/core/character/SkeletalProfilePreset.hpp"

// Centralized skeletal/craniofacial anthropometric profile. Every field is a
// bounded morphological modifier with neutral 1.0/angle defaults reproducing
// the baseline 1.75 m custom skeleton. Male/Female presets load
// population-based adult reference values; the same profile drives the
// skeleton rest pose, bone geometry, landmarks, muscle attachments, soft
// tissue warp, brain envelope and measurements.
struct SkeletalMorphology {
    SkeletalProfilePreset preset = SkeletalProfilePreset::Custom;

    // Bone robusticity and shoulder/thoracic girdle.
    float robusticity = 1.0f;               // 0.80 .. 1.20
    float shoulderBreadthScale = 1.0f;      // 0.85 .. 1.15
    float clavicleLengthScale = 1.0f;       // 0.85 .. 1.15
    float thoracicWidthScale = 1.0f;        // 0.85 .. 1.15
    float thoracicDepthScale = 1.0f;        // 0.85 .. 1.15
    float ribcageLengthScale = 1.0f;        // 0.88 .. 1.12

    // Independent long-bone length variation (segments scale relative to
    // stature; total stature is preserved by vertical normalisation).
    float humerusLengthScale = 1.0f;        // 0.88 .. 1.12
    float forearmLengthScale = 1.0f;        // 0.88 .. 1.12
    float handLengthScale = 1.0f;           // 0.88 .. 1.12
    float femurLengthScale = 1.0f;          // 0.88 .. 1.12
    float tibiaLengthScale = 1.0f;          // 0.88 .. 1.12
    float footLengthScale = 1.0f;           // 0.88 .. 1.12

    // Pelvic morphology.
    float pelvicWidthScale = 1.0f;          // 0.85 .. 1.15
    float pelvicDepthScale = 1.0f;          // 0.85 .. 1.15
    float pelvicInletApScale = 1.0f;        // 0.80 .. 1.20
    float pelvicInletTransverseScale = 1.0f;// 0.80 .. 1.20
    float subpubicAngleDeg = 80.0f;         // 55 .. 110
    float iliacFlareDeg = 16.0f;            // 4 .. 28
    float sacrumWidthScale = 1.0f;          // 0.80 .. 1.20
    float sacrumLengthScale = 1.0f;         // 0.80 .. 1.20
    float sacrumTiltDeg = 36.0f;            // 20 .. 55
    float ischialTuberositySpacingScale = 1.0f; // 0.80 .. 1.20
    float acetabularSpacingScale = 1.0f;    // 0.85 .. 1.15
    float acetabularAnteversionDeg = 20.0f; // 5 .. 35
    float femoralNeckAngleDeg = 125.0f;     // 110 .. 140
    float femoralHeadScale = 1.0f;          // 0.85 .. 1.15

    // Craniofacial morphology.
    float cranialLengthScale = 1.0f;        // 0.88 .. 1.12
    float cranialWidthScale = 1.0f;         // 0.88 .. 1.12
    float cranialHeightScale = 1.0f;        // 0.88 .. 1.12
    float facialWidthScale = 1.0f;          // 0.88 .. 1.12
    float facialHeightScale = 1.0f;         // 0.88 .. 1.12
    float foreheadSlopeDeg = 14.0f;         // 4 .. 26
    float browRidgeScale = 1.0f;            // 0.65 .. 1.35
    float chinProjectionScale = 1.0f;       // 0.75 .. 1.25

    // Brain envelope (population reference ranges).
    float brainLengthScale = 1.0f;          // 0.85 .. 1.15
    float brainWidthScale = 1.0f;           // 0.85 .. 1.15
    float brainHeightScale = 1.0f;          // 0.85 .. 1.15
    float brainVolumeScale = 1.13f;         // 0.85 .. 1.15

    // Individual variation and age-related change.
    float asymmetry = 0.0f;                 // -1 .. 1
    float ageYears = 30.0f;                 // 18 .. 85
    uint32_t variationSeed = 1u;

    void applyPreset(SkeletalProfilePreset value);
    void sanitize();
    bool valid() const;

    float referenceStatureMeters() const {
        return skeletalProfileReferenceStatureMeters(preset);
    }
    float effectiveStatureFactor(float statureMeters) const {
        return statureMeters / 1.75f;
    }
    bool isNeutral(float statureMeters) const;
    bool sameAs(const SkeletalMorphology& other) const;

    // Deterministic anatomical rest-space warp. `neutral` is a calibrated
    // 1.75 m rest point; the result is the morphed rest point for
    // `statureMeters`. bone selects the girdle-specific horizontal scale
    // (clavicle/scapula follow shoulder breadth; ribs/vertebrae follow
    // thoracic dimensions).
    glm::vec3 warpPoint(const glm::vec3& neutral, CharacterRegion region,
                        CharacterBoneId bone, float statureMeters) const;
    glm::vec3 warpPointForBone(CharacterBoneId bone, const glm::vec3& neutral,
                               float statureMeters) const;
    glm::vec3 warpScaleAt(const glm::vec3& neutral, CharacterRegion region,
                          CharacterBoneId bone, float statureMeters) const;

    // Measured anthropometric dimensions (metres) at a given stature.
    glm::vec3 externalHeadDimensionsM(float statureMeters) const;  // x width, y height, z length
    glm::vec3 neurocraniumDimensionsM(float statureMeters) const;  // x width, y height, z length
    glm::vec3 cranialCavityDimensionsM(float statureMeters) const; // x width, y height, z length
    glm::vec3 brainDimensionsM(float statureMeters) const;         // x width, y height, z length
    float brainVolumeLitres(float statureMeters) const;
    float shoulderJointWidthM(float statureMeters) const;
    float thoracicWidthM(float statureMeters) const;
    float thoracicDepthM(float statureMeters) const;
    float ribcageLengthM(float statureMeters) const;
    float pelvicInletApM(float statureMeters) const;
    float pelvicInletTransverseM(float statureMeters) const;
    float pelvicOutletApM(float statureMeters) const;
    float pelvicOutletTransverseM(float statureMeters) const;
    float sacrumWidthM(float statureMeters) const;
    float sacrumLengthM(float statureMeters) const;
    float ischialTuberositySpacingM(float statureMeters) const;
    float acetabularSpacingM(float statureMeters) const;
    float femoralHeadDiameterM(float statureMeters) const;
    float humerusLengthM(float statureMeters) const;
    float forearmLengthM(float statureMeters) const;
    float femurLengthM(float statureMeters) const;
    float tibiaLengthM(float statureMeters) const;
    float handLengthM(float statureMeters) const;
    float footLengthM(float statureMeters) const;
};
