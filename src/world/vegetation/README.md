# `src/world/vegetation/`

Material-driven vegetation distribution for terrain vegetation: it turns the
two-level material mix into per-type densities (grass, bush, ground cover,
trees), a tint and the `ForestConfiguration` that governs tree placement. It is
a pure CPU library and the second consumer of
[`../materials/MaterialMixEvaluator.hpp`](../materials/README.md) (the terrain
shader is the first), so vegetation follows the mixed surface rather than only
the dominant brush index.

Rules are **data keyed by Material Group id**, not code: nothing in this folder
knows a material or species name. New materials, groups or vegetation kinds are
described through `MaterialVegetationRules` / `VegetationRule`, and the
spawner only needs to understand the `VegetationType` value.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `VegetationType.hpp` | `VegetationType` enum (`Grass`, `WildGrass`, `GroundPlant`, `Bush`, `Fern`, `Tree`, `Moss`, `Count`). |
| `VegetationRule.hpp` | One configurable material-to-vegetation rule: type, species key, density, `minContribution`, `transitionSharpness`, slope/height gates, tint and `colourInfluence`. |
| `ForestSpecies.hpp` | One species entry of a forest: name, `family` (tree catalogue key stored as `int`), `proportion`, `scaleMultiplier`, `spacingMultiplier`. |
| `ForestConfiguration.hpp` / `.cpp` | Adjustable forest archetype: density/spacing/clustering/canopy, scale and rotation variation, understory and grass densities, forest-floor coverage, canopy attenuation, clearings, normal gate, species list, `speciesTotal()`/`speciesFor()` and four starting-point factories. |
| `MaterialVegetationRules.hpp` | Compatibility block for one group: `group` id, `rules`, `forest`, per-type scale multipliers and a group `tint`. |
| `VegetationSample.hpp` | One material-driven result: `{grass, bush, ground, tree}` densities, canopy, dominant type, tint and the selected forest configuration pointer. |
| `VegetationDistribution.hpp` / `.cpp` | Rule lookup by group id, `VegetationSample` conversion from `MaterialMixSampleCpu`, dominant type/tint/forest selection, and the deterministic tree-candidate gate. |
| `MaterialVegetationContext.hpp` / `.cpp` | Convenience bundle of `MaterialMixEvaluator` + `VegetationDistribution` + seed; `sampleAt()` and `treeCandidateAccepted()` in one object. |

## Data flow

```
Vertex::brushIndex
      │
      ▼
MaterialMixEvaluator::evaluate(brush, pos, normal)      (src/geometry/materials/)
  ├─ Direct / Group / TerrainMix noise hierarchy
  └─ TextureMix: authored material weights, position-independent
      │  MaterialMixSampleCpu { material, group, weight, scale } × 1..4
      ▼
VegetationDistribution::sample(mix, pos, normal)
      │  per contribution: rulesForGroup(group)
      │  rule density × smoothstep(contribution) ^ transitionSharpness
      │  × slope gate × height gate
      ├─► density.x  grass (Grass/WildGrass)
      ├─► density.y  bush
      ├─► density.z  ground cover (GroundPlant/Fern/Moss)
      ├─► density.w  trees
      ├─► forest     strongest tree-bearing group's configuration
      ├─► tint       contribution-weighted rule/group tint
      └─► dominantType / canopyCoverage
      ▼
GPU placement (VegetationPlacement.comp) consumes the mixed group density; the
CPU tree placement (TreeImpostor) consumes the rule-shaped Sample and the
returned forest.
```

`VegetationDistribution::sample` does **not** re-evaluate the material mix; it
consumes the already evaluated `MaterialMixSampleCpu`. The live CPU placement
path samples it per node/chunk, not per pixel. The GPU placement shader
evaluates the same blended Material Group densities through
`shaders/includes/solid/MaterialMixCore.glsl`; the per-type rule curves,
forest archetypes and species selection in this folder are the CPU-side layer
on top of that shared density.

## Rules

Each `VegetationRule` is authored data:

- `type` selects which density lane it feeds (grass/bush/ground/tree).
- `density` is the relative density at full material contribution; `0`
  disables the rule.
- `minContribution` is the smoothstep lower edge on the group's contribution;
  `transitionSharpness` shapes the curve (`1` linear, `>1` needs a dominant
  material, `<1` survives small mixes).
- `minSlope`/`maxSlope` gate the surface normal's Y component, and
  `minHeight`/`maxHeight` gate world height.
- `tint` and `colourInfluence` feed the blended vegetation tint.

`MaterialVegetationRules` adds the group id, the optional `ForestConfiguration`
(selected only when a `Tree` rule is active), the overall
`grassScale`/`bushScale`/`groundScale`/`treeScale` multipliers and a group
`tint`. The group `tint` is applied by `sample`; the four scale multipliers are
authored data for the spawner/UI path and are **not** read by the current
`sample` implementation. The header also suggests using `forest` for understory
balance on a non-tree group, but the current `sample` only selects it on a
`Tree` rule.

## Forest configuration

`ForestConfiguration` is the adjustable block attached to a group, typically
Forest Floor / Leaves / Soil / Grass. It contains `treeDensity`,
`minSpacing`/`maxSpacing`, `clustering`, `canopyCoverage`, `scaleMin`/`scaleMax`,
`rotationVariation`, `bushDensity`/`groundDensity`/`grassDensity`,
`forestFloorCoverage`, `canopyAttenuation`, `clearingChance`/`clearingScale`,
`minNormalY`, `maxHeight` and a `species` list (`name`, `family`,
`proportion`, `scaleMultiplier`, `spacingMultiplier`).

`sparseForestConfiguration()`, `mediumForestConfiguration()`,
`denseForestConfiguration()` and `veryDenseForestConfiguration()` are
starting-point archetypes, not fixed presets: every field is editable. They are
density-ordered (sparse keeps the largest spacing and exposes the most grass;
very dense has the smallest spacing and the strongest canopy attenuation).

Current consumers read a subset of the block:

| Consumer | Fields |
|---|---|
| `VegetationDistribution::sample` | `treeDensity`, `bushDensity`, `groundDensity`, `grassDensity`, `canopyCoverage`, `canopyAttenuation` |
| `VegetationDistribution::treeCandidateAccepted` | `clustering`, `maxSpacing` (grove feature size), `clearingChance`, `clearingScale` |
| CPU tree placement (`src/world/trees/TreeImpostor`) | `treeDensity`, `minSpacing`, `scaleMin`, `scaleMax`, `rotationVariation`, `minNormalY`, `maxHeight`; species via `speciesFor()` including `proportion`, `family`, `scaleMultiplier` and `spacingMultiplier` |

`forestFloorCoverage` scales the forest-floor ground-cover lane in `sample()`
(coverage fraction). `MaterialVegetationRules::grassScale/bushScale/
groundScale/treeScale` are applied per kind inside the rule loop.

## Headless controls

- `VULKAN_FOREST_DENSITY=sparse|medium|dense|verydense` replaces the forest
  configuration of every tree-bearing group with that archetype.
- `VULKAN_FOREST_SEED=<uint>` sets the clearing/clustering seed (default 1337).
- `VULKAN_MATERIAL_MIX=0` collapses the terrain mix (useful when isolating
  whether a placement change comes from the material blend or the rules).

## Invariants

- **No hardcoded material relationships.** Rules are looked up by `group` id
  (`groupToRule_`); `MaterialVegetationRules` can be replaced at runtime with
  `setRules()`. New vegetation kinds require a rule entry and a spawner that
  understands the type, not a change here.
- **Densities are bounded, not normalized.** `sample` accumulates contribution
  × rule density × gates and clamps `density` to `[0, 1]`; the four lanes are
  independent (a material can grow grass and some trees).
- **Canopy suppression is asymmetric.** When a tree-bearing group wins, the
  returned `forest` scales all four lanes by its densities, then the canopy
  attenuation multiplies grass by `1 - attenuation` and ground cover by
  `1 - attenuation * 0.5`, so shade-tolerant ground cover survives under a
  denser canopy. Bush density is not attenuated.
- **Deterministic placement gate.** `treeCandidateAccepted(position, forest,
  seed)` depends only on world position, the seed and the configuration
  (`clustering`, `clearingChance`, `clearingScale`); repeated calls return the
  same result. It does **not** run spacing/collision checks or species
  selection — that remains the placement caller's job.
- **Single seed source.** `MaterialVegetationContext` stores the seed (default
  `1337`) and passes it to every sample/gate; `sampleAt` uses the bound
  evaluator and distribution. Both references must outlive the context.
- **Pointer lifetime.** `VegetationSample::forest` points into the
  distribution's own `rules_` storage. It stays valid only until the next
  `setRules()` or the distribution's destruction; callers must not store it
  across either.
- **Pure CPU, no GPU work.** The folder includes no Vulkan headers; the GPU
  placement path is the shader include, not this library.

## Built-in configuration

[`../scenes/SceneVegetationRules.hpp`](../scenes/README.md) authors the default
rule table for the built-in Material Groups: rules for Grass, Ground Grass,
Forest Floor, Leaves, Soil, Rock, Moss, Sand, Mud and Gravel (Snow, Paving and
Canyon Rock have no vegetation rules). It finds groups by name and stores their
ids, and returns the four forest archetypes. The companion
[`../scenes/SceneMaterialGroups.hpp`](../scenes/README.md) builds the matching
`MaterialMixLibrary`. Scene-level details are documented in
[`../scenes/README.md`](../scenes/README.md).

## Phase 10 ecosystem coupling

When the optional Phase 10 `EcosystemField` is shared with the live grass
placement path (`app::buildVegetationSamples` optional last parameter), each
candidate multiplies its existing Phase 3/8 environmental density by the
ecosystem ground-cover `placementMultiplier` (or `density` when no Phase 3
field is active), uses the ecosystem seed/world-space placement hash, and uses
the ecosystem ground-cover gate for clump/spatial weighting and
`bucket.densities`. The existing material/rule sampling, SDF grass primitive,
clump field, scoped/full rebuild equality and default legacy path are unchanged
when the pointer is null.
## Cross-links

- Material evaluation: [`../materials/README.md`](../materials/README.md)
- Noise mirror used for the same masks: [`../math/NoiseFieldCpu.hpp`](../math/README.md)
- GPU noise: [`../services/NoiseTextureLibrary.hpp`](../services/README.md)
- GPU placement shader: `../shaders/computation/vegetation/VegetationPlacement.comp`
  and `../shaders/includes/solid/MaterialMixCore.glsl`
- CPU tree placement consumer: [`../utils/README.md`](../utils/README.md)
  (`TreeImpostor`), [`../scenes/README.md`](../scenes/README.md) (`GlobalTrees`,
  `BiomeForestBuilder`)
- Tests: [`../tests/README.md`](../tests/README.md) (`material_mix_test.cpp`)
- Design note: [`../docs/specs/material_mixing.md`](../docs/specs/material_mixing.md)
- Organisation rules: [`../docs/specs/coding-rules.md`](../docs/specs/coding-rules.md)
