#pragma once

#include <array>
#include <cstdint>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/world/wildlife/anatomy/WildlifeAnatomyLimits.hpp"
#include "src/world/wildlife/anatomy/WildlifeGaitFamily.hpp"
#include "src/world/wildlife/pose/WildlifeFootPose.hpp"
#include "src/world/wildlife/pose/WildlifeJoint.hpp"
#include "src/world/wildlife/pose/WildlifeLimbPose.hpp"
#include "src/world/wildlife/pose/WildlifePoseLimits.hpp"
#include "src/world/wildlife/pose/WildlifeTailPose.hpp"
#include "src/world/wildlife/pose/WildlifeTransform.hpp"
#include "src/world/wildlife/pose/WildlifeWingPose.hpp"

// Complete bounded CPU articulated pose for one animal and LOD. This is a
// temporary value passed from the pose layer to the SDF builder; it is never
// cached as hidden renderer state, never uploaded to the GPU and never mutates
// the species anatomy catalogue. When `active` is false, the builder executes
// the exact Task 03 legacy rest/static path for byte-identical idle/rest
// geometry.
struct WildlifeArticulatedPose {
    bool active = false;
    std::uint8_t lod = 0u;
    bool contactSolved = false;

    // Diagnostics/selection metadata (also part of the effective-cache hash
    // when they influence the geometry).
    WildlifeGaitFamily gaitFamily = WildlifeGaitFamily::Idle;
    WildlifeGaitFamily blendFamily = WildlifeGaitFamily::Idle;
    float gaitBlend = 0.0f;
    float gaitWeight = 1.0f;
    float idleWeight = 1.0f;
    float phaseRad = 0.0f;
    float cycleFraction = 0.0f;
    float speedNorm = 0.0f;
    float flightWeight = 0.0f;
    float wingPhaseRad = 0.0f;
    float wingFrequencyScale = 1.0f;
    float gaitStrength = 0.0f;
    float postureGrazing = 0.0f;
    float postureAlert = 0.0f;
    float bodyBobMeters = 0.0f;
    float bodyPitchDeg = 0.0f;
    float bodyRollDeg = 0.0f;
    std::uint8_t stanceFootCount = 0u;
    std::uint8_t swingFootCount = 0u;

    // Task 05 support/contact summary (explicit planar vs terrain diagnostics).
    bool terrainContactActive = false;
    std::uint8_t supportContactCount = 0u;
    bool supportPartial = false;
    bool supportValid = false;
    float supportElevationMeters = 0.0f;
    float supportPitchDeg = 0.0f;
    float supportRollDeg = 0.0f;

    // Legacy Task 03 builder inputs preserved for the inactive rest fallback.
    bool legacyResting = false;
    bool legacyGrazing = false;
    bool legacyAlert = false;
    bool legacyFlying = false;
    float legacyLocomotionPhase = 0.0f;
    float legacyGaitAmplitude = 0.0f;

    // Posed semantic group transforms local metres.
    WildlifeTransform rootTransform{};
    std::array<WildlifeTransform, kWildlifeMaxTorsoParts> torsoTransforms{};
    std::array<glm::vec3, kWildlifeMaxChainNodes> neckPoints{};
    std::uint8_t neckPointCount = 0u;
    WildlifeTransform headTransform{};
    std::array<WildlifeTransform, 2> earLocalTransforms{};
    std::array<WildlifeTransform, 2> antennaLocalTransforms{};
    WildlifeTransform insectHeadTransform{};
    WildlifeTransform insectThoraxTransform{};
    WildlifeTransform insectAbdomenTransform{};
    WildlifeTransform spineTransform{};

    WildlifeTailPose tail{};
    std::array<WildlifeLimbPose, kWildlifeMaxLimbPairs * 2> limbs{};
    std::array<WildlifeFootPose, kWildlifeMaxLimbPairs * 2> feet{};
    std::array<WildlifeWingPose, kWildlifeMaxWingPairs * 2> wings{};

    std::array<WildlifeJoint, kWildlifePoseMaxJoints> joints{};
    std::uint8_t jointCount = 0u;

    // Explicit-field effective pose hash for the renderer pose cache (no raw
    // padding hashing). Includes the effective body/joint/limb/foot/wing/tail/
    // head/spine transforms and foot support state; raw phase is included only
    // when gait/flight articulation is active so stationary rest reuse is not
    // invalidated by an irrelevant phase value.
    std::uint64_t cacheHash() const;

    // Find a joint by stable semantic identity; returns null when absent.
    const WildlifeJoint* findJoint(WildlifeJointRole role,
                                   std::uint8_t limbPair = 255u,
                                   std::uint8_t segment = 255u,
                                   int side = 0) const;
};
