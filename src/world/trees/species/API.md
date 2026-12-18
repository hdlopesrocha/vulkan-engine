# `src/world/trees/species/` API

## Enums

- `TreeSpeciesId`: `CorkOak = 0`, `HolmOak`, `PedunculateOak`, `MaritimePine`,
  `StonePine`, `Cypress`, `Willow`, `Birch`, `Poplar`, `Olive`,
  `GenericBroadleaf`, `GenericConifer`, `GenericShrub`, `Count`;
  `kTreeSpeciesCount = Count`;
  `treeSpeciesName(id)`, `treeSpeciesLatinName(id)`.
- `TreeAgeStage`: `Sapling = 0`, `Young`, `Mature`, `Old`, `Ancient`, `Count`;
  `kTreeAgeStageCount = Count`; `treeAgeStageName(stage)`.

## Value types

- `TreeAgeProfile`: scalar multipliers/offsets
  `overallScale`, `trunkHeightScale`, `trunkRadiusScale`, `crownCenterScale`,
  `crownWidthScale`, `crownHeightScale`, `crownDepthScale`,
  `branchLengthScale`, `branchAngleScale`, `growthIterationScale`,
  `attractorCountScale`, `foliageDensityScale`, `foliageSizeScale`,
  `gravityScale`, `apicalDominanceScale`, `maxBranchOrderDelta` (`int`);
  defaulted equality. `interpolateTreeAgeProfile(a, b, t)` linearly interpolates
  every scalar field and rounds the order delta.
- `TrunkProfile`: `initialHeight` (0 = derive from crown), `initialRadius`,
  `taper`, `curvature`, `asymmetry`, `branchingHeight`, `irregularity`.
- `CrownProfile`: `shape`, `centerY`, `width`, `height`, `depth`, `flattening`,
  `asymmetryX`, `asymmetryZ`, `envelopeVariation`, `densityDistribution`,
  `shellThickness`, `attractorCount`.
- `BranchingProfile`: `maxBranchOrder` (0 = unlimited), `branchingFrequency`,
  `branchAngleDeg`, `branchAngleVariationDeg`, `branchCurvature`,
  `branchLengthScale`, `branchLengthVariation`, `apicalDominance`,
  `lateralBranching`, `orderDistributionBias`, `splitProbability`.
- `ThicknessProfile`: `taperFunction`, `rootRadius`, `minimumRadius`, `taper`,
  `taperRate`, `pipeExponent`, `branchOrderRadiusScale[8]`,
  `radiusVariation`.
- `VariationProfile`: `seed`, `individualVariation`, `crownVariation`,
  `branchVariation`, `foliageVariation`.
- `TreeSpeciesProfile`: `id`; the trunk/crown/branching/thickness blocks; a
  `TreeGrowthParameters growth` block
  (`strategy`, influence/kill/segment/upward authoring defaults, direction,
  speciesDirection, attractor/directional/speciesDirection weights, gravity,
  phototropism, competitionWeight, environmentalSensitivity); a complete
  `FoliageParameters foliage`; `VariationProfile variation`;
  `std::array<TreeAgeProfile, kTreeAgeStageCount> ages`. Defaulted equality.

## Registry

`class TreeSpeciesRegistry` (`TreeSpeciesRegistry.hpp`):
- `static const TreeSpeciesProfile& profile(TreeSpeciesId id)` — immutable
  built-in profile; out-of-range ids fall back to Generic Broadleaf.
- `static std::span<const TreeSpeciesProfile> profiles()` — all profiles in id
  order.
- `static bool contains(TreeSpeciesId id)` — valid-id check.

## Parameter applicators (`TreeSpeciesPresets.hpp/.cpp`)

- `void applyTreeAgeProfile(const TreeAgeProfile& age, TreeParameters& params)`
  — applies scalar morphology changes in place with finite/positive bounds.
- `void applyTreeSpeciesProfile(const TreeSpeciesProfile& profile,
  TreeAgeStage ageStage, TreeParameters& params)` — copies all profile blocks
  into `params`, applies the age stage and applies deterministic variation
  using `profile.variation.seed`; never mutates `profile`.
- `void applyTreeSpeciesAge(const TreeSpeciesProfile& profile, float age,
  TreeParameters& params)` — interpolates `age` in [0, 4] (Sapling..Ancient)
  and applies it to an existing snapshot.
- `TreeParameters treeSpeciesParameters(TreeSpeciesId id, TreeAgeStage stage,
  int seed = 42)` — complete instance snapshot with deterministic variation.
- `TreeParameters treeSpeciesParameters(TreeSpeciesId id, float age,
  int seed = 42)` — continuous-age variant.

## Contracts

- Profiles are immutable registry data; per-instance overrides edit only the
  returned `TreeParameters` copy.
- Variation uses explicit SplitMix64-derived deterministic streams from the
  supplied seed; identical `(id, stage/age, seed)` snapshots are bit-identical.
- Applying a stage changes generation parameters (trunk, crown, branch/foliage/
  growth scales and branch-order delta), not a post-generation uniform mesh
  scale.
- `FoliageParameters` supplies species foliage architecture/distribution and
  palette; existing `TreeGenus`/`TreeFamily` atlas selection stays in the
  rendering layer and `foliage::foliageFamilyForSpecies(id)` provides the
  default atlas family mapping.
