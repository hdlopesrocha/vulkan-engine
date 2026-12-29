# `src/world/vegetation/` API

Signature-level reference for material-driven vegetation distribution and
forest configuration. Every type lives in the header named after it; include the
owning header directly (there is no umbrella). The folder is Vulkan-free and
uses GLM headers plus the CPU material-mixing library.

## Enums

### `VegetationType` (`VegetationType.hpp`)

Vegetation kinds consumed by the rules and the spawner.

| Value | Numeric | Label |
|---|---|---|
| `Grass` | `0` | `"Grass"` |
| `WildGrass` | `1` | `"Wild Grass"` |
| `GroundPlant` | `2` | `"Ground Plant"` |
| `Bush` | `3` | `"Bush"` |
| `Fern` | `4` | `"Fern"` |
| `Tree` | `5` | `"Tree"` |
| `Moss` | `6` | `"Moss"` |
| `Count` | `7` | — |

```cpp
enum class VegetationType : uint32_t { /* ... */ };

```

## Structs

### `VegetationRule` (`VegetationRule.hpp`)

One configurable material-to-vegetation rule.

| Field | Type | Default | Meaning |
|---|---|---|---|
| `type` | `VegetationType` | `Grass` | Density lane / spawner kind. |
| `species` | `std::string` | empty | Species or catalogue key; empty = type default. |
| `density` | `float` | `0.0f` | Relative density at full material contribution; `0` disables the rule. |
| `minContribution` | `float` | `0.03f` | Smoothstep lower edge on the group contribution. |
| `transitionSharpness` | `float` | `1.0f` | Curve exponent: `1` linear, `>1` needs dominance, `<1` survives small mixes. |
| `minSlope` | `float` | `0.0f` | Minimum surface normal Y. |
| `maxSlope` | `float` | `1.0f` | Maximum surface normal Y. |
| `minHeight` | `float` | `-1.0e9f` | World-height lower gate in metres. |
| `maxHeight` | `float` | `1.0e9f` | World-height upper gate in metres. |
| `tint` | `glm::vec3` | `(1, 1, 1)` | Linear tint blended into spawned vegetation. |
| `colourInfluence` | `float` | `0.35f` | How strongly the terrain albedo drives vegetation colour. |

### `ForestSpecies` (`ForestSpecies.hpp`)

One species entry of a forest configuration.

| Field | Type | Default | Meaning |
|---|---|---|---|
| `name` | `std::string` | empty | Display/catalogue name. |
| `family` | `int` | `0` | Tree catalogue key (`treebiome::Family` value stored as `int`). |
| `proportion` | `float` | `1.0f` | Relative selection proportion; `speciesTotal()` sums the clamped values. |
| `scaleMultiplier` | `float` | `1.0f` | Multiplies the configuration scale range for this species (read by the CPU tree placement). |
| `spacingMultiplier` | `float` | `1.0f` | Species-specific spacing multiplier (read by the CPU tree placement; `1` = configuration value). |

### `ForestConfiguration` (`ForestConfiguration.hpp` / `.cpp`)

Adjustable forest archetype attached to a Material Group.

| Field | Type | Default | Meaning |
|---|---|---|---|
| `name` | `std::string` | empty | Archetype name. |
| `treeDensity` | `float` | `0.5f` | Trees per unit area relative to the group's vegetation density. |
| `minSpacing` | `float` | `6.0f` | Minimum tree spacing in metres. |
| `maxSpacing` | `float` | `22.0f` | Maximum spacing in metres; sets the grove feature size in `treeCandidateAccepted`. |
| `clustering` | `float` | `0.5f` | `0` uniform scatter, `1` strong clustering. |
| `canopyCoverage` | `float` | `0.5f` | Returned as `Sample::canopyCoverage`; scales canopy attenuation. |
| `scaleMin` | `float` | `0.8f` | Minimum tree scale (CPU placement). |
| `scaleMax` | `float` | `1.3f` | Maximum tree scale (CPU placement). |
| `rotationVariation` | `float` | `1.0f` | Yaw variation multiplier `[0, 1]` applied by the CPU tree placement. |
| `bushDensity` | `float` | `0.5f` | Understory bush multiplier. |
| `groundDensity` | `float` | `0.7f` | Ground-cover multiplier. |
| `grassDensity` | `float` | `0.4f` | Grass multiplier. |
| `forestFloorCoverage` | `float` | `0.8f` | Forest-floor coverage fraction; scales the ground-cover lane in `sample`. |
| `canopyAttenuation` | `float` | `0.6f` | How strongly canopy coverage suppresses grass/ground density `[0, 1]`. |
| `clearingChance` | `float` | `0.15f` | Rejection probability inside a low-potential clearing cell; `0` = no clearings. |
| `clearingScale` | `float` | `0.004f` | Clearing noise frequency in `1 / metres`. |
| `minNormalY` | `float` | `0.60f` | Terrain orientation gate read by the CPU tree placement. |
| `maxHeight` | `float` | `1.0e9f` | Authored maximum world height for tree placement. |
| `species` | `std::vector<ForestSpecies>` | empty | Species list. |

```cpp
[[nodiscard]] float speciesTotal() const;
// Sum of max(proportion, 0) over species; 0 for an empty/zero list.

[[nodiscard]] int speciesFor(float pick) const;
// Deterministic species index for a normalized [0,1) pick; -1 for an empty
// or zero-proportion list. The final entry catches rounding at pick == 1.
```

### `MaterialVegetationRules` (`MaterialVegetationRules.hpp`)

Vegetation compatibility of one Material Group.

| Field | Type | Default | Meaning |
|---|---|---|---|
| `group` | `uint32_t` | `0` | `MaterialMixLibrary` group id. |
| `rules` | `std::vector<VegetationRule>` | empty | Per-type rules for this group. |
| `forest` | `ForestConfiguration` | defaults | Forest block selected when a `Tree` rule is active. The header also allows it to describe understory balance for a non-tree group, but the current `sample` does not select it without a `Tree` rule. |
| `grassScale` | `float` | `1.0f` | Overall grass multiplier after the rules (`0` disables). |
| `bushScale` | `float` | `1.0f` | Overall bush multiplier. |
| `groundScale` | `float` | `1.0f` | Overall ground-cover multiplier. |
| `treeScale` | `float` | `1.0f` | Overall tree multiplier. |
| `tint` | `glm::vec3` | `(1, 1, 1)` | Group-level tint multiplied into every spawned type. |

> The header declares `grassScale` / `bushScale` / `groundScale` / `treeScale`;
> `VegetationDistribution::sample` currently applies the rule density and the
> forest density multipliers, and does not read these four group multipliers.
> They are authored data for the spawner/UI path.

### `VegetationSample` (`VegetationSample.hpp`)

```cpp
struct VegetationSample {
    glm::vec4 density = glm::vec4(0.0f); // x grass, y bush, z ground, w trees
    float canopyCoverage = 0.0f;
    VegetationType dominantType = VegetationType::Grass;
    glm::vec3 tint = glm::vec3(1.0f);
    const ForestConfiguration* forest = nullptr;
};
```

Plain result record; the forest pointer borrows the owning distribution's
configuration (see contracts).

## Phase 10 ecosystem coupling

`app::buildVegetationSamples(..., const EcosystemField* ecosystemField = nullptr)`
is the only grass-placement API extension. The ecosystem field is read-only and
never owned by `src/world/vegetation/`; see
[`../ecosystem/API.md`](../ecosystem/API.md) and
[`docs/specs/advanced-ecosystems-emergent-biomes.md`](../../../docs/specs/advanced-ecosystems-emergent-biomes.md).
## Classes

### `VegetationDistribution` (`VegetationDistribution.hpp` / `.cpp`)

Pure CPU evaluator mapping a `MaterialMixSampleCpu` to per-type densities,
tint, dominant type and the governing forest.

```cpp
VegetationDistribution() = default;
explicit VegetationDistribution(std::vector<MaterialVegetationRules> rules);

void setRules(std::vector<MaterialVegetationRules> rules);
[[nodiscard]] const std::vector<MaterialVegetationRules>& rules() const;
[[nodiscard]] const MaterialVegetationRules* rulesForGroup(uint32_t group) const;

[[nodiscard]] VegetationSample sample(const MaterialMixSampleCpu& mix,
                            const glm::vec3& position,
                            const glm::vec3& normal) const;

[[nodiscard]] bool treeCandidateAccepted(const glm::vec3& position,
                                         const ForestConfiguration& forest,
                                         uint32_t seed) const;
```

Behaviour:

- `setRules` rebuilds the group-id → rule-index lookup (`groupToRule_`, `-1` =
  no rules). Later rules for the same group id overwrite the earlier lookup;
  ids are not required to be contiguous.
- `rulesForGroup` returns `nullptr` when the group has no rules.
- `sample` skips contributions with `group < 0` or no rule; per rule it applies
  `smoothstep(minContribution, 1, weight) ^ transitionSharpness`, a slope gate
  on `normal.y` and a height gate, adds to the lane for its type, blends the
  tint, and keeps the strongest tree contribution's forest. `Tree` sets
  `density.w`; `Grass`/`WildGrass` set `density.x`; `Bush` sets `density.y`;
  `GroundPlant`/`Fern`/`Moss` set `density.z`.
- When a forest is selected, `sample` multiplies all four lanes by the forest
  densities, then attenuates grass by `1 - canopyAttenuation * canopyCoverage`
  and ground cover by `1 - 0.5 * canopyAttenuation * canopyCoverage`.
  `density` is clamped to `[0, 1]`; the tint is normalized by the accumulated
  colour weight (default white when no rule contributes).
- `dominantType` is the largest lane (ties prefer Tree → Bush →
  GroundPlant → Grass).
- `treeCandidateAccepted` hashes the world position and seed into placement
  noise: it rejects below the clustering threshold and, when
  `clearingChance > 0`, below the clearing threshold. It is deterministic and
  does not perform spacing/collision checks.

### `MaterialVegetationContext` (`MaterialVegetationContext.hpp` / `.cpp`)

Binds the evaluator, the distribution and one deterministic seed.

```cpp
MaterialVegetationContext(const MaterialMixEvaluator& evaluator,
                          const VegetationDistribution& distribution,
                          uint32_t seed = 1337u);

[[nodiscard]] VegetationSample sampleAt(
    uint32_t brush, const glm::vec3& position, const glm::vec3& normal) const;

[[nodiscard]] bool treeCandidateAccepted(
    const glm::vec3& position, const ForestConfiguration& forest) const;
// inline: distribution_.treeCandidateAccepted(position, forest, seed_);

[[nodiscard]] uint32_t seed() const;
```

`sampleAt` evaluates the material mix for `brush` and forwards the sample to
the distribution. Both constructor references must outlive the context.

## Free functions

`ForestConfiguration` starting points (`ForestConfiguration.hpp` / `.cpp`).
They are editable starting points, not fixed presets.

```cpp
ForestConfiguration sparseForestConfiguration();
ForestConfiguration mediumForestConfiguration();
ForestConfiguration denseForestConfiguration();
ForestConfiguration veryDenseForestConfiguration();
```

All four share the species mix Cork Oak (`family 0`, 0.45), Eucalyptus
(`1`, 0.35) and Pine (`2`, 0.20, spacing ×0.9) and differ in density, spacing,
clustering, canopy, understory and clearing parameters. `veryDense` also widens
the scale range to `0.9..1.4`.

## Contracts

- `VegetationSample::forest` points into the distribution's
  `rules_` vector. It is invalidated by `setRules()` and by destroying the
  distribution; callers must not cache it.
- `MaterialVegetationContext` and `MaterialMixEvaluator` hold references, not
  copies. The evaluator, distribution and (inside the evaluator) material
  library + noise field must all outlive them.
- The sample's density lanes are bounded and independently accumulated, not a
  normalized partition. Do not assume `x + y + z + w == 1`.
- Group ids refer to `MaterialMixLibrary::addGroup` ids. The built-in rules find
  groups by name and store ids, so renaming/removing a group drops its rules
  rather than pointing at a different material (see
  [`../scenes/API.md`](../scenes/API.md)).
- `maxSpacing`, `forestFloorCoverage`, `maxHeight` and the group scale
  multipliers are consumed by the current distribution/placement paths (see
  `VegetationDistribution::sample`, `treeCandidateAccepted` and
  `src/world/trees/TreeImpostor`). `rotationVariation`, the species multipliers,
  `minSpacing`, `scaleMin`/`scaleMax` and `minNormalY` are also consumed.
- Related: [../materials/API.md](../materials/API.md),
  [../math/API.md](../math/API.md), [../tests/README.md](../tests/README.md).
