# `src/geometry/materials/` API

Signature-level reference for the CPU hierarchical material-mixing library.
Every type lives in the header named after it; include that header directly —
there is no umbrella. Two headers currently declare more than one public type
and are marked below (see [Contracts](#contracts)).

## Enums

### `MaterialMixMode` (`MaterialMixMode.hpp`)

How one brush/material index resolves.

| Value | Numeric | Meaning |
|---|---|---|
| `Direct` | `0` | Sample the material's own texture layer (legacy path). |
| `Group` | `1` | Blend the variations of one Material Group (level 1 only). |
| `TerrainMix` | `2` | Evaluate a Terrain Group Mixer (level 2, with level 1 inside). |
| `TextureMix` | `3` | Explicit weighted blend from a shared `TextureMaterialMixer` record (no noise). |

```cpp
enum class MaterialMixMode : uint32_t {
    Direct = 0,
    Group = 1,
    TerrainMix = 2,
    TextureMix = 3,
};
```

### `TextureMaterialMixer` (`TextureMaterialMixer.hpp`)

```cpp
struct TextureMaterialMixer {
    struct Entry {
        uint32_t material; float weight; uint32_t group; uint32_t flags;
        glm::vec4 vegetation;   // grass, bush, ground, tree
        glm::vec4 tintCanopy;   // rgb tint, canopy coverage
    };
    static constexpr uint32_t kMaxContributions = 4;
    std::string name;
    std::vector<Entry> entries;
    uint32_t id = 0;
    int addMaterial(uint32_t material, float weight);
    bool removeMaterial(uint32_t material);
    bool setWeight(uint32_t material, float weight);
    float weightOf(uint32_t material) const;
    const Entry* entryFor(uint32_t material) const;
    bool normalize();
    bool valid(uint32_t materialCount = 0) const;
    void replace(const TextureMaterialMixer& other);
    void merge(const TextureMaterialMixer& other, float factor = 0.5f);
    static TextureMaterialMixer blended(const TextureMaterialMixer&,
                                        const TextureMaterialMixer&, float factor = 0.5f);
    std::string contentKey() const;
};
```

### `MixingNoiseType` (`MixingNoiseType.hpp`) / `MixerBlendMode` (`MixerBlendMode.hpp`)

```cpp
enum class MixingNoiseType : uint32_t { Perlin = 0, Voronoi = 1 };
enum class MixerBlendMode : uint32_t { Noise = 0, Bump = 1 };
```

`TextureMix` explicit-weight mixers do not use either knob: they are authored
constants. Noise settings belong to Material Groups and Terrain Group Mixers.

## Structs

### `GroupMixerSettings` (`GroupMixerSettings.hpp`)

Shared configuration for one noise-driven mixing level; consumed by both
`MaterialGroup::mixer` (level 1) and `TerrainGroupMixer::mixer` (level 2).

| Field | Type | Default | Meaning |
|---|---|---|---|
| `noiseLayer` | `uint32_t` | `0` | Slice of the precomputed noise array (see `src/render/gpu/resources/NoiseTextureLibrary`). |
| `noiseScale` | `float` | `0.01f` | World-space frequency: `1 / feature wavelength` in metres. |
| `noiseOffset` | `glm::vec2` | `(0, 0)` | World-space offset before sampling; decorrelates mixers sharing a slice. |
| `blendIntensity` | `float` | `1.0f` | Overall blend strength `[0, 1]`; `0` keeps the assigned material only. |
| `blendContrast` | `float` | `1.0f` | Contrast around the `0.5` midpoint `[0, 4]`. |
| `blendWidth` | `float` | `0.35f` | Smooth transition-band width `[0.01, 1]`; smaller = sharper seams. |
| `octaves` | `uint32_t` | `2` | fBm octaves sampled from the same slice. |
| `persistence` | `float` | `0.5f` | Amplitude falloff between octaves. |
| `heightInfluence` | `float` | `0.0f` | World-height gate influence `[0, 1]`. |
| `heightMin` | `float` | `-1.0e9f` | Gate lower edge in world metres. |
| `heightMax` | `float` | `1.0e9f` | Gate upper edge in world metres. |
| `noiseType` | `MixingNoiseType` | `Perlin` | `Perlin` reads precomputed fBm slices; `Voronoi` is analytic. |
| `voronoiCellScale` | `float` | `1.0f` | Voronoi cells per noise-space unit. |
| `voronoiJitter` | `float` | `0.85f` | Cell-seed displacement `[0, 1]`. |
| `voronoiBorder` | `float` | `0.35f` | Cell-boundary transition width `[0.01, 1]`. |
| `voronoiMetric` | `uint32_t` | `0` | `0` Euclidean, `1` Manhattan. |
| `blendMode` | `MixerBlendMode` | `Noise` | `Bump` uses height maps to decide which texture is visible. |
| `regionCenter` | `float` | `0.5f` | Bump blend-region centre; below 0.5 favours the incoming material. |
| `regionWidth` | `float` | `0.35f` | Width of the bump blend region. |
| `bumpInfluence` | `float` | `1.0f` | Strength of the bump dominance override. |

```cpp
bool active() const; // blendIntensity > 0 && blendWidth > 0 && octaves > 0
```

### `MaterialVariation` (`MaterialVariation.hpp`)

One explicitly authored texture variation of a Material Group. The material
index is an existing scene material / brush index.

| Field | Type | Default | Meaning |
|---|---|---|---|
| `materialIndex` | `uint32_t` | `0` | Existing material index (scene material table / brush index). |
| `weight` | `float` | `1.0f` | Relative participation weight (`>= 0`). |
| `bias` | `float` | `0.0f` | Per-variation noise bias `[-1, 1]`; multiplicative gain `2^(2*bias)`. |
| `flags` | `uint32_t` | `0` | Reserved for future per-variation gates. |

### `MaterialGroup` (`MaterialGroup.hpp`)

A family of related terrain materials; owns one level-1 mixer.

| Field | Type | Default | Meaning |
|---|---|---|---|
| `name` | `std::string` | empty | Authored name; used by `findGroup()` and validation messages. |
| `variations` | `std::vector<MaterialVariation>` | empty | Authored variations; at most `kMaxVariations` are uploaded. |
| `mixer` | `GroupMixerSettings` | defaults | Level-1 noise settings. |
| `variationInfluence` | `float` | `1.0f` | How strongly non-assigned variations participate `[0, 1]`. The assigned variation is always present. |
| `textureScale` | `float` | `1.0f` | Independent texture scale multiplier for the group. |
| `id` | `uint32_t` | `0` | Stable id assigned by `MaterialMixLibrary::addGroup`; not serialized. |
| `vegetationDensity` | `glm::vec4` | `(0, 0, 0, 0)` | `x` grass, `y` bush, `z` ground cover, `w` trees. |
| `vegetationTint` | `glm::vec4` | `(1, 1, 1, 0)` | `rgb` spawned-vegetation tint, `w` canopy coverage. |

```cpp
static constexpr uint32_t kMaxVariations = 4;
```

### `TerrainGroupEntry` (`TerrainGroupEntry.hpp`)

One Material Group participating in a Terrain Group Mixer.

| Field | Type | Default | Meaning |
|---|---|---|---|
| `group` | `uint32_t` | `0` | Material Group id. |
| `primaryMaterial` | `uint32_t` | `0` | Variation pinned as the brush assignment for this transition; `0` = first variation. |
| `weight` | `float` | `1.0f` | Relative participation weight of the whole group (`>= 0`). |
| `flags` | `uint32_t` | `0` | Reserved for future per-entry gates. |

### `TerrainGroupMixer` (`TerrainGroupMixer.hpp`)

Level-2 mixer that combines the results of several Material Group mixers.

| Field | Type | Default | Meaning |
|---|---|---|---|
| `name` | `std::string` | empty | Authored name for validation/debug. |
| `groups` | `std::vector<TerrainGroupEntry>` | empty | Participating groups; at most `kMaxGroups` are uploaded. |
| `mixer` | `GroupMixerSettings` | defaults | Independent level-2 noise settings. |
| `id` | `uint32_t` | `0` | Stable id assigned by `MaterialMixLibrary::addTerrainMixer`. |

```cpp
static constexpr uint32_t kMaxGroups = 4;
```

### `MaterialMixDefinition` (`MaterialMixDefinition.hpp`)

Compact reusable definition used when binding a terrain mix to a brush;
`setBrushMix` copies its terrain mixer id and fallback material into the brush
table, so changing the definition's `terrainMixer` or `fallbackMaterial` later
requires rebinding the brush (mixer edits are still picked up through the
shared mixer id).

| Field | Type | Default | Meaning |
|---|---|---|---|
| `name` | `std::string` | empty | Authored name. |
| `terrainMixer` | `uint32_t` | `0` | Level-2 mixer id used by this definition. |
| `fallbackMaterial` | `uint32_t` | `0` | Material used for parameters / consumers that cannot evaluate the mix (e.g. Blender export). |
| `flags` | `uint32_t` | `0` | Reserved (debug tinting, vegetation toggles). |
| `id` | `uint32_t` | `0` | Stable id assigned by `addMixDefinition`. |

### `MaterialMixReference` (`MaterialMixReference.hpp`)

CPU-side resolution record for a brush index; mirrors `MaterialMixRefGpu`.

| Field | Type | Default | Meaning |
|---|---|---|---|
| `mode` | `MaterialMixMode` | `Direct` | Resolution path. |
| `index` | `uint32_t` | `0` | Group id (`Group`) or terrain mixer id (`TerrainMix`). |
| `primary` | `uint32_t` | `0` | Authoritative material (parameters / pinned variation). |
| `flags` | `uint32_t` | `0` | Reserved. |

```cpp
static MaterialMixReference direct(uint32_t material);
// returns {MaterialMixMode::Direct, 0u, material, 0u}
```

### `MaterialMixContributionCpu` (`MaterialMixContributionCpu.hpp`)

One resolved material contribution; CPU twin of `MixContribution` in
`shaders/includes/solid/MaterialMixCore.glsl`.

```cpp
struct MaterialMixContributionCpu {
    uint32_t material = 0;
    int32_t group = -1;   // Material Group id, -1 for a direct material
    float weight = 0.0f;
    float scale = 1.0f;   // group textureScale applied to texture sampling
};
```

### `MaterialMixSampleCpu` (`MaterialMixSampleCpu.hpp`)

Bounded, normalized contribution list returned by
`MaterialMixEvaluator::evaluate`.

```cpp
struct MaterialMixSampleCpu {
    std::array<MaterialMixContributionCpu, 4> contributions{};
    int count = 0;
};
```

## Classes

### `MaterialMixLibrary` (`MaterialMixLibrary.hpp` / `.cpp`)

Authoring-time registry of Material Groups, Terrain Group Mixers and mix
definitions plus the per-brush resolution table. Vulkan-free; structural
mutators bump `revision()`.

```cpp
MaterialMixLibrary(); // implicit default constructor (no user-declared ctor)

uint32_t addGroup(MaterialGroup group);
uint32_t addTerrainMixer(TerrainGroupMixer mixer);
uint32_t addMixDefinition(MaterialMixDefinition definition);
uint32_t addTextureMixer(TextureMaterialMixer mixer);
int getOrCreateTextureMixer(const TextureMaterialMixer& mixer);

MaterialGroup& group(uint32_t id);
const MaterialGroup& group(uint32_t id) const;
TerrainGroupMixer& terrainMixer(uint32_t id);
const TerrainGroupMixer& terrainMixer(uint32_t id) const;
TextureMaterialMixer& textureMixer(uint32_t id);
const TextureMaterialMixer& textureMixer(uint32_t id) const;

[[nodiscard]] int findGroup(std::string_view name) const;
[[nodiscard]] int findMixDefinition(std::string_view name) const;
[[nodiscard]] int findTextureMixer(std::string_view name) const;

[[nodiscard]] size_t groupCount() const;
[[nodiscard]] size_t terrainMixerCount() const;
[[nodiscard]] size_t textureMixerCount() const;
static constexpr uint32_t kMaxTextureMixers = 128;

void resizeBrushes(size_t count);
[[nodiscard]] size_t brushCount() const;

void setBrushGroup(uint32_t brush, uint32_t groupId, uint32_t primaryMaterial);
void setBrushMix(uint32_t brush, uint32_t definitionId);
void setBrushTextureMix(uint32_t brush, uint32_t mixerId, uint32_t primaryMaterial);
void setTextureMixerBrushRange(uint32_t first, uint32_t count);
int bindTextureMixer(uint32_t mixerId);
[[nodiscard]] int textureMixerBrush(uint32_t mixerId) const;
[[nodiscard]] MaterialMixReference resolve(uint32_t brush) const;

void setMaterialCount(uint32_t count);
[[nodiscard]] uint32_t materialCount() const;

[[nodiscard]] uint64_t revision() const;
void touch();

[[nodiscard]] std::vector<std::string> validate(
    uint32_t noiseLayerCount = 0) const;
```

Behaviour:

- `addGroup` assigns `group.id = groups_.size()` and returns it; same pattern
  for `addTerrainMixer`, `addMixDefinition` and `addTextureMixer`.
- `addTextureMixer` decorates each entry with the group/vegetation/tint of the
  owning Material Group, so a mixer references existing materials only.
  `getOrCreateTextureMixer` deduplicates by normalized material/weight content,
  reuses an id when possible and returns `-1` at `kMaxTextureMixers`.
- `setTextureMixerBrushRange` reserves a bounded brush-index range;
  `bindTextureMixer` allocates one shared index per mixer (idempotent) and
  `setBrushTextureMix` makes that index resolve to `MaterialMixMode::TextureMix`.
- `group`/`terrainMixer`/`textureMixer` throw `std::out_of_range` for an
  unknown id. `findGroup`, `findMixDefinition` and `findTextureMixer` return
  `-1` when the name is absent.
- `resizeBrushes` is grow-only; new entries become
  `MaterialMixReference::direct(i)`, existing entries are untouched.
  `setBrushGroup` / `setBrushMix` / `setBrushTextureMix` resize on demand.
- `setBrushMix` stores `{TerrainMix, definition.terrainMixer,
  definition.fallbackMaterial, 0}`; the definition is resolved at authoring
  time, so later mixer edits are picked up through the terrain mixer id.
- `resolve` returns `direct(brush)` for an index outside the brush table.
- `validate` returns human-readable problems (empty vector = safe to upload),
  including range checks on materials, groups, mixer ids, pins, weights,
  noise layers and the fixed variation/group budgets.

### `MaterialMixEvaluator` (`MaterialMixEvaluator.hpp` / `.cpp`)

CPU evaluation of the same two-level hierarchy as the terrain shader. Holds
references only; both dependencies must outlive the evaluator.

```cpp
MaterialMixEvaluator(const MaterialMixLibrary& library,
                     const NoiseFieldCpu& noise);

[[nodiscard]] MaterialMixSampleCpu evaluate(uint32_t brush,
                                            const glm::vec3& position,
                                            const glm::vec3& normal) const;

[[nodiscard]] glm::vec4 terrainGroupWeights(uint32_t brush,
                                            const glm::vec3& position,
                                            const glm::vec3& normal) const;

[[nodiscard]] glm::vec4 groupVariationWeights(uint32_t brush,
                                              const glm::vec3& position,
                                              const glm::vec3& normal) const;

[[nodiscard]] glm::vec4 vegetationDensity(uint32_t brush,
                                          const glm::vec3& position,
                                          const glm::vec3& normal) const;
```

Behaviour:

- `evaluate` returns 1..4 contributions with positive weights normalized to 1.
  A `Direct` brush returns one full-weight contribution with `group = -1`.
- `terrainGroupWeights` returns the level-2 partition (zero for a non-terrain
  brush) normalized across the participating group weights.
- `groupVariationWeights` returns the level-1 weights of the primary group (the
  first group for a `TerrainMix` brush); zero for `Direct`.
- `vegetationDensity` returns the weighted sum of the groups'
  `MaterialGroup::vegetationDensity` records and is the CPU bridge used by
  `src/world/vegetation/`.
- Sampling is in world space and uses the same triplanar projection as
  `MixNoise.glsl` (`xz` for a top surface, `zy` / `xy` for vertical faces), so
  the CPU distribution and the rendered surface use the same masks.
- Private helpers (`shapedNoise`, `partition`, `accumulate`, `evaluateGroup`)
  hold the noise shaping, partition, strongest-four selection and level-1
  accumulation; they are implementation details.

## Surface effects

### Enums and channel records

```cpp
enum class SurfaceEffectType : uint32_t {
    None = 0, Scratches = 1, Erosion = 2, Polish = 3, Cracks = 4,
    Rust = 5, Corrosion = 6, Dirt = 7, Pores = 8, Moss = 9, Lichen = 10,
    WetFilm = 11, Weathering = 12, Chips = 13, Grain = 14, PaintWear = 15,
    Mineral = 16, Graph = 17, MaterialLayer = 18, SmoothSdf = 19, Count = 20
};
enum class SurfaceEffectMode : uint32_t { Visual = 0, Geometric = 1 };
enum class SurfaceEffectSpace : uint32_t { World = 0, Surface = 1, Object = 2, Triplanar = 3, Count = 4 };
enum class SurfaceEffectBlendMode : uint32_t {
    Normal = 0, Multiply = 1, Add = 2, Overlay = 3, Screen = 4,
    Replace = 5, MaskedMaterial = 6, Count = 7
};
enum class SurfaceEffectGeometryOperation : uint32_t {
    Displace = 0, SmoothCarve = 1, SmoothProtrude = 2, SmoothUnion = 3,
    SmoothIntersection = 4, SmoothSubtraction = 5, Count = 6
};
```

`SurfaceEffectMaskType` covers None, Sphere, Capsule, RoundedBox, Box,
Cylinder, Cone, Torus, Segment, RepeatedPrimitive, Voronoi, Worley, Perlin,
Fbm, Ridged, Directional, Anisotropic, Fracture and Graph.
`surfaceEffectTypeSupportsGeometry()` is true for Scratches, Erosion, Cracks,
Pores, Chips, Weathering and SmoothSdf; `surfaceEffectMaskIsPrimitive()` covers
the eight primitive selectors. Each enum has a `surfaceEffect*Name` and
`surfaceEffect*FromName` helper in `SurfaceEffectLayer.cpp`.

`SurfaceEffectChannelSettings` = `{ bool enabled; float intensity; SurfaceEffectBlendMode blendMode; float coverage; float scale; int materialIndex; }`;
`SurfaceEffectChannels` owns `albedo, normal, roughness, metallic, ao, height, emissive, wetness` with `at(int)` and `setAllEnabled(bool)`.

### `SurfaceEffectLayer` (`SurfaceEffectLayer.hpp` / `.cpp`)

Fields: `id`, `name`, `type`, `enabled`, `mode`, `intensity`, `spatialScale`,
`frequency`, `threshold`, `edgeWidth`, `orientation`, `direction`, `seed`,
`space`, `blendMode`, `blendAmount`, mask fields (`maskType`, radius/length/
width/height, repeat/density/threshold/edge, direction, orientation, variation,
warp, `maskGraphIndex`), `graphIndex`, `graphEntryTable`, `materialIndex`,
`channels`, geometric fields (`geometryOperation`, `depth`, `maxBound`,
`wavelength`, `lipschitz`, `smoothness`, `heightScale`), `lodScale`, `lodBias`,
`tint`, `emissiveColor`.

```cpp
bool isGeometric() const;
bool isSmoothCsg() const;
bool usesPrimitiveMaskSdf() const;
bool requiresGraph() const;    // Graph type or Graph mask
bool requiresMaterial() const; // MaterialLayer
void setTypeDefaults();
void clamp();
bool validate(std::string* error = nullptr) const;
uint64_t contentHash() const;
void writeJson(JsonWriter&) const;
static bool readJson(const geojson::Value&, SurfaceEffectLayer&, std::string* error = nullptr);
const char* surfaceEffectChannelName(int channel); // 0..7
```

`clamp()` sanitises finite values/ranges, repairs zero directions, forces
SmoothSdf to Geometric, rejects geometric mode on non-geometry-capable types
and clamps `space` to the four supported spaces. `validate()` checks enum
ranges, finite/range values, at least one enabled channel for visual layers,
geometric bound/wavelength/lipschitz/smoothness, Smooth CSG mask requirement
(primitive SDF or Graph mask), and Graph/material index presence. Graph masks
are valid on geometric layers, Graph geometric layers validate as bounded
signed displacements, and `SE_SPACE_OBJECT`/`SE_SPACE_TRIPLANAR` are packed
into the two-bit `space` field at bits 16..17 of `SurfaceEffectLayerGpu.info`.

### `SurfaceEffectStack` (`SurfaceEffectStack.hpp` / `.cpp`)

```cpp
std::vector<SurfaceEffectLayer> layers;
uint32_t nextId = 1;
bool previewBypass = false, previewDisableGeometry = false, previewMaskOnly = false;
int previewOnlyLayer = -1;

SurfaceEffectLayer& addLayer(SurfaceEffectType, const std::string& name = {});
bool removeLayer(size_t); bool duplicateLayer(size_t);
bool moveLayer(size_t from, size_t to); bool moveLayerUp(size_t); bool moveLayerDown(size_t);
bool reorder(const std::vector<size_t>& newOrder);
bool setEnabled(uint32_t layerId, bool enabled); void setAllEnabled(bool);
void clear(); void reset(); void clearPreview();
SurfaceEffectLayer* findLayer(uint32_t); const SurfaceEffectLayer* findLayer(uint32_t) const;
size_t indexOfLayer(uint32_t) const;
bool hasGeometry() const; bool hasGraphLayer() const;
bool hasProceduralMaterialSource(const std::vector<bool>& proceduralMask) const;
uint32_t enabledLayerCount() const; uint32_t enabledGeometryLayerCount() const;
float maxGeometryBound() const; float minGeometryWavelength() const; float maxGeometryLipschitz() const;
bool effectiveGeometryActive() const; float effectiveGeometryBound() const;
bool validate(size_t materialCount = 0, size_t definitionGraphCount = 113,
              size_t entryGraphCount = 8, std::string* error = nullptr) const;
uint64_t contentHash() const;
void writeJson(JsonWriter&) const;
static bool readJson(const geojson::Value&, SurfaceEffectStack&, std::string* error = nullptr);
```

Duplicated/reordered layers keep stable IDs (duplicates get a fresh ID); preview
fields are transient and excluded from JSON/content hash.

### `SurfaceEffectPreset` (`SurfaceEffectPreset.hpp` / `.cpp`)

```cpp
struct SurfaceEffectPreset { static constexpr int kSchemaVersion = 1;
    std::string name, description; std::vector<SurfaceEffectLayer> layers;
    void writeJson(JsonWriter&) const;
    static bool readJson(const geojson::Value&, SurfaceEffectPreset&, std::string* error = nullptr);
};
const std::vector<SurfaceEffectPreset>& builtInSurfaceEffectPresets(); // 20 presets
const SurfaceEffectPreset* findBuiltInSurfaceEffectPreset(const std::string& name);
bool applySurfaceEffectPreset(SurfaceEffectStack&, const SurfaceEffectPreset&, bool replaceExisting = false);
bool applySurfaceEffectPreset(SurfaceEffectStack&, const std::string& name, bool replaceExisting = false, std::string* error = nullptr);
bool saveSurfaceEffectPresetFile(const std::string& path, const SurfaceEffectPreset&, std::string* error = nullptr);
bool loadSurfaceEffectPresetFile(const std::string& path, SurfaceEffectPreset&, std::string* error = nullptr);
std::vector<std::string> listUserSurfaceEffectPresets(const std::string& directory);
```

### `SurfaceEffectStore` (`SurfaceEffectStore.hpp` / `.cpp`)

```cpp
std::vector<SurfaceEffectStack> stacks; uint64_t revision = 0;
void resize(size_t); size_t size() const;
SurfaceEffectStack& stack(size_t); const SurfaceEffectStack& stack(size_t) const;
bool hasEffects(size_t) const; bool hasAnyEffects() const; bool hasGeometry() const;
float maxGeometryBound() const; bool hasGraphLayer() const;
bool hasProceduralMaterialSource(const std::vector<bool>&) const;
void clear(); void markChanged(); uint64_t contentHash() const;
bool validate(size_t materialCount = 0, size_t definitionGraphCount = 113,
              size_t entryGraphCount = 8, std::string* error = nullptr) const;
void writeJson(JsonWriter&) const;
std::string toJsonString() const;
static bool readJson(const geojson::Value&, SurfaceEffectStore&, std::string* error = nullptr);
bool saveToFile(const std::string&, std::string* error = nullptr) const;
bool loadFromFile(const std::string&, size_t materialCount = 0, std::string* error = nullptr);
bool loadFromJsonString(const std::string&, size_t materialCount = 0, std::string* error = nullptr);
```

Format string `vulkan-engine-surface-effect-store`, `schemaVersion` 1. Reads
reject non-objects, unsupported versions/format and invalid stacks; successful
loads replace the store and bump `revision` (the GPU sync gate compares both
revision and content hash, so reloads cannot collide with a previously
committed revision). `validate()` checks every stack plus material-reference
cycles across source and per-channel references. `hasGraphLayer()` /
`hasProceduralMaterialSource()` skip `previewBypass` stacks but do not account
for `previewOnlyLayer`/mask-only preview state; variant selection no longer
depends on `hasGraphLayer()`.

### `SurfaceEffectGpuPack` (`SurfaceEffectGpuPack.hpp` / `.cpp`)

```cpp
struct SurfaceEffectPackLimits {
    size_t maxStacks = kSurfaceEffectMaxMaterialStacks; // 65536 default
    size_t maxLayers = kSurfaceEffectMaxLayersGpu;      // 65536 default
};
static bool packLayer(const SurfaceEffectLayer&, SurfaceEffectLayerGpu&, std::string* error = nullptr);
static bool packAll(const SurfaceEffectStore&, size_t materialCount,
                    size_t definitionGraphCount, size_t entryGraphCount,
                    std::vector<SurfaceEffectStackGpu>& outStacks,
                    std::vector<SurfaceEffectLayerGpu>& outLayers,
                    std::string* error = nullptr,
                    const SurfaceEffectPackLimits& limits = {});
```

`SurfaceEffectStackGpu` is 32 B (`header` = layer offset/count/geometry count/
flags; `geometryBounds` = max bound/lipschitz/min wavelength/active).
`SurfaceEffectLayerGpu` is 352 B (22 `vec4`/`uvec4` records, offsets pinned by
`static_assert`). Packing skips disabled layers, honors preview flags, encodes
`-1` material indices as `0xFFFFFFFF`, rejects invalid stacks/capacity overflow,
sums conservative geometry bounds/lipschitz and minimum wavelength, applies a
documented 2x Lipschitz allowance for Graph geometry/masks, and accepts custom
`SurfaceEffectPackLimits` (runtime callers pass device-range-derived limits;
defaults 65,536 stacks / 65,536 layers replace the old fixed 4096/1024 caps).

### `SurfaceEffectStoragePlan` (`SurfaceEffectStoragePlan.hpp` / `.cpp`)

```cpp
struct SurfaceEffectStoragePlan {
    static constexpr uint32_t kStackPageSize = 256u;
    static constexpr uint32_t kLayerPageSize = 1024u;
    static constexpr uint32_t kInitialStackPages = 2u;
    static constexpr uint32_t kInitialLayerPages = 1u;

    size_t stackCapacity = 0;
    size_t layerCapacity = 0;
    bool stackGrowth = false;
    bool layerGrowth = false;
    uint64_t generation = 0;

    static SurfaceEffectStoragePlan initial(size_t minStacks, size_t maxRangeBytes);
    static bool planGrowth(size_t currentStacks, size_t currentLayers,
                           size_t requiredStacks, size_t requiredLayers,
                           size_t maxRangeBytes, uint64_t generation,
                           SurfaceEffectStoragePlan& out,
                           std::string* error = nullptr);
    bool buffersDiffer(const SurfaceEffectStoragePlan& other) const;
    size_t stackBytes() const; // stackCapacity * 32
    size_t layerBytes() const; // layerCapacity * 352
};
```

`planGrowth()` keeps at least the current capacities, rounds increased counts
up in whole pages with the initial minimums, and returns false with
`"surface effect sidecar exceeds device storage buffer range"` when the
required stack or layer count exceeds the byte range `maxRangeBytes` allows.
`MaterialManager` consumes the plan to grow both sidecar buffers
transactionally and uses `generation`/dirty state to refresh descriptors.

## Contracts

- **Surface Effects record layout:** `SurfaceEffectStackGpu` (32 B, binding
  47) and `SurfaceEffectLayerGpu` (352 B, binding 48) keep their existing
  layouts; the two-bit coordinate space occupies bits 16..17 of
  `SurfaceEffectLayerGpu.info.w` (World/Surface/Object/Triplanar). Storage
  capacity is page-planned, not fixed at 4096/1024; Graph masks and geometric
  Graph layers are supported, while geometry-only legacy texture/chart mapping
  remains disabled in shaders.
- **One type per header:** most types follow it. `MaterialMixReference.hpp`
  declares both `MaterialMixMode` and `MaterialMixReference`, and
  `MaterialMixEvaluator.hpp` declares `MaterialMixContributionCpu`,
  `MaterialMixSampleCpu` and `MaterialMixEvaluator`; those headers are pending a
  split under [`../docs/specs/coding-rules.md`](../docs/specs/coding-rules.md). Include the
  owning header, not an umbrella.
- The CPU evaluator must stay behaviourally identical to
  `shaders/includes/solid/MaterialMixCore.glsl`: same partition formulas, same
  pin/`variationInfluence` handling, same height gate, same noise shaping and
  same strongest-four rule. `tests/material_mix_test.cpp` checks normalization
  and bounded contributions but not bit-exact GPU equality.
- `MaterialMixLibrary` is Vulkan-free and must remain so; the renderer consumes
  it through `src/render/gpu/resources/MaterialMixManager`.
- `MaterialGroup::id` / `TerrainGroupMixer::id` / `MaterialMixDefinition::id` are
  assigned on registration and are stable only within one build. Persisted
  configuration must look groups up by name.
- CPU fallbacks are deterministic: unknown brush → `Direct(brush)`, inactive
  mixer → assigned/primary material at weight 1, empty group → the pinned
  material.
- **Known edge deviation from GLSL:** when a `TerrainMix` evaluates to an empty
  contribution list or zero total weight, the CPU fallback uses
  `MaterialMixDefinition::fallbackMaterial` (`MaterialMixReference::primary`)
  before its own brush index, while `MaterialMixCore.glsl` uses
  `groups[0].primaryMaterial` before the brush index. The built-in library sets
  those equal; custom libraries should keep them equal until the two paths are
  aligned.
- Related: [../vegetation/API.md](../vegetation/API.md),
  [../math/API.md](../math/API.md), [../services/API.md](../services/API.md),
  [../vulkan/resources/API.md](../vulkan/resources/API.md),
  [../vulkan/ssbo/API.md](../vulkan/ssbo/API.md).

- `SurfaceEffectLabSetup` (`SurfaceEffectLabSetup.hpp`): `kBase = kSurfaceEffectLabMaterialBase`, `kColumns = 5`, `kRows = 6`, `kExtraSlots = 2`, `kSourceByColumn[5]`, `slotFor(column,row)`, `materialIndexForSlot(slot)`, `static configureLabMaterials(std::vector<MaterialProperties>&, std::vector<BrushImage>&)`, `static configureStacks(SurfaceEffectStore&)`.

## `TextureSetDocument` (`TextureSetDocument.hpp`) / `MixerSetDocument` (`MixerSetDocument.hpp`)

```cpp
class TextureSetDocument {
public:
    static constexpr int kFormatVersion = 1;
    static constexpr const char* kFormatIdentifier = "vulkan-textures";
    static constexpr const char* kExtension = ".vktextures";
    std::string name, description, engineVersion, sourcePath;
    int formatVersion = kFormatVersion;
    std::vector<SceneTextureTriple> textures;
    bool validate(std::string* error = nullptr) const;
    std::string serialize() const;
    bool deserialize(const std::string& json, std::string* error = nullptr);
    bool saveToFile(const std::string& path, std::string* error = nullptr) const;
    bool loadFromFile(const std::string& path, std::string* error = nullptr);
    static std::string resolvePath(const std::string& configured);
};

class MixerSetDocument {
public:
    static constexpr int kFormatVersion = 1;
    static constexpr const char* kFormatIdentifier = "vulkan-mixers";
    static constexpr const char* kExtension = ".vkmixers";
    std::string name, description, engineVersion, sourcePath;
    int formatVersion = kFormatVersion;
    std::vector<SceneMixerDesc> mixers;
    bool validate(std::string* error = nullptr) const;
    std::string serialize() const;
    bool deserialize(const std::string& json, std::string* error = nullptr);
    bool saveToFile(const std::string& path, std::string* error = nullptr) const;
    bool loadFromFile(const std::string& path, std::string* error = nullptr);
    static std::string resolvePath(const std::string& configured);
};
```

`SceneMaterialTable` loads `assets/materials/scene.vktextures` and
`assets/materials/scene.vkmixers` once and caches the ordered vectors.


## SceneMaterialTable automotive range constants

```cpp
inline constexpr uint32_t kStudioMaterialBase = 287;   // 5 studio blocker slots
inline constexpr uint32_t kStudioMaterialCount = 5;
inline constexpr uint32_t kVehicleMaterialBase = 292;  // 256 dynamic vehicle slots
inline constexpr uint32_t kVehicleMaterialCount = 256;
inline constexpr uint32_t kAutomotiveMaterialBase = 287;
inline constexpr uint32_t kAutomotiveMaterialCount = 261;
inline constexpr uint32_t kAutomotiveMaterialLimit = 548;
```
`sceneMaterialProperties()` initializes studio slots 287..291 as smooth neutral automotive materials (floor/cyclorama/plinth/trim); `MyApp` raises the material table count to `kAutomotiveMaterialLimit` (548) and writes vehicle roles per stamped instance. The material SSBO stride stays 320 bytes: active automotive entries reuse the `videoBumpParams0..3` vec4 block in `MaterialManager::toGPU()` and `AutomotiveMaterialNamed.glsl` decodes it there.
