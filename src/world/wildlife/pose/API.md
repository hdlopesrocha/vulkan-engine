# `src/world/wildlife/pose/` API

All types live in the global namespace. Bounds live in
`WildlifePoseLimits.hpp`: `kWildlifePoseMaxJoints=80`,
`kWildlifePoseMaxActiveModes=2`, `kWildlifePoseMaxEarSides=2`,
`kWildlifePoseMaxWingSides=2`.

## Transform and joint types

```cpp
struct WildlifeTransform {
    glm::quat rotation{1,0,0,0};
    glm::vec3 translation{0};
    glm::vec3 applyPoint(const glm::vec3&) const;
    glm::vec3 applyVector(const glm::vec3&) const;
    bool isIdentity(float eps = 1e-6f) const;
};
WildlifeTransform wildlifeTransformIdentity();
WildlifeTransform wildlifeTransformCompose(const WildlifeTransform& parent,
                                           const WildlifeTransform& local);
WildlifeTransform wildlifeTransformInverse(const WildlifeTransform&);
WildlifeTransform wildlifeTransformAroundPivot(const glm::vec3& pivot,
                                               const glm::quat& rotation);
WildlifeTransform wildlifeTransformFromPivotOffset(const glm::vec3& pivot,
                                                   const glm::quat& rotation,
                                                   const glm::vec3& offset);
```

```cpp
enum class WildlifeJointRole : uint8_t {
    Root, Torso, Neck, Head, Muzzle, Jaw, Beak, Eye, Ear, Antenna, Tusk,
    Antler, Horn, Limb, Foot, Tail, Wing, WingFeather, Spine, InsectHead,
    InsectThorax, InsectAbdomen, Count };
const char* wildlifeJointRoleName(WildlifeJointRole);
inline constexpr uint8_t kWildlifePoseNoParent = 255;

struct WildlifeJoint {
    WildlifeJointRole role; uint8_t limbPair; WildlifeLimbPairId limbId;
    uint8_t segment; int8_t side; uint8_t parent; bool active;
    glm::vec3 restPivot; glm::quat localRotation; glm::vec3 localTranslation;
    glm::quat worldRotation; glm::vec3 worldTranslation;
    glm::vec3 limitMinDeg, limitMaxDeg;
    glm::vec3 applyPoint(const glm::vec3&) const;
    glm::vec3 applyVector(const glm::vec3&) const;
};
```

## Pose data types

```cpp
struct WildlifeFootPose {
    bool valid, stance, swing, contact, contactSolved;
    float stanceFraction, swingProgress, liftMeters, strideMeters;
    glm::vec3 position, supportPoint;
    glm::quat rotation;
    // Task 05 terrain/contact diagnostics:
    glm::vec3 desiredPoint, desiredWorldPoint, groundNormal;
    uint8_t groundStatus; // WildlifeGroundStatus value
    bool terrainSampleValid, terrainDirectSample, terrainContact, unreachable;
};
struct WildlifeLimbPose {
    std::array<glm::vec3, kWildlifeMaxLimbNodes> nodes{};
    uint8_t nodeCount; bool valid; bool contactSolved;
    uint8_t limbPairIndex; int8_t side;
};
struct WildlifeWingPose {
    bool valid; uint8_t wingPairIndex; int8_t side;
    float extension, flapDeg;
    glm::vec3 root, mid, tip; glm::quat rotation;
};
struct WildlifeTailPose {
    bool valid;
    std::array<glm::vec3, kWildlifeMaxChainNodes> nodes{};
    std::array<glm::quat, kWildlifeMaxChainNodes> segmentRotations{};
    uint8_t nodeCount; bool hasTip; WildlifeTransform tipTransform;
};
```

## Motion extraction and gait selection

```cpp
struct WildlifePoseInput {
    uint64_t animalId; uint32_t speciesIndex;
    uint8_t behavior, activity, developmentalStage, lod;
    uint64_t deterministicSeed;
    float scale, bodyLengthMeters, bodyHeightMeters;
    glm::vec2 position; float elevationMeters;
    glm::vec2 heading; glm::vec3 groundNormal;
    float speedMps, altitudeMeters, locomotionPhase;
    float walkSpeedMps, runSpeedMps, maxSpeedMps;
    float speedNorm, gaitStrength, flightWeight;
    bool moving, resting, grazing, alert, escaping, flying, canFly, hasWings,
         hasTail, hasEars;
    bool legacyResting, legacyGrazing, legacyAlert, legacyFlying;
    float legacyLocomotionPhase, legacyGaitAmplitude;
    static WildlifePoseInput extract(const WildlifeRenderAnimal&,
                                     const WildlifeSpeciesProfile&,
                                     const WildlifeSpeciesAnatomy&, int lod);
};
```

```cpp
struct WildlifeGaitSelection {
    std::array<WildlifeGaitFamily, kWildlifePoseMaxActiveModes> families{};
    std::array<uint8_t, kWildlifePoseMaxActiveModes> modeIndices{{255,255}};
    std::array<float, kWildlifePoseMaxActiveModes> weights{{0,0}};
    uint8_t activeModeCount; float idleWeight;
    bool flightActive; uint8_t flightModeIndex; float flightWeight;
    float phaseRad, cycleFraction, speedNorm, gaitStrength; bool moving;
};

class WildlifeGaitController {
public:
    static constexpr float kPi = 3.14159265358979323846f;
    static constexpr float kTwoPi = 6.28318530717958647692f;
    static WildlifeGaitSelection select(const WildlifePoseInput&,
                                        const WildlifeSpeciesAnatomy&);
    static float smoothstep(float edge0, float edge1, float x);
    static float wrapPhaseFraction(float phaseRad);
};
```

## `WildlifeArticulatedPose.hpp/.cpp`

```cpp
struct WildlifeArticulatedPose {
    bool active; uint8_t lod; bool contactSolved;
    WildlifeGaitFamily gaitFamily, blendFamily;
    float gaitBlend, gaitWeight, idleWeight, phaseRad, cycleFraction,
          speedNorm, flightWeight, wingPhaseRad, wingFrequencyScale,
          gaitStrength, postureGrazing, postureAlert, bodyBobMeters,
          bodyPitchDeg, bodyRollDeg;
    uint8_t stanceFootCount, swingFootCount;
    // Task 05 support summary:
    bool terrainContactActive;
    uint8_t supportContactCount;
    bool supportPartial, supportValid;
    float supportElevationMeters, supportPitchDeg, supportRollDeg;
    bool legacyResting, legacyGrazing, legacyAlert, legacyFlying;
    float legacyLocomotionPhase, legacyGaitAmplitude;
    WildlifeTransform rootTransform;
    std::array<WildlifeTransform, kWildlifeMaxTorsoParts> torsoTransforms{};
    std::array<glm::vec3, kWildlifeMaxChainNodes> neckPoints{};
    uint8_t neckPointCount;
    WildlifeTransform headTransform;
    std::array<WildlifeTransform, 2> earLocalTransforms{};
    std::array<WildlifeTransform, 2> antennaLocalTransforms{};
    WildlifeTransform insectHeadTransform, insectThoraxTransform,
                     insectAbdomenTransform, spineTransform;
    WildlifeTailPose tail;
    std::array<WildlifeLimbPose, kWildlifeMaxLimbPairs*2> limbs{};
    std::array<WildlifeFootPose, kWildlifeMaxLimbPairs*2> feet{};
    std::array<WildlifeWingPose, kWildlifeMaxWingPairs*2> wings{};
    std::array<WildlifeJoint, kWildlifePoseMaxJoints> joints{};
    uint8_t jointCount;
    uint64_t cacheHash() const;
    const WildlifeJoint* findJoint(WildlifeJointRole, uint8_t limbPair=255,
                                   uint8_t segment=255, int side=0) const;
};
```

`cacheHash()` hashes explicit effective pose fields only (no raw padding):
root/torso/neck/head/ear/antenna/insect/spine transforms, tail/limb/foot/wing
state, joint local/world transforms, diagnostics and inactive legacy fallback
flags/amplitude/phase (phase only when `legacyGaitAmplitude>1e-6`). `active=false`
is the exact Task 03 rest/static builder fallback.

## `WildlifePoseSolver.hpp/.cpp`

```cpp
class WildlifePoseSolver {
public:
    static WildlifeArticulatedPose solve(
        const WildlifePoseInput&, const WildlifeGaitSelection&,
        const WildlifeSpeciesAnatomy&, int lod,
        const WildlifeGroundProvider* groundProvider = nullptr,
        WildlifePoseSolveStats* stats = nullptr);
};
```

`WildlifePoseSolveStats.hpp` (one public struct) carries bounded constant-time
diagnostics per solve: `groundQueries`, `groundQuerySuccess/Failures`,
`duplicateQueriesSaved`, `terrainContacts`, `planarContacts`,
`midTangentContacts`, `invalidTargets`, `unreachableTargets`,
`solverIterations`, `jointLimitClamps`, `jointLimitViolations`,
`maxSegmentLengthError`.

Deterministic, bounded, allocation-free pose evaluation: computes root/torso
transforms, head/neck stabilisation and grazing/alert posture, ear/antenna
secondary, tail wave, terrain-aware or planar stance/swing limbs, bounded
multi-segment limb solve (analytic 2-bone for 3-node vertebrate chains;
bounded FABRIK + joint-limit/bend-plane projection for 4/5-node chains and
insect legs; full chain solve applies on both terrain and provider-free
planar fallback targets), support adaptation
(pitch/roll/elevation/shoulder-hip through torso, neck/head stabilisation),
wings (folded/extended/flap/4-wing bee), insect body secondary, joint
hierarchy population, LOD simplification and blended-pose length
re-projection. Null provider keeps the exact Task 04 planar support-plane
path. Returns an inactive rest pose when only zero-speed idle/rest/sleep
applies (no provider queries, no geometry change).
