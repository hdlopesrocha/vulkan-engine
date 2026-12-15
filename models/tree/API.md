# `tree/` API

Procedural tree generation and octree integration: crown sampling, space-colonization growth, foliage-cluster placement, whole-tree SDF packing and branch-only octree stamping, plus the paper/cork-oak presets.

Every public type lives in its own header (the one-type-per-header rule in
[`../../docs/coding-rules.md`](../../docs/coding-rules.md)); include the owning
header directly rather than an umbrella. `TreePresets.hpp` owns `TreePreset`
plus its preset free functions.

## Classes

### `AttractorField` (`AttractorField.hpp`)

Point cloud that steers space-colonization growth in the generator's normalized space (root at origin, +Y up).
- `std::vector<Attractor> points` — accepted crown samples.
- `void clear()` — clears the cloud.
- `void populate(const TreeParameters& params, unsigned seed = 42u)` — fills the crown described by `params` using the envelope shape and volume/shell distribution.
- `size_t aliveCount() const` — number of attractors not yet consumed.
- `size_t size() const` — total sampled attractors.
- `static float lateralFactor(CrownShape shape, float t)` — lateral envelope radius at normalized height `t` in [0, 1], as a fraction of the crown XZ radius.

### `TreeGenerator` (`TreeGenerator.hpp`)

Space-colonization generator (Runions et al. flavour): a pre-grown trunk grows one segment per iteration toward the average direction of its attractors.
- `std::vector<TreeNode> nodes` — generated skeleton.
- `std::vector<FoliageCluster> foliage` — placed foliage clusters. They are the source for instanced leaf cards and the impostor bake; they are not stamped as SDF volumes.
- `AttractorField field` — attractor cloud; reused if already populated.
- `TreeParameters params` — generation inputs.
- `Stats generate()` — clears and rebuilds the tree, then assigns branch orders/radii and places foliage; returns the statistics.

### `TreeHandler` (`TreeHandler.hpp`)

Owns one generated tree and turns its skeleton into octree geometry.
- `TreeParameters params` / `TreeGenerator generator` / `TreeGenerator::Stats stats` — public generation state.
- `void generate()` — rebuilds the crown from scratch and regenerates the tree.
- `const std::vector<TreeNode>& nodes() const` — generated skeleton nodes.
- `std::vector<TreeSegment> segments() const` — one segment (parent to child) per non-root node, with both radii.
- `TreeGeometry buildGeometry(const Transformation& model) const` — collects every non-degenerate branch segment as one tapered capsule and returns the complete tree as one multi-input union plus its single AABB. `params.meshMinSize` sets the radius floor exactly as the stamp does.
- `void applyToOctree(Octree& octree, Octree::OctreeNodeDataHandler& updateHandler, Octree::OctreeNodeDataHandler& deleteHandler, const Transformation& model, int materialIndex, const Simplifier& simplifier) const` — builds the complete `TreeGeometry` and stamps it with one `Octree::apply`; the complete tree is applied at most once. The tree SDF is branches only; leaves are instanced cards.

### `TreeGeometry` (`TreeGeometry.hpp`)

One complete procedural tree as a single SDF, independent of the tree species (a generator only decides which segments exist).
- `TreeGeometry(std::span<const TreeSegment> segments, const Transformation& model, float radiusFloor)` — every non-zero-length segment becomes one `TaperedCapsuleDistanceFunction` in one owned collection; `radiusFloor` raises both radii, `model` maps normalized tree space to the scene. Copy and move are deleted because the union references the capsule addresses; construct in place (factory prvalues use guaranteed elision).
- `const MultiUnionDistanceFunction& sdf() const` — the one multi-input union referencing every capsule.
- `const BoundingBox& bounds() const` — the one AABB enclosing the complete union (computed from every capsule's bounds).
- `std::size_t shapeCount() const` — number of branch capsules in the union.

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

### `FoliageDistanceFunction` (`FoliageDistanceFunction.hpp`)

Standalone oriented leaf-volume SDF primitive (`TreeHandler` no longer stamps it; kept as a reusable SDF shape).
- `FoliageDistanceFunction(const glm::vec3& centerLocal, const glm::vec3& axisX, const glm::vec3& axisY, const glm::vec3& axisZ, float halfX, float halfY, float halfZ, const FoliageParameters& params, const Transformation& model, float bias = 0.0f)` — binds the volume frame, shape/bump parameters and model transform; axes are normalized and half extents clamped.
- `float distance(const glm::vec3& p) const override` — conservative signed distance in world units.
- `BoundingSphere getSphere(const Transformation& model, float bias) const override` — conservative world bounding sphere including bump amplitude.

## Structs and enums

| Type | Header | Fields / values | Notes |
|---|---|---|---|
| `CrownShape` | `CrownShape.hpp` | `Ellipsoid = 0`, `Sphere`, `Cylinder`, `Cone`, `InvertedCone`, `Teardrop`, `Umbrella`, `Fan`, `Box`, `Count` | Crown envelope; `Fan` flattens via `crownFlattenZ`. |
| `AttractorDistribution` | `AttractorDistribution.hpp` | `Volume = 0`, `Shell`, `Count` | `Shell` reproduces the paper's near-envelope examples. |
| `TaperFunction` | `TaperFunction.hpp` | `Exponential = 0`, `Linear`, `Inverse`, `Sigmoid`, `DiscretePerOrder`, `PipeModel`, `DaVinci`, `Count` | Branch radius falloff; pipe model/Da Vinci derive radii bottom-up. |
| `FoliageShape` | `FoliageShape.hpp` | `Round = 0`, `Elliptic`, `Lanceolate`, `Lobed`, `Needle`, `Count` | Silhouette of one foliage volume. |
| `FoliageBump` | `FoliageBump.hpp` | `None = 0`, `Perlin`, `Sine`, `Saw`, `Decay`, `Bell`, `Spikes`, `Count` | Surface displacement function along a rotatable direction. |
| `FoliageParameters` | `FoliageParameters.hpp` | `bool enabled = true`; `int materialIndex = 3`; placement `float density = 0.60f`, `minDepthFraction = 0.45f`, `size = 0.06f`, `sizeJitter = 0.45f`, `lengthScale = 1.3f`, `widthScale = 1.00f`, `thickness = 0.55f`, `outwardOffset = 0.04f`, `surfaceThreshold = 0.55f`, `int minBranchOrder = 1`, `maxClusters = 180`, `seed = 7`, `bool surfaceOnly = false`; `FoliageShape shape = FoliageShape::Elliptic`; `FoliageBump bump = FoliageBump::Perlin`; `float bumpFrequency = 5.0f`, `bumpAmplitude = 0.50f`, `bumpRotationDeg = 0.0f`; `glm::vec3 primaryColor{0.16f, 0.42f, 0.07f}`, `secondaryColor{0.45f, 0.68f, 0.12f}`; `float colorNoiseFrequency = 0.9f`, `colorVariation = 0.60f` | Foliage placement, silhouette, bump and palette. `enabled` now gates leaf-card generation; the tree SDF never stamps these clusters as volumes. `operator==` is defaulted. |
| `TreeParameters` | `TreeParameters.hpp` | Crown: `CrownShape crownShape`, `AttractorDistribution crownDistribution`, `float crownCenterY = 1.30f`, `crownRadiusXZ = 0.72f`, `crownRadiusY = 0.62f`, `crownFlattenZ = 1.0f`, `crownShellThickness = 0.30f`, `int attractorCount = 1000`, `seed = 42`; growth: `float influenceRadius = 0.42f`, `killRadius = 0.16f`, `segmentLength = 0.15f`, `upwardBias = 0.06f`, `int maxIterations = 300`, `maxNodes = 1500`; taper: `TaperFunction taperFunction`, `float rootRadius = 0.045f`, `taper = 0.965f`, `taperRate = 0.06f`, `pipeExponent = 2.3f`, `minRadius = 0.020f`; `FoliageParameters foliage`; `float meshMinSize = 2.0f`; light emission: `bool emitLight = false`, `glm::vec3 lightColor{1.0f, 0.78f, 0.45f}`, `float lightIntensity = 400.0f`, `lightRange = 500.0f`, `lightGlow = 1.0f` | Complete generator input, snapshotted into `scene::LoadOptions`; `operator==` is defaulted. `lightIntensity` is a point-light radiance multiplier, `lightRange` a world-unit cutoff (`0` = unlimited) and `lightGlow` the halo multiplier (`0..5`); emission is off by default and presets keep it off. `bool sameGeometry(const TreeParameters& other) const` compares everything except the light fields, so light-only edits skip skeleton/octree rebuilds. |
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

## Contracts

- Generation is pure CPU work with a fixed seed; the scene loader runs it on the content build thread, never while the renderer reads the tree.
- Growth is deterministic for a given `TreeParameters::seed`; changing the seed or crown sliders repopulates the attractor field.
- Foliage distances are deliberate lower bounds: under-estimation costs extra octree subdivision, over-estimation would punch holes in the surface.
- Each tree is one `TreeGeometry`: one capsule collection, one `MultiUnionDistanceFunction` over the trunk and every branch, and one `AABB` around that union. `TreeHandler::applyToOctree` issues exactly one `Octree::apply` per tree; the union's BVH keeps distance/check queries local to the branches near them. Radii are raised to at least half the leaf size so thin tips stay representable.
- See [docs/procedural_tree.md](../../docs/procedural_tree.md) and [docs/foliage_variations.md](../../docs/foliage_variations.md); the loaders that stamp trees are documented in [../../utils/API.md](../../utils/API.md).
