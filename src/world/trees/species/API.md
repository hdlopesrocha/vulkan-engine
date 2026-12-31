# `src/world/trees/species/` API

## Enums and names

- `TreeSpeciesId`: historical values preserved exactly:
  `CorkOak = 0`, `HolmOak = 1`, `PedunculateOak = 2`, `MaritimePine = 3`,
  `StonePine = 4`, `Cypress = 5`, `Willow = 6`, `Birch = 7`, `Poplar = 8`,
  `Olive = 9`, `GenericBroadleaf = 10`, `GenericConifer = 11`,
  `GenericShrub = 12`; appended botanical species:
  `StrawberryTree = 13`, `PortugueseOak = 14`, `Chestnut = 15`,
  `Carob = 16`, `Almond = 17`, `Fig = 18`, `Eucalyptus = 19`, `Beech = 20`,
  `Ash = 21`, `Sycamore = 22`, `Linden = 23`; Madeira/tropical:
  `Banana = 24`, `CanaryLaurel = 25`, `MadeiraMahogany = 26`,
  `MadeiraTil = 27`, `MadeiraHeather = 28`, `MadeiraJuniper = 29`, `Count`.
  Compatibility aliases: `EnglishOak = PedunculateOak`,
  `WhiteWillow = Willow`, `SilverBirch = Birch`, `BlackPoplar = Poplar`.
  `kTreeSpeciesCount = Count` (30), `kBotanicalSpeciesCount = 27`;
  `treeSpeciesName(id)`, `treeSpeciesLatinName(id)`, `treeSpeciesSlug(id)`.
- `TreeAgeStage`: `Sapling = 0`, `Young`, `Mature`, `Old`, `Ancient`, `Count`;
  `kTreeAgeStageCount`; `treeAgeStageName(stage)`.
- `BarkType`: `Smooth = 0`, `Fissured`, `Cork`, `Peeling`, `ScalyPlates`,
  `Twisted`, `Fibrous`, `Count`; `barkTypeName(type)`.
- `RootArchitecture`: `Taproot = 0`, `Heart`, `Lateral`, `Surface`, `Buttress`,
  `Fibrous`, `Count`; `rootArchitectureName(architecture)`.
- `RootMode`: `UndergroundOnly = 0`, `VisibleOnly`, `Both`, `Count`;
  `rootModeName(mode)`.

## Value types

- `BotanicalProfile`: `family`, `genus`, `habit`, `evergreen`,
  `matureHeightMin`, `matureHeightMax`, `lifespanYears`, `colourfulAutumn`,
  `autumnColor`, `edibleFruit`, `windPollinated`, `notes`.
- `BarkProfile`: `type`, `primaryColor`, `secondaryColor`, `roughness`,
  `fissureDepth`, `fissureFrequency`, `plateScale`, `corkThickness`,
  `peeling`, `twist`, `knotTendency`, `materialBase`; defaulted equality.
- `RootProfile`: `enabled`, `architecture`, `mode`, `depth`, `spread`,
  `density`, `primaryCount`, `secondaryDensity`, `fineDensity`,
  `surfaceExposure`, `buttressFlare`, `buttressHeight`, `radiusScale`,
  `twist`, `downwardBias`.
- `BotanicalFeatureProfile`: `flowersEnabled`, `fruitsEnabled`, `flowerType`,
  `fruitType`, `flowerColor`, `fruitColor`, `flowerSize`, `fruitSize`,
  `flowerDensity`, `fruitDensity`, `clusterRadius`, `heightFraction`,
  `maxFeatures`, `flowerSeason`, `fruitSeason`, `matureAgeStage`,
  `fruitPersists`, `dioecious`, `female`.
- `TreeAgeProfile`: existing scalar fields `overallScale`, `trunkHeightScale`,
  `trunkRadiusScale`, `crownCenterScale`, `crownWidthScale`,
  `crownHeightScale`, `crownDepthScale`, `branchLengthScale`,
  `branchAngleScale`, `growthIterationScale`, `attractorCountScale`,
  `foliageDensityScale`, `foliageSizeScale`, `gravityScale`,
  `apicalDominanceScale`, `maxBranchOrderDelta`; botanical progression
  `trunkFlareScale`, `barkRugosityScale`, `rootExposureScale`,
  `rootSpreadScale`, `rootDepthScale`, `deadBranchScale`,
  `brokenBranchScale`, `hollowScale`, `cavityScale`,
  `crownIrregularityScale`, `featureScale`, `branchTwistScale`,
  `foliageAgeShift`.
  `interpolateTreeAgeProfile(a, b, t)` linearly interpolates every field.
- `TrunkProfile`: existing trunk fields plus `baseFlare`, `flareHeight`,
  `twist`, `crossSectionIrregularity`, `buttressCount`, `deadBranchFraction`,
  `brokenBranchFraction`, `hollowFraction`, `cavityFraction`, `knotTendency`,
  `clusteredStems`.
- `CrownProfile`: `shape`, `centerY`, `width`, `height`, `depth`,
  `flattening`, `asymmetryX`, `asymmetryZ`, `envelopeVariation`,
  `densityDistribution`, `shellThickness`, `attractorCount`.
- `BranchingProfile`: `maxBranchOrder`, `branchingFrequency`, `branchAngleDeg`,
  `branchAngleVariationDeg`, `branchCurvature`, `branchLengthScale`,
  `branchLengthVariation`, `apicalDominance`, `lateralBranching`,
  `orderDistributionBias`, `splitProbability`.
- `ThicknessProfile`: `taperFunction`, `rootRadius`, `minimumRadius`, `taper`,
  `taperRate`, `pipeExponent`, `branchOrderRadiusScale[8]`,
  `radiusVariation`.
- `VariationProfile`: `seed`, `individualVariation`, `crownVariation`,
  `branchVariation`, `foliageVariation`, `rootVariation`, `barkVariation`,
  `damageVariation`, `featureVariation`.
- `TreeSpeciesProfile`: `id`, `botanical`, `trunk`, `bark`, `crown`,
  `branching`, `growth`, `thickness`, `roots`, `foliage`, `features`,
  `variation`, `std::array<TreeAgeProfile, kTreeAgeStageCount> ages`.

## Registry

`class TreeSpeciesRegistry`:
- `static const TreeSpeciesProfile& profile(TreeSpeciesId id)` — immutable
  built-in profile; out-of-range ids fall back to Generic Broadleaf.
- `static std::span<const TreeSpeciesProfile> profiles()` — all 30 profiles in
  id order.
- `static bool contains(TreeSpeciesId id)` — valid-id check.

## Applicators (`TreeSpeciesPresets.hpp/.cpp`)

- `void applyTreeAgeProfile(const TreeAgeProfile& age, TreeParameters& params)`
  — applies scalar and botanical age progression fields with finite bounds.
- `void applyTreeSpeciesProfile(const TreeSpeciesProfile& profile,
  TreeAgeStage ageStage, TreeParameters& params)` — copies all profile blocks
  (including bark/roots/features/foliage), assigns
  `BotanicalMaterialCatalog::defaultBinding(profile.id)` into
  `params.materials`, applies the bark profile's twist morphology once via
  `BotanicalBarkMaterial::applyMorphologyToTreeParameters(profile.bark, params)`
  (the authoritative trunk knot assignment is preserved), then applies the stage
  and deterministic profile-seed variation; never mutates the profile.
- `void applyTreeSpeciesAge(const TreeSpeciesProfile& profile, float age,
  TreeParameters& params)` — interpolates `age` in [0,4] and applies to a
  snapshot.
- `void applyTreeSpeciesVariation(const TreeSpeciesProfile& profile,
  TreeParameters& params, int seed, float intensity = 1.0f)` — deterministic
  variation over trunk, crown, branches, foliage, roots, bark, damage and
  features.
- `TreeParameters treeSpeciesParameters(TreeSpeciesId id, TreeAgeStage stage,
  int seed = 42)` — stage snapshot with validation/sanitize.
- `TreeParameters treeSpecimenParameters(TreeSpeciesId id, TreeAgeStage stage,
  int seed = 42, TreeSeason season = TreeSeason::Summer,
  float variationIntensity = 1.0f)` — deterministic seasonal/seed specimen.
- `TreeParameters treeSpeciesParameters(TreeSpeciesId id, float age,
  int seed = 42)` — continuous-age variant.

## Contracts

- Profiles are immutable registry data; per-instance overrides edit only the
  returned `TreeParameters` copy.
- Variation uses explicit SplitMix64-derived deterministic streams from the
  seed; identical `(id, stage/age, seed, season, intensity)` snapshots are
  bit-identical; different seeds vary trunk curvature/thickness, crown
  dimensions/asymmetry, branching, foliage, bark, roots and damage within
  clamped ranges.
- Applying an age stage changes actual generation and feature inputs (flare,
  bark, roots, deadwood, hollow/cavity, crown irregularity, feature scale,
  foliage age tone), not a post-generation uniform mesh scale.
- Legacy paper/Cork presets remain unchanged and branch-only; profiles are
  applied into snapshots only. `FoliageTreeFamily.hpp` maps species to the
  existing leaf-atlas families.
