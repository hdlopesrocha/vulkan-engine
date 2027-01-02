# `src/world/wildlife/ground/` API

All types live in the global namespace. No provider depends on Vulkan,
renderer state or simulation ownership.

## Status, sample and contract headers

```cpp
enum class WildlifeGroundStatus : uint8_t {
    Valid = 0, InvalidQuery = 1, OutOfBounds = 2,
    NoSurface = 3, InvalidSurface = 4, Unavailable = 5,
};
const char* wildlifeGroundStatusName(WildlifeGroundStatus);

struct WildlifeGroundSample {
    glm::vec3 position{0.0f};
    glm::vec3 normal{0.0f};
    WildlifeGroundStatus status = WildlifeGroundStatus::Unavailable;
    bool valid() const; // status Valid, finite position, finite unit-length normal
};

enum class WildlifeGroundProviderKind : uint8_t {
    None = 0, HeightFunction = 1, ColumnGrid = 2, SdfOctree = 3,
    AnalyticPatches = 4,
};
const char* wildlifeGroundProviderKindName(WildlifeGroundProviderKind);

class WildlifeGroundProvider {
public:
    virtual ~WildlifeGroundProvider() = default;
    virtual WildlifeGroundSample sampleGround(float worldX, float worldZ) const = 0;
    virtual std::uint64_t revision() const = 0;
    virtual std::uint64_t surfaceIdentity() const = 0;
    virtual WildlifeGroundProviderKind kind() const = 0;
    virtual const char* name() const = 0;
    virtual bool authoritative() const { return true; }
};
```

## Adapters

```cpp
class WildlifeHeightFunctionGroundProvider final : public WildlifeGroundProvider {
public:
    WildlifeHeightFunctionGroundProvider(
        std::shared_ptr<const HeightFunction> heightFunction,
        std::optional<BoundingBox> bounds = std::nullopt,
        std::uint64_t revision = 1u,
        float normalSampleStepMeters = 0.10f);
    WildlifeGroundSample sampleGround(float worldX, float worldZ) const override;
    std::uint64_t revision() const override;
    std::uint64_t surfaceIdentity() const override;
    WildlifeGroundProviderKind kind() const override; // HeightFunction
    const char* name() const override;                 // "height_function"
};
```

```cpp
class WildlifeColumnGridGroundProvider final : public WildlifeGroundProvider {
public:
    WildlifeColumnGridGroundProvider(
        std::shared_ptr<const TerrainColumnGrid> grid,
        std::optional<BoundingBox> bounds,
        std::uint64_t revision = 1u,
        float normalSampleStepMeters = 0.10f);
    WildlifeGroundSample sampleGround(float worldX, float worldZ) const override;
    std::uint64_t revision() const override;
    std::uint64_t surfaceIdentity() const override;
    WildlifeGroundProviderKind kind() const override; // ColumnGrid
    const char* name() const override;                 // "column_grid"
};
```

```cpp
class WildlifeSdfOctreeGroundProvider final : public WildlifeGroundProvider {
public:
    WildlifeSdfOctreeGroundProvider(
        std::shared_ptr<const Octree> octree,
        float searchTopMeters, float searchBottomMeters,
        float scanStepMeters = 0.05f, std::uint32_t maxScanSamples = 96u,
        std::uint32_t maxRefineIterations = 24u,
        std::uint64_t revisionOverride = 0u);
    ~WildlifeSdfOctreeGroundProvider() override;
    WildlifeGroundSample sampleGround(float worldX, float worldZ) const override;
    std::uint64_t revision() const override; // override or Octree::structureGeneration()
    std::uint64_t surfaceIdentity() const override;
    WildlifeGroundProviderKind kind() const override; // SdfOctree
    const char* name() const override;                 // "sdf_octree"
};
```

## Analytic diagnostic/test terrain

```cpp
enum class WildlifeTerrainShape : uint8_t {
    Flat = 0, Uphill = 1, Downhill = 2, CrossSlope = 3, Uneven = 4, Step = 5,
};
const char* wildlifeTerrainShapeName(WildlifeTerrainShape);

class WildlifeAnalyticTerrain final : public HeightFunction {
public:
    WildlifeTerrainShape shape = WildlifeTerrainShape::Flat;
    float originX = 0.0f, originZ = 0.0f;
    float slope = 0.18f, unevenAmplitude = 0.09f;
    float stepHeight = 0.12f, stepStart = 0.15f, stepWidth = 0.15f;
    float getHeightAt(float worldX, float worldZ) const override;
};

class WildlifeTerrainPatchProvider final : public WildlifeGroundProvider {
public:
    static constexpr std::uint8_t kPatchCount = 6u;
    static constexpr float kPatchPitch = 5.0f;
    static constexpr float kPatchHalfX = 2.2f;
    static constexpr float kPatchHalfZ = 1.6f;
    static constexpr float kSlope = 0.18f;
    static constexpr float kUnevenAmplitude = 0.09f;
    static constexpr float kStepHeight = 0.12f;

    explicit WildlifeTerrainPatchProvider(std::uint64_t revision = 1u,
                                          float normalSampleStepMeters = 0.03f);
    WildlifeGroundSample sampleGround(float worldX, float worldZ) const override;
    std::uint64_t revision() const override;
    std::uint64_t surfaceIdentity() const override;
    WildlifeGroundProviderKind kind() const override; // AnalyticPatches
    const char* name() const override;                 // "analytic_patches"

    static WildlifeTerrainShape shapeForPatch(int patchIndex);
    static glm::vec2 patchCenter(int patchIndex);
    static WildlifeAnalyticTerrain terrainForPatch(int patchIndex);
    static int patchIndexAtWorldX(float worldX);
    static const char* patchName(int patchIndex);
};
```
