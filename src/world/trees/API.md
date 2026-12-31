# `tree/` API

Procedural tree generation and octree integration: crown sampling, space-colonization growth, foliage-cluster placement, whole-tree SDF packing and branch-only octree stamping, plus the paper/cork-oak presets.

Every public type lives in its own header (the one-type-per-header rule in
[`../../docs/specs/coding-rules.md`](../../docs/specs/coding-rules.md)); include the owning
header directly rather than an umbrella. `TreePresets.hpp` owns `TreePreset`
plus its preset free functions.

## Classes

### `AttractorField` (`AttractorField.hpp/.cpp`)

Point cloud that steers tree growth in the generator's normalized space (root at origin, +Y up). Legacy Volume/Shell parameters retain the original rejection-sampling path; extended parameters route through the modular distribution/noise/mask/density pipeline.
- `std::vector<Attractor> points` — accepted crown samples.
- `Stats lastStats` — `{ int requested, candidates, accepted, rejectedByMask, rejectedByDensity, rejectedBySeparation, clusters; float densityMean; }` reporting actual counts of the last `populate()`.
- `void clear()` — clears points and stats.
- `void populate(const TreeParameters& params, unsigned seed = 42u)` — fills the crown using `params.crownDistribution` and `params.distributionParams` (volume, shell, blue noise, uniform random, stratified, Perlin/fBM density, clustered, hybrid; position displacement; masks; density modulation/budget normalization).
- `size_t aliveCount() const` / `size_t size() const` — unconsumed and total attractor counts.
- `static float lateralFactor(CrownShape shape, float t)` — lateral envelope radius at normalized height `t` in [0, 1].
- `static glm::vec3 crownCenter(const TreeParameters&)` / `crownSurfaceMetric(params, p)` / `crownOutwardDirection(params, p)` — shared crown geometry helpers honoring asymmetry/envelope variation and preserving legacy math when those are zero.

### `TreeGenerator` (`TreeGenerator.hpp/.cpp`)

Species-driven generator. With default parameters it is the Runions et al. space-colonization solver; extended parameters select directional/gravitropic/phototropic/competition/hybrid growth, environmental influences, branching/order constraints, fade-to-ground generation LOD and architecture-aware foliage placement while keeping the same `TreeNode` topology and renderer pipeline.
- `std::vector<TreeNode> nodes` — generated skeleton.
- `std::vector<FoliageCluster> foliage` — placed foliage clusters (source for the default runtime `SDF_PRIM_LEAF_CLUSTER` scene built by `SdfVegetationSceneBuilder`, for instanced leaf cards when `sdfLeaves=false`, and for the impostor bake; never stamped into the tree octree).
- `AttractorField field` — attractor cloud; reused if already populated.
- `TreeParameters params` — generation inputs (kept as the public snapshot; generation LOD is applied internally).
- `Stats generate()` — clears/rebuilds the tree, applies trunk growth, selected strategy/branching controls, order/radius assignment, foliage and generation LOD; returns extended `Stats`.

### `TreeHandler` (`TreeHandler.hpp`)

Owns one generated tree and turns its skeleton into octree geometry.
- `TreeParameters params` / `TreeGenerator generator` / `TreeGenerator::Stats stats` — public generation state.
- `void generate()` — rebuilds the crown from scratch and regenerates the tree.
- `const std::vector<TreeNode>& nodes() const` — generated skeleton nodes.
- `std::vector<TreeSegment> segments() const` — one segment (parent to child) per non-root node, with both radii.
- `TreeGeometry buildGeometry(const Transformation& model) const` — collects every non-degenerate branch segment as one tapered capsule and returns the complete tree as one multi-input union plus its single AABB. `params.meshMinSize` sets the radius floor exactly as the stamp does.
- `void applyToOctree(Octree& octree, Octree::OctreeNodeDataHandler& updateHandler, Octree::OctreeNodeDataHandler& deleteHandler, const Transformation& model, int materialIndex, const Simplifier& simplifier, glm::vec2 uvScale = glm::vec2(0.01f)) const` — builds the complete `TreeGeometry` and stamps it with one `Octree::apply`; the complete tree is applied at most once. `uvScale` is passed to the `TriplanarMappingPainter` for the stamped tree vertices (`0.01` keeps the historical 100 m cycle; Open World passes `1.0` for a 1 m cycle). The tree octree SDF is branches only; leaves are runtime SDF leaf clusters by default (`sdfLeaves=true`) or instanced cards when disabled.


- `static bool resolveMaterialBinding(const BotanicalMaterialBinding& binding, std::array<BotanicalMaterialResolution, kTreeMaterialSlotCount>& out, std::string* error = nullptr)` — pure semantic preflight helper; rejects empty/partial/invalid bindings, resolves all six slots, verifies every resolution converts through `BotanicalMaterialCatalog::toOctreeBrush`, and collects descriptive errors.
- `bool applyToOctree(Octree& octree, Octree::OctreeNodeDataHandler& updateHandler, Octree::OctreeNodeDataHandler& deleteHandler, const Transformation& model, const BotanicalMaterialBinding& binding, const Simplifier& simplifier, glm::vec2 uvScale = glm::vec2(0.01f), std::string* error = nullptr, float stampMinSizeOverride = 0.0f) const` — semantic stamp overload; builds a `TreeMaterialStampPlan` before any octree mutation, then performs one shared flat segment/radius-floor/min-size preparation, one `TreeGeometry`, `SimpleBrush` when all six validated brushes are equal or one `TreeMaterialBrush`, and exactly one `Octree::apply`. Returns `false` without mutating the octree on preflight failure.
- `bool applyToOctree(Octree& octree, Octree::OctreeNodeDataHandler& updateHandler, Octree::OctreeNodeDataHandler& deleteHandler, const Transformation& model, const TreeMaterialStampPlan& plan, const Simplifier& simplifier, glm::vec2 uvScale = glm::vec2(0.01f), std::string* error = nullptr, float stampMinSizeOverride = 0.0f) const` — reusable-plan semantic stamp overload; rejects invalid plans/brushes before mutation and otherwise shares the same single-geometry/union/apply path. `stampMinSizeOverride > 0` affects only the `Octree::apply` minimum cell size; `radiusFloor` stays `max(0.01, params.meshMinSize) * 0.5 / maxScale`. `#ifdef TREE_MATERIAL_STAMP_TEST_SEAM` adds `applyToOctreeWithPrevalidatedBrushesForTest(...)` for exercising the all-equal fast path without a production raw-int bypass.

### `TreeMaterialStampPlan` (`TreeMaterialStampPlan.hpp`)

Immutable CPU-side validation result for one complete six-slot `BotanicalMaterialBinding`.
- `static bool build(const BotanicalMaterialBinding& binding, TreeMaterialStampPlan& out, std::string* error = nullptr)` — rejects empty/partial/unknown/invalid/unavailable bindings with descriptive slot/catalogue diagnostics; resolves both the typed `BotanicalMaterialResolution` and octree brush for each of the six slots through existing `BotanicalMaterialCatalog` functions; on failure `out` remains invalid.
- `bool valid() const`, `const std::string& error() const`, `const BotanicalMaterialBinding& binding() const`, `const std::array<BotanicalMaterialResolution, kTreeMaterialSlotCount>& resolutions() const`, `const std::array<int, kTreeMaterialSlotCount>& brushes() const`, `bool hasProceduralBrushes() const` — read-only accessors; safe to share across concurrent tree instances and forest/stamp workers.

### `TreeGeometry` (`TreeGeometry.hpp`)

One complete procedural tree as a single SDF, independent of the tree species (a generator only decides which segments exist).
- `TreeGeometry(std::span<const TreeSegment> segments, const Transformation& model, float radiusFloor)` — every non-zero-length segment becomes one `TaperedCapsuleDistanceFunction` in one owned collection; `radiusFloor` raises both radii, `model` maps normalized tree space to the scene. Copy and move are deleted because the union references the capsule addresses; construct in place (factory prvalues use guaranteed elision).
- `const MultiUnionDistanceFunction& sdf() const` — the one multi-input union referencing every capsule.
- `const BoundingBox& bounds() const` — the one AABB enclosing the complete union (computed from every capsule's bounds).
- `std::size_t shapeCount() const` — number of branch capsules in the union.


### `TreeMaterialSlot` (`TreeMaterialSlot.hpp/.cpp`)

- `enum class TreeMaterialSlot : std::uint8_t` — `TrunkBark = 0`, `BranchBark`, `RootBark`, `ExposedRoot`, `Deadwood`, `DetailWood`, `Count`; `kTreeMaterialSlotCount = 6`.
- `TreeMaterialSlot treeMaterialSlotFor(TreeSegmentKind kind)` — exhaustive mapping: Trunk→TrunkBark, Branch→BranchBark, Root→RootBark, ExposedRoot→ExposedRoot, DeadBranch/BrokenStub→Deadwood, Buttress/Knot→DetailWood; invalid values return Count (never silent BranchBark).
- `const char* treeMaterialSlotName(TreeMaterialSlot slot)` — stable binding field names (`trunkBark`, `branchBark`, `rootBark`, `exposedRoot`, `deadwood`, `detailWood`; `unknown` for invalid).

### `TreeMaterialBrush` (`TreeMaterialBrush.hpp/.cpp`)

Immutable `BrushPainter` built once per multi-material tree stamp from the complete flat `TreeSegment` span, the same `Transformation`, radius floor and six validated brush integers (`isValidBrush` checked). It skips segments with squared length `<= 1e-10f`, applies `max(radius, radiusFloor)` exactly as `TreeGeometry`, reproduces the `TaperedCapsuleDistanceFunction` local formula (`inverseRotation`, component scale, `m_minScale`) and returns the brush of the lexicographically smallest tuple `(distance, slotPriority, original segment index)` with fixed priority Deadwood 1, DetailWood 2, TrunkBark 3, RootBark 4, ExposedRoot 5, BranchBark 6.
- `TreeMaterialBrush(std::span<const TreeSegment> allSegments, const Transformation& model, float radiusFloor, const std::array<int, kTreeMaterialSlotCount>& slotBrushes, float meshMinSize, bool buildLookup = true)` — validates finite segments/model, positive scale and slot brushes; builds a deterministic median-split local-space AABB BVH (leaf capacity 4), using conservative per-capsule bounds and `boxDistance(localPoint, nodeBounds) * m_minScale` with a small float-rounding margin; `buildLookup=false` skips the index for brute-force parity.
- `int paint(const OctreeNode&, const glm::vec3& nodeCenter) const override` — transforms `nodeCenter` to local space, traverses the immutable BVH with a fixed stack, evaluates exact capsule distances, no allocation/locks/strings/catalog lookup; returns the selected slot's brush (never `DISCARD_BRUSH_INDEX` for a valid non-empty tree). `int paint(const OctreeNode&) const override` queries the world origin for interface compatibility (octree stamping uses the position-aware overload). `paintHSV` stays at the base neutral default.
- `bool query(const glm::vec3& worldPoint, TreeMaterialSelection& out, TreeMaterialLookupStats* stats = nullptr) const` — full selection tuple and optional caller-owned diagnostics.
- `bool valid() const`, `const std::string& validationError() const`, `capsuleCount()`, `bvhNodeCount()`, `bvhLeafCount()`, `hasSpatialIndex()`.

### `TreeMaterialSelection` / `TreeMaterialLookupStats`

- `struct TreeMaterialSelection` — `slot`, `segmentIndex`, `distance`, `brush`, `valid()`, defaulted equality.
- `struct TreeMaterialLookupStats` — caller-owned `visitedNodes`, `candidateCapsules`, `evaluatedCapsules`; paint() never touches shared counters.

### `TreeSegment` (`TreeSegment.hpp`)

- `glm::vec3 start`, `end`; `float r1`, `r2`; `int depth` — flat parent→child branch segment in normalized generator space, used by renderers and by `TreeGeometry`.

### `TreeLightEmitter` (`TreeLightEmitter.hpp`)

World-space light emitted from a tree's crown center (disabled by default), built by the free function `treeLightEmitter(params, model)`.
- `bool enabled = false` — true only when `params.emitLight` is set and the model transform is finite.
- `glm::vec3 position{0.0f}` — world-space crown center.
- `glm::vec3 color{1.0f, 0.78f, 0.45f}` — clamped non-negative light color.
- `float intensity = 0.0f` — point-light radiance multiplier (`>= 0`).
- `float range = 0.0f` — point-light cutoff in meters (`0` = unlimited).
- `float glow = 0.0f` — post-process halo strength, clamped to `0..5`.
- `float glowRadius = 0.0f` — world-space halo radius in meters.
- `TreeLightEmitter treeLightEmitter(const tree::TreeParameters& params, const Transformation& model)` — returns a default disabled emitter when `params.emitLight` is false (or non-finite transform inputs); otherwise places the light at `model.translate + model.quaternion * (model.scale * glm::vec3(0, params.crownCenterY, 0))` (the SDF model transform of the normalized crown center above the root) and sets `glowRadius = max(max(params.crownRadiusXZ, params.crownRadiusY) * maxScale * 0.8f, 1.0f)` with `maxScale = max(|scale.x|, |scale.y|, |scale.z|)`. Non-finite scalar inputs are treated as zero.

## Structs and enums

| Type | Header | Fields / values | Notes |
|---|---|---|---|
| `CrownShape` | `CrownShape.hpp` | `Ellipsoid = 0`, `Sphere`, `Cylinder`, `Cone`, `InvertedCone`, `Teardrop`, `Umbrella`, `Fan`, `Box`, `Count` | Crown envelope; `Fan` flattens via `crownFlattenZ`. |
| `AttractorDistribution` | `AttractorDistribution.hpp` | `Volume = 0`, `Shell`, `BlueNoise`, `UniformRandom`, `Stratified`, `Perlin`, `Fbm`, `Clustered`, `Hybrid`, `Count` | `Shell` reproduces the paper's near-envelope examples; all modes share crown/mask checks. |
| `TaperFunction` | `TaperFunction.hpp` | `Exponential = 0`, `Linear`, `Inverse`, `Sigmoid`, `DiscretePerOrder`, `PipeModel`, `DaVinci`, `Count` | Branch radius falloff; pipe model/Da Vinci derive radii bottom-up. |
| `FoliageShape` | `FoliageShape.hpp` | `Round = 0`, `Elliptic`, `Lanceolate`, `Lobed`, `Needle`, `Count` | Silhouette of one foliage volume. |
| `FoliageBump` | `FoliageBump.hpp` | `None = 0`, `Perlin`, `Sine`, `Saw`, `Decay`, `Bell`, `Spikes`, `Count` | Surface displacement function along a rotatable direction. |
| `FoliageParameters` | `FoliageParameters.hpp` | `bool enabled = true`; `int materialIndex = 3`; placement `float density = 0.60f`, `minDepthFraction = 0.45f`, `size = 0.06f`, `sizeJitter = 0.45f`, `lengthScale = 1.3f`, `widthScale = 1.00f`, `thickness = 0.55f`, `outwardOffset = 0.04f`, `surfaceThreshold = 0.55f`, `int minBranchOrder = 1`, `maxClusters = 180`, `seed = 7`, `bool surfaceOnly = false`; architecture/distribution `FoliageArchitecture architecture = Broadleaf`, `FoliageDistributionMode distribution = Terminal`, `int whorlCount = 5`, `float whorlSpacing = 0.12f`, `alongBranchSpacing = 0.08f`, `clusterRadius = 0.18f`, `int clusterGroupCount = 3`, `orientationVariation = 0.35f`, `droop = 0.0f`, `windResponse = 1.0f`, `seasonalDrop = 0.0f`, `glm::vec3 autumnColor`, `autumnMix = 0.0f`; `FoliageShape shape = Elliptic`; `FoliageBump bump = Perlin`; `float bumpFrequency = 5.0f`, `bumpAmplitude = 0.50f`, `bumpRotationDeg = 0.0f`; palette `primaryColor`, `secondaryColor`, `colorNoiseFrequency = 0.9f`, `colorVariation = 0.60f` | Foliage placement, architecture/distribution, silhouette, bump, palette, seasonal drop/autumn mix and long-term wind response (applied to card stiffness). `enabled` gates leaf generation (default SDF leaf-cluster scene and leaf cards); the tree octree SDF never stamps clusters. `operator==` defaulted. |
| `TreeParameters` (`TreeParameters.hpp/.cpp`) | Species/age/season/LOD metadata: `TreeSpeciesId species = GenericBroadleaf`, `TreeAgeStage ageStage = Mature`, `TreeGenerationLod generationLod = Full`, `TreeSeason season = Summer`; crown/distribution/growth/trunk/bark/roots/features/thickness/variation/foliage blocks (all documented in the header); `BotanicalMaterialBinding materials` (six canonical identity strings, empty default = legacy/no binding); `meshMinSize`; light fields `emitLight`, `lightColor`, `lightIntensity`, `lightRange`, `lightGlow`. | Complete generator input snapshot. Defaulted `operator==` includes `materials` and every field. `sameGeometry(other)` compares identity/seed, crown/distribution, growth/environment/branching, trunk/roots/taper/details, variation, foliage placement/silhouette/pruning geometry, feature geometry and `meshMinSize`; excludes binding, bark appearance, foliage material/palette/bump/leaf metadata, feature colours and light. `sameMaterial(other)` compares semantic binding, identity/presentation context, bark material fields, foliage material/palette/bump/leaf metadata and feature presentation (including dual geometry/material fields), excludes light. `sameLight(other)` compares the five light fields independently. `lightIntensity` multiplier, `lightRange` cutoff (`0` unlimited), `lightGlow` halo (`0..5`); emission off by default. |
| `TreeGenerator::Stats` | `TreeGenerator.hpp` | `int nodes`, `segments`, `attractors`, `acceptedAttractors`, `consumedAttractors`, `aliveAttractors`, `iterations`, `maxDepth`, `maxBranchOrder`, `foliageClusters`; `double generationMs`; `std::size_t geometryMemoryBytes`; `bool capped` | Extended stats reported for UI/caching; `capped` reports hitting `TreeParameters::maxNodes`. |
| `TreeNode` | `TreeNode.hpp` | `glm::vec3 position`; `float radius`; `int parent = -1`, `depth = 0`, `branchOrder = 0`; `TreeNode()`; `TreeNode(const glm::vec3& pos, float r, int p, int d, int order = 0)` | `parent` indexes `TreeGenerator::nodes`; the root uses -1. |
| `Attractor` | `Attractor.hpp` | `glm::vec3 position`; `int nearest = 0`; `bool alive = true` | Attractor plus cached nearest node. |
| `TreeGenerator::Stats` | `TreeGenerator.hpp` | `int nodes`, `segments`, `attractors`, `aliveAttractors`, `iterations`, `maxDepth`, `foliageClusters`; `bool capped` | `capped` reports hitting `TreeParameters::maxNodes`. |
| `FoliageCluster` | `FoliageCluster.hpp` | `glm::vec3 center`, `axisX`, `axisY`, `axisZ`; `float halfX = 0.1f`, `halfY = 0.06f`, `halfZ = 0.03f`, `tint = 0.5f` | Unit axes in normalized space; `tint` is the primary→secondary blend. |
| `TreeSegment` | `TreeSegment.hpp` | `glm::vec3 start`, `end`; `float r1`, `r2`; `int depth` | Flat renderer-friendly branch segment. |
| `TreePreset` | `TreePresets.hpp` | `Generic = 0`, `Paper3a`, `Paper3b`, `Paper3c`, `Paper3d`, `Paper4a`, `Paper4b`, `Paper5a`, `Paper5b`, `Paper6a`, `Paper6b`, `Paper7`, `Paper8`, `Paper9`, `Paper12`, `CorkYoung`, `CorkMiddleAged`, `CorkOld`, `Count` | Paper archetypes plus the cork-oak age series. |

## Free functions

- `const char* crownShapeName(CrownShape shape)` — display name for a crown shape.
- `const char* attractorDistributionName(AttractorDistribution distribution)` — display name for a distribution.
- `const char* taperFunctionName(TaperFunction function)` — display name for a taper function.
- `const char* foliageShapeName(FoliageShape shape)` — display name for a foliage shape.
- `const char* foliageBumpName(FoliageBump bump)` — display name for a bump function.
- `const char* treePresetName(TreePreset preset)` — editor label for a preset.
- `const char* treePresetSourceParams(TreePreset preset)` — original paper N/dk/di (or envelope) values shown by the editor.
- `FoliageParameters treePresetFoliage(TreePreset preset)` — complete foliage configuration for a preset; `Generic` keeps the historical defaults.
- `TreeParameters treePresetParameters(TreePreset preset)` — complete tree parameters for a preset.
- `TreeLightEmitter treeLightEmitter(const tree::TreeParameters& params, const Transformation& model)` — world-space emitter for a tree stamped with `model`; see the `TreeLightEmitter` section above.

## Species-driven framework additions

### Attractor and noise configuration

- `AttractorDistributionParameters` (`AttractorDistributionParameters.hpp`):
  blue-noise `deriveMinimumSeparation`, `minimumSeparation`, `blueNoiseAttempts`;
  stratified `stratifiedCells`, `stratifiedJitter`; clustered `clusterCount`,
  `clusterRadius`, `clusterDensity`, `clusterVariation`; hybrid weights
  `hybridVolume`, `hybridShell`, `hybridUniformRandom`, `hybridBlueNoise`,
  `hybridStratified`, `hybridPerlin`, `hybridFbm`, `hybridClustered`;
  density stage `densityModulationEnabled`, `TreeNoiseParameters densityNoise`,
  `densityNormalizationStrength`, `normalizeDensity`; budget
  `targetAcceptedCount`, `targetAccepted`, `candidateBudget`; position
  displacement `TreeNoiseParameters displacementNoise`,
  `displacementAmplitude`, `independentDisplacementChannels`,
  `secondaryDisplacementFrequency`; `AttractorMask mask`.
- `TreeNoiseParameters` (`TreeNoiseParameters.hpp`): `TreeNoiseType type`
  (`None`, `Perlin`, `Fbm`, `Directional`), `frequency`, `amplitude`,
  `octaves`, `lacunarity`, `persistence`, `bias`, `strength`, `unsigned seed`,
  `glm::vec3 direction`, `bool normalize`.
- `AttractorMask` (`AttractorMask.hpp`): crown-envelope toggle, surface-only
  threshold, height range, horizontal radius range, direction cone, light
  minimum, environmental moisture/soil minima, procedural noise field/threshold/
  invert. All masks are evaluated before growth.

### Growth, environment, branching and LOD

- `TreeGrowthStrategy` (`TreeGrowthStrategy.hpp`): `SpaceColonization = 0`,
  `Directional`, `Gravitropic`, `Phototropic`, `Competition`, `Hybrid`,
  `Count`; `treeGrowthStrategyName()`.
- `TreeGrowthParameters` (`TreeGrowthParameters.hpp`): `strategy`; authoring
  defaults `influenceRadius`, `killRadius`, `segmentLength`, `upwardBias`
  (mirrored into the legacy TreeParameters fields by profile application);
  `direction`, `speciesDirection`; `attractorWeight`, `directionalWeight`,
  `speciesDirectionWeight`, `gravity`, `phototropism`, `competitionWeight`,
  `environmentalSensitivity`.
- `TreeGrowthEnvironment` (`TreeGrowthEnvironment.hpp/.cpp`): `enabled`; light
  direction/intensity/variation/seed; wind direction/intensity/variation;
  moisture, soilQuality, availableSpace, neighbourDensity, terrainNormal;
  `sampleLight(p)`, `sampleWind(p)`, `sampleVigor(p)` (spatial CPU gradient-
  Perlin-based samples). Disabled environment contributes nothing.
- `BranchingProfile`, `ThicknessProfile`, `TrunkProfile`, `CrownProfile`,
  `VariationProfile` live under `src/world/trees/species/`; they are embedded in or
  applied to `TreeParameters`: max branch order, branching frequency, branch
  angle/variation, curvature, length scale/variation, apical dominance, lateral
  branching, order bias, split probability, trunk shape, taper/radius order
  multipliers and variation.
- `TreeGenerationLod` (`Full`, `Medium`, `Coarse`) and
  `TreeGenerationLodSettings` (`attractorScale`, `iterationScale`,
  `segmentLengthScale`, `foliageClusterScale`, `maxBranchOrder`);
  `treeGenerationLodSettings(lod)` returns the reduction table.
- `TreeGenerationConfig` (`TreeGenerationConfig.hpp/.cpp`) `{ uint64_t hash; }`
  with three explicit-field FNV-1a functions:
  `treeGenerationConfig(const TreeParameters&)` — legacy mixed-field hash kept
  byte-compatible (same offset/prime/field order) for `BiomeTreeCache` and
  existing regression tests; `treeGeometryConfig(const TreeParameters&)` —
  geometry-only dependency key with domain tag and
  `kTreeGeometryConfigRevision = 1`; `treeMaterialConfig(const TreeParameters&)`
  — material/presentation/light key with separate domain tag,
  `kTreeMaterialConfigRevision = 1`, fixed-slot length-prefixed byte hashing of
  the six semantic strings. Geometry and material hashes share no raw struct
  bytes or padding.
- `TreeSpatialGrid` (`TreeSpatialGrid.hpp/.cpp`): `reset(boundsMin, boundsMax,
  cellSize)`, `clear()`, `insert(index, position)`,
  `forEachNear(position, radius, fn)`, `hasWithin(position, radius, points)`,
  `densityWithin(position, radius, points)`, `valid()`. Uniform-grid spatial
  acceleration for blue-noise separation, competition and local density.
- `TreePreviewMode` (`TreePreviewMode.hpp`): `AttractorPointCloud`,
  `CrownEnvelope`, `GrowingSkeleton`, `BranchOrderColors`, `BranchRadius`,
  `FoliageClusters`, `FinalTree`, `GrowthIteration`, `Count`.

### Foliage and species

- `FoliageArchitecture` (`FoliageArchitecture.hpp`): `Broadleaf`, `Needles`,
  `Scale`, `NarrowLeaves`, `Compound`, `Count`;
  `foliageArchitectureName()`.
- `FoliageDistributionMode` (`FoliageDistributionMode.hpp`): `Terminal`,
  `BranchOrder`, `Whorl`, `AlongBranch`, `Cluster`, `CrownSurface`, `Count`;
  `foliageDistributionName()`.
- `foliage::foliageFamilyForSpecies(TreeSpeciesId)` in
  `src/world/trees/foliage/FoliageTreeFamily.hpp` maps species to the default
  existing leaf-atlas family.
- `TreeSpeciesId`, `TreeAgeStage`, `TreeAgeProfile`, `TreeSpeciesProfile`,
  `TreeSpeciesRegistry`, `TreeSpeciesPresets` and the profile block types live
  under [`species/`](species/API.md); see that API for exact fields and
  `applyTreeSpeciesProfile`, `applyTreeSpeciesAge`, `treeSpeciesParameters`
  signatures.

## Contracts

- Generation is pure CPU work with fixed explicit seeds/streams; the scene loader runs it on the content build thread, never while the renderer reads the tree.
- Legacy `TreePreset` outputs (paper archetypes and Cork age series) preserve their authored defaults and deterministic behavior; new profile/species fields default to neutral/no-op values.
- All attractor distribution, displacement, density, mask, growth, branching, age, variation and foliage stages are deterministic for identical parameters; changing the foliage seed does not alter branch topology, and a disabled environment preserves the baseline.
- Every strategy emits the existing `TreeNode` parent-index topology; nodes have valid parents earlier than the child index, no cycles, finite positions/radii and consistent branch order. Optional order pruning remaps parents without orphaning branches.
- Foliage clusters are generated as `FoliageCluster` records compatible with `FoliageSystem` cards and the impostor bake; foliage distances remain conservative lower bounds.
- `treeGenerationConfig()` includes every generation-relevant field explicitly (no raw struct memory); changing species, age, distribution/noise, growth, foliage or LOD changes the hash.
- Each tree is one `TreeGeometry`: one capsule collection, one `MultiUnionDistanceFunction` over the trunk and every branch, and one `AABB` around that union. `TreeHandler::applyToOctree` issues exactly one `Octree::apply` per tree; the union's BVH keeps distance/check queries local to the branches near them. Radii are raised to at least half the leaf size so thin tips stay representable.
- See [docs/specs/procedural_tree.md](../../docs/specs/procedural_tree.md) and [docs/specs/foliage_variations.md](../../docs/specs/foliage_variations.md); the scene builders/components that stamp trees are documented in [../../utils/API.md](../../utils/API.md).


## Botanical evolution additions

### New enums and value types

- `TreeSeason` (`TreeSeason.hpp`): `Spring = 0`, `Summer`, `Autumn`, `Winter`,
  `Count`; `kTreeSeasonCount`; `treeSeasonName()`.
- `BotanicalFeatureType` (`BotanicalFeatureType.hpp`): `Acorn = 0`,
  `ChestnutHusk`, `Almond`, `Fig`, `EucalyptusFlower`, `EucalyptusCapsule`,
  `StrawberryFruit`, `PineCone`, `OliveFruit`, `CarobPod`, `Catkin`, `Blossom`,
  `BeechNut`, `Samara`, `LindenFlower`, `Berry`, `Nutlet`, `Banana`, `Count`;
  `botanicalFeatureTypeName()`, `botanicalFeatureIsFlower()`.
- `BotanicalFeature` (`BotanicalFeature.hpp`): `type`, `center`,
  `axisX/Y/Z`, `halfX/Y/Z`, `color`, `season`, `mature`, `isFlower`.
- `RootNode` (`RootNode.hpp`): `position`, `radius`, `parent`, `depth`,
  `branchOrder`, `exposed`; constructor `(pos, radius, parent, depth, order,
  exposed)`.
- `TreeCavity` (`TreeCavity.hpp`): `center`, `radii`, `hollow`, `trunkNode`.
- `TreeSegmentKind` (`TreeSegmentKind.hpp`): `Branch = 0`, `Trunk`, `DeadBranch`,
  `BrokenStub`, `Buttress`, `Knot`, `Root`, `ExposedRoot`;
  `treeSegmentKindName()`.
- `TreeParametersValidator` (`TreeParametersValidator.hpp/.cpp`):
  `static bool validate(const TreeParameters&, std::string* error = nullptr)`;
  `static bool sanitize(TreeParameters&, std::string* error = nullptr)`.
  Validation accepts an empty legacy binding or calls
  `BotanicalMaterialCatalog::validateBinding()` for a non-empty six-slot
  binding (canonical grammar, known species, correct organ per slot); it never
  resolves availability and `sanitize()` never fills, normalizes or rewrites
  semantic keys.
- `TreeValidationCameraKind` (`TreeValidationCameraKind.hpp`): `Front = 0`,
  `Side`, `ThreeQuarter`, `TrunkCloseup`, `FoliageCloseup`, `RootCloseup`,
  `CrownSilhouette`, `Count`; `treeValidationCameraKindName()`.
- `TreeValidationCamera` (`TreeValidationCamera.hpp`): `kind`, `name`,
  `yawDeg`, `pitchDeg`, `distanceScale`, `targetHeightFraction`, `fovDeg`,
  `showRoots`.
- `TreeValidationEntry` (`TreeValidationEntry.hpp`): `species`, `ageStage`,
  `season`, `speciesSlug`, `treeType`, `layerName`, `treePath`, `foliagePath`,
  `modelPath`, `worldHeight`, `seed`.
- `TreeValidationCatalog` (`TreeValidationCatalog.hpp/.cpp`):
  `static std::span<const TreeValidationEntry> entries()` (30 species x 5
  stages = 150); `static std::span<const TreeValidationCamera> cameras()`
  (seven presets); `static bool validate(std::string* error = nullptr)`;
  `static std::string describeJson()`;
  `static bool writeManifest(path, error = nullptr)`;
  `static float validationWorldHeight(species, stage)`;
  `static std::string validationTreeType(species, stage)`;
  `static std::string validationDirectory(species)`.
- `TreeExportStats` (`TreeExportStats.hpp/.cpp`): deterministic counts
  (`nodes`, `branches`, `deadwood`, `brokenStubs`, `trunkDetails`, `roots`,
  `rootNodes`, `foliageClusters`, `flowerFeatures`, `fruitFeatures`,
  `botanicalFeatures`, `cavities`, `sdfPrimitives`, `lodMediumBranches`,
  `lodMediumFoliage`, `lodCoarseBranches`, `lodCoarseFoliage`,
  `lodImpostorSolids`), `estimatedMemoryBytes`, `estimatedGpuBytes`,
  `serializedBytes`, `exportMs`, `loadMs`, `contentHash`;
  `static TreeExportStats compute(const TreeDocument&, const ModelDocument&,
  double exportMs = 0.0, double loadMs = 0.0)`.

### Extended types

- `FoliageShape` adds `Compound = 5`, `Serrated`, `Palmate`, `Cordate`,
  `Paddle`, `Count` (historical values 0..4 unchanged).
- `FoliageParameters` adds morphology/tone/seasonal fields (see
  [foliage/API.md](foliage/API.md)).
- `FoliageCluster` adds `ageTint`, `sunTint`, `season`, `leafShape`, `color`
  with backwards-compatible defaults.
- `TreeNode` adds `dead`, `broken`, `trunk` flags and constructor defaults.
- `TreeSegment` adds `branchOrder`, `kind`, `dead`, `exposed` after `depth`.
- `TreeParameters` adds `season`; trunk flare/twist/cross-section/buttress/
  hollow/cavity/knot/dead/broken/clustered-stem fields; bark type/parameters/
  colors/materialBase; root enabled/architecture/mode/depth/spread/density/
  primary/secondary/fine/exposure/buttress/flare/twist/bias; flower/fruit
  enabled/types/colors/sizes/densities/maxFeatures/clusterRadius/
  heightFraction/seasons/persistence/matureStage; `variationIntensity`. All
  default neutral so legacy snapshots remain compatible; equality includes
  them, the dependency groups are split between `sameGeometry()`/
  `treeGeometryConfig()` and `sameMaterial()`/`treeMaterialConfig()`, and light
  uses `sameLight()`. `materials` defaults empty and is owned one-way via
  `BotanicalMaterialBinding.hpp` (no catalog include in `TreeParameters.hpp`).
- `TreeGenerator` adds public vectors `roots`, `features`, `cavities`,
  `detailSegments`; `Stats` adds `rootNodes`, `rootSegments`, `features`,
  `deadBranches`, `brokenBranches`, `cavities`, `trunkDetailSegments`.
- `TreeHandler` adds `rootSegments()`; `segments()` tags trunk/dead/broken roles;
  `buildGeometry()` includes branches, roots and detail segments in the single
  union; `applyToOctree()` stamps the complete union once.
- `TreeDocument` v3 (`vulkan-tree`) persists the six-slot semantic
  `parameters.materials` object (`trunkBark`, `branchBark`, `rootBark`,
  `exposedRoot`, `deadwood`, `detailWood`) alongside the v2 fields/arrays
  (`roots`, `features`, `cavities`, `detailSegments`, `botanical` summary).
  All six slots are always written as strings; explicit v1/v2 and versionless
  legacy documents ignore legacy `parameters.materials` and load with an empty
  binding, then canonicalize to v3 on write; versionless means implicit v2,
  never v3. `validate()` and `saveToFile()` gate invalid/partial bindings via
  `BotanicalMaterialCatalog::validateBinding()` without availability checks.
  `toModel()` still emits complete legacy-index materials/groups/cuts/LOD/
  stats/extraFields independent of semantic binding; `FoliageDocument` remains
  v2 with v1 migration. Committed v2 production assets are unchanged. See
  [`document/API.md`](document/API.md).
- `scripts/generate_tree_assets.sh` / `tests/tree_asset_generator.cpp` and
  `tests/tree_document_test.cpp --generate-assets|--generate-library|--generate-all`
  provide headless generation of canonical, species-library and validation
  assets.

### Species profiles

See [`species/API.md`](species/API.md) for the 30-entry enum, new profile blocks
(`BotanicalProfile`, `BarkProfile`, `BarkType`, `RootProfile`,
`RootArchitecture`, `RootMode`, `BotanicalFeatureProfile`), extended
`TreeAgeProfile`/`TrunkProfile`/`VariationProfile` fields and the
`treeSpecimenParameters` / `applyTreeSpeciesVariation` applicators.

## Ecosystem placement parameters

- `tree::findBiomeForests(const HeightMap&, const BoundingBox&, size_t, const ForestMask*, const MaterialVegetationContext*, bool, const VegetationDensityField* = nullptr, const LinearFeatureNetwork* = nullptr, const EcosystemField* ecosystemField = nullptr)` — optional Phase 10 placement/spacing/generation/scale guidance with default-off null parity.
- `sceneforest::BuildSettings::ecosystem` (`std::shared_ptr<const EcosystemField>`) and `OpenWorldTerrain::createEcosystemField()`/`ecosystemField()`; see `src/world/trees/TreeImpostor.hpp` and `src/world/scenes/components/OpenWorldTerrain.hpp`.

- `tree::findBiomeForests(..., const EcosystemField* ecosystemField = nullptr, const EcologicalRenderSnapshot* ecologicalSnapshot = nullptr)` — Phase 14 optional immutable persistent tree snapshot placement; null preserves prior behavior. `findFamilyForest` accepts the same final optional snapshot argument; `sceneforest::BuildSettings::ecologicalSnapshot` carries it through `BiomeForestBuilder`.
