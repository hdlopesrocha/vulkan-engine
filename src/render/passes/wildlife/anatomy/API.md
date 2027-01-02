# `src/render/passes/wildlife/anatomy/` API

All types are in the global namespace.

## `WildlifeAnatomyBuildContext.hpp`

```cpp
struct WildlifeAnatomyBuildContext {
    float bodyLengthMeters = 1.0f, bodyHeightMeters = 0.8f;
    glm::vec3 worldBase{0};
    glm::quat worldRotation{1,0,0,0};
    uint32_t seed = 0;
    std::array<glm::vec3, 3> palette{{{0.46f,0.36f,0.24f},
        {0.70f,0.64f,0.52f},{0.18f,0.15f,0.12f}}};
    int lod = 0;
    bool resting = false, grazing = false, alert = false, flying = false;
    float locomotionPhase = 0.0f, gaitAmplitude = 0.0f;
    const WildlifeArticulatedPose* articulatedPose = nullptr;
};
```

## `WildlifeAnatomyBuildStats.hpp`

```cpp
struct WildlifeAnatomyBuildStats {
    uint32_t totalPrimitives, ellipsoids, capsules = 0;
    uint32_t torso, neck, head, muzzle, beak, jaw, eyes, ears, antennae,
             tusks, antlers, horns, limbSegments, feet, wings, wingFeathers,
             tail, tailFeathers, spines, insect = 0;
    uint32_t skippedInvalid = 0;
    std::array<uint32_t, 3> paletteSlots{{0,0,0}};
};
```

`wings` counts all primitives emitted by the wing builder (leading-edge/arm
and wing blades/feathers); `wingFeathers` counts feather/blade ellipsoids
within that total. `limbSegments` counts limb capsule/joint primitives; `feet`
counts foot/extremity primitives separately.

## `WildlifeAnatomyBuilder.hpp/.cpp`

```cpp
class WildlifeAnatomyBuilder {
public:
    static void build(const WildlifeSpeciesAnatomy& anatomy,
                      const WildlifeAnatomyBuildContext& context,
                      std::vector<DynamicSdfBodyGpu>& out,
                      WildlifeAnatomyBuildStats* stats = nullptr);

    static void addEllipsoid(const WildlifeAnatomyBuildContext& context,
        const glm::vec3& localCenterMeters, const glm::vec3& radiiMeters,
        const glm::quat& localRotation, uint32_t seed, uint32_t paletteSlot,
        std::vector<DynamicSdfBodyGpu>& out,
        WildlifeAnatomyBuildStats* stats = nullptr);

    static void addTaperedCapsule(const WildlifeAnatomyBuildContext& context,
        const glm::vec3& aMeters, const glm::vec3& bMeters,
        float radiusA, float radiusB, uint32_t seed, uint32_t paletteSlot,
        std::vector<DynamicSdfBodyGpu>& out,
        WildlifeAnatomyBuildStats* stats = nullptr);

    static void buildEllipsoidParts(std::span<const WildlifeEllipsoidPart> parts,
        const WildlifeAnatomyBuildContext& context,
        std::vector<DynamicSdfBodyGpu>& out,
        WildlifeAnatomyBuildStats* stats = nullptr,
        uint32_t* categoryCounter = nullptr);

    static void buildTaperedChain(const WildlifeTaperedChain& chain,
        bool mirroredPair, const WildlifeAnatomyBuildContext& context,
        std::vector<DynamicSdfBodyGpu>& out,
        WildlifeAnatomyBuildStats* stats = nullptr);

    static void buildMuzzle(const WildlifeMuzzleSpec&, const WildlifeAnatomyBuildContext&,
        std::vector<DynamicSdfBodyGpu>&, WildlifeAnatomyBuildStats* = nullptr);
    static void buildBeak(const WildlifeBeakSpec&, const WildlifeAnatomyBuildContext&,
        std::vector<DynamicSdfBodyGpu>&, WildlifeAnatomyBuildStats* = nullptr);
    static void buildJaw(const WildlifeJawSpec&, const WildlifeAnatomyBuildContext&,
        std::vector<DynamicSdfBodyGpu>&, WildlifeAnatomyBuildStats* = nullptr);
    static void buildEyes(const WildlifeEyeSpec&, const WildlifeAnatomyBuildContext&,
        std::vector<DynamicSdfBodyGpu>&, WildlifeAnatomyBuildStats* = nullptr);
    static void buildEars(const WildlifeEarSpec&, const WildlifeAnatomyBuildContext&,
        std::vector<DynamicSdfBodyGpu>&, WildlifeAnatomyBuildStats* = nullptr);
    static void buildAntennae(const WildlifeAntennaSpec&, const WildlifeAnatomyBuildContext&,
        std::vector<DynamicSdfBodyGpu>&, WildlifeAnatomyBuildStats* = nullptr);
    static void buildTusks(const WildlifeTuskSpec&, const WildlifeAnatomyBuildContext&,
        std::vector<DynamicSdfBodyGpu>&, WildlifeAnatomyBuildStats* = nullptr);
    static void buildAntlers(const WildlifeAntlerSpec&, const WildlifeAnatomyBuildContext&,
        std::vector<DynamicSdfBodyGpu>&, WildlifeAnatomyBuildStats* = nullptr);
    static void buildHorns(const WildlifeHornSpec&, const WildlifeAnatomyBuildContext&,
        std::vector<DynamicSdfBodyGpu>&, WildlifeAnatomyBuildStats* = nullptr);
    static void buildLimbPair(const WildlifeLimbPairSpec&, const WildlifeAnatomyBuildContext&,
        std::vector<DynamicSdfBodyGpu>&, WildlifeAnatomyBuildStats* = nullptr,
        uint8_t limbPairIndex = 0);
    static void buildFoot(const WildlifeFootSpec&, const glm::vec3& localFootMeters,
        float sideSign, const WildlifeAnatomyBuildContext&,
        std::vector<DynamicSdfBodyGpu>&, WildlifeAnatomyBuildStats* = nullptr,
        const WildlifeFootPose* footPose = nullptr);
    static void buildWingPair(const WildlifeWingSpec&, const WildlifeAnatomyBuildContext&,
        std::vector<DynamicSdfBodyGpu>&, WildlifeAnatomyBuildStats* = nullptr,
        uint8_t wingPairIndex = 0);
    static void buildTail(const WildlifeTailSpec&, const WildlifeAnatomyBuildContext&,
        std::vector<DynamicSdfBodyGpu>&, WildlifeAnatomyBuildStats* = nullptr);
    static void buildSpines(const WildlifeSpineSpec&, const WildlifeAnatomyBuildContext&,
        std::vector<DynamicSdfBodyGpu>&, WildlifeAnatomyBuildStats* = nullptr);
    static void buildInsectBody(const WildlifeInsectBodySpec&, const WildlifeAnatomyBuildContext&,
        std::vector<DynamicSdfBodyGpu>&, WildlifeAnatomyBuildStats* = nullptr);
};
```

`build()` resets `*stats` if supplied, then emits schema parts in
deterministic order: torso parts -> insect tagmata/stripes -> neck -> head
parts -> muzzle/beak/jaw/eyes/ears/antennae/tusks/antlers/horns -> explicit
limb pairs -> wing pairs -> tail -> spines. When
`context.articulatedPose && articulatedPose->active`, posed transforms are
applied per semantic group/limb/foot/wing/tail/insect/spine while preserving
primitive order/stats; otherwise the exact Task 03 legacy rest/static path is
used. Each operation validates input,
emits only `DynamicSdfBodyGpu::kCapsule`/`kEllipsoid` wildlife-palette records
with conservative AABBs and finite positive dimensions (`1e-4 m` numerical
floor), and skips malformed/degenerate descriptors incrementing
`skippedInvalid`.
