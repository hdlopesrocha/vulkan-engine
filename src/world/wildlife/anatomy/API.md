# `src/world/wildlife/anatomy/` API

All types are in the global namespace. Constants live in
`WildlifeAnatomyLimits.hpp`:
`kWildlifeLodNearBit=1`, `kWildlifeLodMidBit=2`, `kWildlifeLodFarBit=4`,
`kWildlifeLodAll=7`, `kWildlifeMaxTorsoParts=8`, `kWildlifeMaxHeadParts=6`,
`kWildlifeMaxChainNodes=8`, `kWildlifeMaxLimbPairs=4`,
`kWildlifeMaxLimbNodes=5`, `kWildlifeMaxWingPairs=2`,
`kWildlifeMaxWingFeathers=8`, `kWildlifeMaxAntlerTines=5`,
`kWildlifeMaxTailFeathers=9`, `kWildlifeMaxTailBushyLobes=3`,
`kWildlifeMaxSpinesNear=64`, `kWildlifeMaxSpinesMid=24`,
`kWildlifeMaxSpinesFar=8`, `kWildlifeMaxAntennaSegments=3`,
`kWildlifeMaxTuskNodes=3`, `kWildlifeMaxInsectStripes=8`,
`kWildlifeMaxFootToes=5`.

## Enums

```cpp
enum class WildlifeBeakKind : uint8_t { Tapered=0, FlatBill=1, Hooked=2 };
enum class WildlifeFootKind : uint8_t { None=0, Paw=1, Hoof=2, Clawed=3, Webbed=4, Talon=5 };
enum class WildlifeLimbPairId : uint8_t { Fore=0, Mid=1, Hind=2, Fourth=3 };
enum class WildlifeWingKind : uint8_t { BirdFeathered=0, InsectMembrane=1 };
```

## Descriptor structs

```cpp
struct WildlifeEllipsoidPart {
    glm::vec3 center{0}, radii{0.05f}, eulerDeg{0};
    WildlifePaletteSlot palette = WildlifePaletteSlot::Body;
    uint8_t lodMask = 7;
};

struct WildlifeTaperedNode {
    glm::vec3 position{0}; float radius = 0.02f;
    WildlifeTaperedNode() = default;
    WildlifeTaperedNode(float x, float y, float z, float r);
};

struct WildlifeTaperedChain {
    std::array<WildlifeTaperedNode, kWildlifeMaxChainNodes> nodes{};
    uint8_t nodeCount = 0; WildlifePaletteSlot palette = Body;
    uint8_t lodMask = 7; bool jointSpheres = false;
};

struct WildlifeMuzzleSpec {
    bool enabled = false;
    glm::vec3 baseCenter{0}, tipCenter{0}, tipRadii{0.03f,0.02f,0.025f};
    float baseRadius = 0.05f, tipRadius = 0.025f;
    bool hasTipRadii = false; WildlifePaletteSlot palette = Secondary;
    bool hasJaw = false; glm::vec3 jawCenter{0}, jawRadii{0.03f,0.02f,0.025f};
    WildlifePaletteSlot jawPalette = Secondary;
    bool hasNose = false; glm::vec3 noseCenter{0}, noseRadii{0.012f};
    WildlifePaletteSlot nosePalette = Accent; uint8_t lodMask = 7;
};

struct WildlifeBeakSpec {
    bool enabled = false; WildlifeBeakKind kind = Tapered;
    glm::vec3 baseCenter{0}, direction{1,0,0};
    float length = 0.08f, width = 0.035f, height = 0.03f,
          hookDrop = 0.025f, lowerLengthScale = 0.85f;
    WildlifePaletteSlot upperPalette = Accent, lowerPalette = Secondary,
                        tipPalette = Accent;
    uint8_t lodMask = 7;
};

struct WildlifeJawSpec {
    bool enabled = false; glm::vec3 center{0}, radii{0.04f,0.02f,0.04f},
                  eulerDeg{0};
    WildlifePaletteSlot palette = Secondary; uint8_t lodMask = 7;
};

struct WildlifeEyeSpec {
    bool enabled = false; glm::vec3 center{0}, radii{0.012f};
    WildlifePaletteSlot palette = Accent;
    bool compound = false; uint8_t lodMask = 7;
};

struct WildlifeEarSpec {
    bool enabled = false; glm::vec3 baseCenter{0};
    float length = 0.10f, width = 0.05f, thickness = 0.025f,
          outwardDeg = 25, sweepDeg = 0, pointed = 0;
    bool hasInner = false;
    WildlifePaletteSlot palette = Accent, innerPalette = Secondary;
    uint8_t lodMask = 7;
};

struct WildlifeAntennaSpec {
    bool enabled = false; glm::vec3 baseCenter{0};
    uint8_t segments = 2;
    float length = 0.16f, baseRadius = 0.012f, tipRadius = 0.005f,
          outwardDeg = 25, forwardDeg = 35, upwardDeg = 35, bendDeg = 35;
    WildlifePaletteSlot palette = Accent; uint8_t lodMask = 7;
};

struct WildlifeTuskSpec {
    bool enabled = false; WildlifeTaperedChain chain; uint8_t lodMask = 7;
};

struct WildlifeAntlerTine {
    float attachFraction = 0.5f; glm::vec3 tip{0}; float baseRadius = 0.012f;
};

struct WildlifeAntlerSpec {
    bool enabled = false; WildlifeTaperedChain beam;
    std::array<WildlifeAntlerTine, kWildlifeMaxAntlerTines> tines{};
    uint8_t tineCount = 0, midTines = 1, farTines = 1;
    WildlifePaletteSlot palette = Accent; uint8_t lodMask = 7;
};

struct WildlifeHornSpec {
    bool enabled = false; WildlifeTaperedChain chain; uint8_t lodMask = 7;
};

struct WildlifeFootSpec {
    WildlifeFootKind kind = Paw;
    float length = 0.05f, width = 0.04f, height = 0.025f,
          clawLength = 0.012f, webSpan = 0.03f, yawDeg = 0;
    uint8_t toeCount = 3;
    WildlifePaletteSlot palette = Body, clawPalette = Accent;
    uint8_t lodMask = 7;
};

struct WildlifeLimbPairSpec {
    WildlifeLimbPairId id = Fore;
    std::array<WildlifeTaperedNode, kWildlifeMaxLimbNodes> nodes{};
    uint8_t nodeCount = 0; WildlifePaletteSlot palette = Body;
    uint8_t lodMask = 7;
    bool jointSpheres = true, tuckWhenFlying = false;
    float gaitPhaseOffsetRad = 0, gaitSwingFactor = 1;
    WildlifeFootSpec foot;
};

struct WildlifeWingSpec {
    bool enabled = true; WildlifeWingKind kind = BirdFeathered;
    glm::vec3 root{0}, foldedMid{0}, foldedTip{0}, extendedMid{0},
              extendedTip{0};
    float rootRadius = 0.045f, midRadius = 0.03f, tipRadius = 0.015f,
          foldedFeatherLength = 0.20f, extendedFeatherLength = 0.34f,
          featherWidth = 0.06f, featherThickness = 0.012f,
          featherSpreadDeg = 35;
    uint8_t featherCountNear = 4, featherCountMid = 2, featherCountFar = 1;
    WildlifePaletteSlot palette = Secondary, featherPalette = Secondary,
                        tipPalette = Accent;
    uint8_t lodMask = 7;
};

struct WildlifeTailSpec {
    bool enabled = true; WildlifeTaperedChain chain;
    uint8_t bushyLobes = 0; float bushyWidthScale = 1;
    bool hasTip = false; glm::vec3 tipCenter{0}, tipRadii{0.02f};
    WildlifePaletteSlot tipPalette = Accent;
    uint8_t featherCountNear = 0, featherCountMid = 0, featherCountFar = 0;
    float featherLength = 0.25f, featherWidth = 0.06f,
          featherThickness = 0.012f, featherSpreadDeg = 40,
          featherLiftDeg = 8;
    WildlifePaletteSlot featherPalette = Secondary,
                        featherTipPalette = Accent;
    uint8_t lodMask = 7;
};

struct WildlifeSpineSpec {
    bool enabled = false; glm::vec3 regionCenter{0},
                  regionRadii{0.15f,0.12f,0.12f};
    float maxForward = 0.12f, length = 0.12f, baseRadius = 0.014f,
          tipRadius = 0.004f, sweepBack = 0.35f;
    uint8_t countNear = 0, countMid = 0, countFar = 0;
    WildlifePaletteSlot palette = Accent; uint8_t lodMask = 7;
};

struct WildlifeInsectBodySpec {
    bool enabled = false;
    glm::vec3 headCenter{0.2f,0.55f,0}, headRadii{0.07f,0.06f,0.06f};
    WildlifePaletteSlot headPalette = Secondary;
    glm::vec3 thoraxCenter{0.06f,0.55f,0}, thoraxRadii{0.11f,0.10f,0.10f};
    WildlifePaletteSlot thoraxPalette = Body;
    glm::vec3 abdomenCenter{-0.12f,0.52f,0},
              abdomenRadii{0.17f,0.11f,0.11f};
    WildlifePaletteSlot abdomenPalette = Body, stripePalette = Secondary;
    uint8_t stripeCountNear = 0, stripeCountMid = 0, stripeCountFar = 0;
    float stripeWidthScale = 0.16f, stripeRadiusScale = 1.04f;
    uint8_t lodMask = 7;
};
```

## Task 04 gait profile headers

```cpp
enum class WildlifeGaitFamily : uint8_t {
    Idle = 0, QuadrupedWalk, QuadrupedTrot, QuadrupedGallop, HareBound,
    FrogHop, BirdWalk, DuckWaddle, RaptorWalk, ReptileUndulation,
    InsectTripod, Flight, Count };
const char* wildlifeGaitFamilyName(WildlifeGaitFamily);

inline constexpr uint8_t kWildlifeMaxGaitModes = 4;

struct WildlifeGaitMode { /* bounded explicit mode fields listed in
    WildlifeGaitMode.hpp: cycleSeconds, speedStartNorm/EndNorm,
    limbPhaseRad[4], stanceFraction[4], strideScale[4], liftScale[4],
    sidePhaseRad, footLiftNorm, footSwingPitchDeg, bodyBobNorm/Frequency/
    PhaseRad, bodyPitchAmp/Base/PhaseDeg, bodyRollAmp/PhaseDeg,
    bodySwayLateralNorm, bodyCrouchNorm/PulseNorm, shoulderDipDeg,
    undulationAmpNorm/YawDeg/PhaseLagRad, neckPitchAmp/Base/PhaseDeg,
    headStabilisation, headPitchAmp/PhaseDeg, headYawAmpDeg, tailAmpDeg,
    tailLateralFraction/DelayRad/Damping, earSecondaryDeg,
    antennaSecondaryDeg, abdomenSecondaryDeg, wingFlapAmpDeg,
    wingFrequencyScale, wingLagDeg, wingPairPhaseRad[2],
    wingPairAmplitudeScale[2], wingBaseElevationDeg, legTuckDeg */ };

struct WildlifeGaitProfile {
    std::array<WildlifeGaitMode, kWildlifeMaxGaitModes> modes{};
    uint8_t modeCount = 0;
    float transitionWidthNorm = 0.12f;
    float bodyPitchLimitDeg, bodyRollLimitDeg, hipSwingLimitDeg = ...;
    float kneeMinInteriorDeg, kneeMaxInteriorDeg, ankleLimitDeg = ...;
    float neckLimitDeg, headPitchLimitDeg, headYawLimitDeg,
          headRollLimitDeg, tailBendLimitDeg, wingFlapLimitDeg,
          antennaLimitDeg = ...;
    void sanitize();
    uint64_t contentHash() const;
};
```

`WildlifeGaitProfile::sanitize()` clamps all mode/limit fields finitely,
fills one generic walk mode when empty and is idempotent; `contentHash()`
hashes every active mode field and limit explicitly (no padding).

## `WildlifeSpeciesAnatomy.hpp/.cpp`

```cpp
struct WildlifeSpeciesAnatomy {
    std::string id; uint32_t revision = 1;
    std::array<WildlifeEllipsoidPart, kWildlifeMaxTorsoParts> torsoParts{};
    uint8_t torsoPartCount = 0;
    WildlifeTaperedChain neck;
    std::array<WildlifeEllipsoidPart, kWildlifeMaxHeadParts> headParts{};
    uint8_t headPartCount = 0;
    WildlifeMuzzleSpec muzzle; WildlifeBeakSpec beak; WildlifeJawSpec jaw;
    WildlifeEyeSpec eyes; WildlifeEarSpec ears;
    WildlifeAntennaSpec antennae; WildlifeTuskSpec tusks;
    WildlifeAntlerSpec antlers; WildlifeHornSpec horns;
    std::array<WildlifeLimbPairSpec, kWildlifeMaxLimbPairs> limbs{};
    uint8_t limbPairCount = 0;
    std::array<WildlifeWingSpec, kWildlifeMaxWingPairs> wings{};
    uint8_t wingPairCount = 0;
    WildlifeTailSpec tail; WildlifeSpineSpec spines;
    WildlifeInsectBodySpec insect;
    WildlifeGaitProfile gait; // Task 04 explicit species gait profile
    glm::vec3 centerOfMass{0,0.55f,0};
    void sanitize();
    uint64_t contentHash() const;
};
```

`sanitize()` clamps counts, repairs/clamps non-finite or non-positive
dimensions, palette slots and LOD masks, compacts invalid limb pairs, disables
invalid tusk/horn/antler chains, clamps repeated-feature counts and is
idempotent. `contentHash()` hashes every active descriptor field explicitly
(no padding bytes).

## `WildlifeSpeciesAnatomyCatalog.hpp/.cpp`

```cpp
const std::vector<WildlifeSpeciesAnatomy>& defaultWildlifeSpeciesAnatomies();
const WildlifeSpeciesAnatomy* defaultWildlifeSpeciesAnatomyById(const char* id);
void applyWildlifeProfileAnatomyFlags(WildlifeSpeciesAnatomy& anatomy,
                                      const WildlifeSpeciesProfile& profile);
WildlifeSpeciesAnatomy resolveWildlifeSpeciesAnatomy(
    const WildlifeSpeciesProfile& profile,
    const WildlifeSpeciesAnatomy* anatomyOverride = nullptr);
```

`applyWildlifeProfileAnatomyFlags()` applies explicit profile presence flags
(`hasEars`, `hasTail`, `hasAntlers`, `hasHorns`, `hasWings`) and adds generic
flagged structures when an override/custom profile enables a missing feature.
`resolveWildlifeSpeciesAnatomy()` looks up the id catalogue (or uses the
supplied override; unknown ids get a sanitized generic fallback), applies
flags, sanitizes and returns the effective anatomy. Default anatomies cover
all 13 catalogue ids (`red_deer`, `roe_deer`, `wild_boar`, `european_hare`,
`gray_wolf`, `red_fox`, `pheasant`, `mallard_duck`, `common_hawk`, `hedgehog`,
`common_lizard`, `common_frog`, `bumblebee`).
