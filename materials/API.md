# `materials/` API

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
| `noiseLayer` | `uint32_t` | `0` | Slice of the precomputed noise array (see `services/NoiseTextureLibrary`). |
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
MaterialMixDefinition& mixDefinition(uint32_t id);
const MaterialMixDefinition& mixDefinition(uint32_t id) const;
TextureMaterialMixer& textureMixer(uint32_t id);
const TextureMaterialMixer& textureMixer(uint32_t id) const;

[[nodiscard]] int findGroup(std::string_view name) const;
[[nodiscard]] int findTerrainMixer(std::string_view name) const;
[[nodiscard]] int findMixDefinition(std::string_view name) const;
[[nodiscard]] int findTextureMixer(std::string_view name) const;

[[nodiscard]] size_t groupCount() const;
[[nodiscard]] size_t terrainMixerCount() const;
[[nodiscard]] size_t mixDefinitionCount() const;
[[nodiscard]] size_t textureMixerCount() const;
static constexpr uint32_t kMaxTextureMixers = 128;

void resizeBrushes(size_t count);
[[nodiscard]] size_t brushCount() const;

void setBrushGroup(uint32_t brush, uint32_t groupId, uint32_t primaryMaterial);
void setBrushMix(uint32_t brush, uint32_t definitionId);
void setBrushTextureMix(uint32_t brush, uint32_t mixerId, uint32_t primaryMaterial);
void setBrushDirect(uint32_t brush, uint32_t material);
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
- `group`/`terrainMixer`/`mixDefinition` throw `std::out_of_range` for an
  unknown id. `findGroup`, `findTerrainMixer` and `findMixDefinition` return
  `-1` when the name is absent.
- `resizeBrushes` is grow-only; new entries become
  `MaterialMixReference::direct(i)`, existing entries are untouched.
  `setBrushGroup` / `setBrushMix` / `setBrushDirect` resize on demand.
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
  `vegetation/`.
- Sampling is in world space and uses the same triplanar projection as
  `MixNoise.glsl` (`xz` for a top surface, `zy` / `xy` for vertical faces), so
  the CPU distribution and the rendered surface use the same masks.
- Private helpers (`shapedNoise`, `partition`, `accumulate`, `evaluateGroup`)
  hold the noise shaping, partition, strongest-four selection and level-1
  accumulation; they are implementation details.

## Contracts

- **One type per header:** most types follow it. `MaterialMixReference.hpp`
  declares both `MaterialMixMode` and `MaterialMixReference`, and
  `MaterialMixEvaluator.hpp` declares `MaterialMixContributionCpu`,
  `MaterialMixSampleCpu` and `MaterialMixEvaluator`; those headers are pending a
  split under [`../docs/coding-rules.md`](../docs/coding-rules.md). Include the
  owning header, not an umbrella.
- The CPU evaluator must stay behaviourally identical to
  `shaders/includes/solid/MaterialMixCore.glsl`: same partition formulas, same
  pin/`variationInfluence` handling, same height gate, same noise shaping and
  same strongest-four rule. `tests/material_mix_test.cpp` checks normalization
  and bounded contributions but not bit-exact GPU equality.
- `MaterialMixLibrary` is Vulkan-free and must remain so; the renderer consumes
  it through `vulkan/resources/MaterialMixManager`.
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
