# `tree/`

Species-driven procedural vegetation and octree integration. Trees grow in a
normalized space (root at origin, +Y up) using a configurable attractor
distribution, optional noise/masks, and a composable growth solver whose
reference strategy remains space colonization. Species profiles, age stages,
branching/taper controls, generation LOD, environmental influences and foliage
architectures are independent data fields composed into a `TreeParameters`
snapshot. The handler packs every branch into one tapered-capsule SDF union and
stamps that complete tree once; the tree-octree SDF stays branches only. Leaves
come from the generated foliage clusters as the default runtime
SDF-repetition leaf clusters (`SDF_PRIM_LEAF_CLUSTER` built by
`SdfVegetationSceneBuilder`) or as instanced leaf cards when
`sdfVegetation.sdfLeaves=false`.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
| --- | --- |
| `document/` | Authored `.vktree` / `.vkfoliage` documents and recursive `TreeDocumentLibrary` discovery ([README](document/README.md)). |
| `CrownShape.hpp` | Crown envelope shape enum and its `crownShapeName()` display names. |
| `AttractorDistribution.hpp` | Distribution enum: volume, shell, blue noise, uniform random, stratified, Perlin/fBm density, clustered and hybrid, with display names. |
| `AttractorDistributionParameters.hpp` | Sampling controls: blue-noise separation/attempts, stratified cells/jitter, cluster controls, hybrid weights, budget/target limits, separate displacement and density noise blocks and `AttractorMask`. |
| `AttractorMask.hpp` | Composable crown/surface/height/radius/direction/light/environment/procedural masks. |
| `TreeNoiseType.hpp` / `TreeNoiseParameters.hpp` | CPU noise mode enum and deterministic noise configuration (frequency, amplitude, octaves, lacunarity, persistence, bias, strength, seed, direction, normalization). |
| `TreeSpatialGrid.hpp/.cpp` | Uniform-grid spatial accelerator for blue-noise separation, competition and local density queries. |
| `TaperFunction.hpp` | Branch radius falloff enum and its `taperFunctionName()` display names. |
| `FoliageShape.hpp` / `FoliageBump.hpp` | Foliage silhouette and surface-displacement enums and their names. |
| `FoliageArchitecture.hpp` / `FoliageDistributionMode.hpp` | Foliage architecture enum (broadleaf, needles, scale, narrow leaves, compound) and placement mode enum (terminal, branch-order, whorl, along-branch, cluster, crown-surface). |
| `FoliageParameters.hpp` | Foliage placement, architecture/distribution, silhouette, bump, palette, seasonal and wind-response value type. |
| `TreeGrowthStrategy.hpp` / `TreeGrowthParameters.hpp` | Growth strategy enum (space colonization, directional, gravitropic, phototropic, competition, hybrid) and strategy fields/weights. |
| `TreeGrowthEnvironment.hpp/.cpp` | Optional spatial light/wind/moisture/soil/space/environment context; disabled by default and deterministic. |
| `TreeGenerationLod.hpp` / `TreeGenerationLodSettings.hpp` | Generation-detail tier enum and reduction settings (attractors, iterations, segment length, branch order, foliage clusters). |
| `TreeGenerationConfig.hpp/.cpp` | Stable explicit-field FNV-1a generation configuration hash for caching. |
| `TreePreviewMode.hpp` | Tree Lab preview-mode enum and names. |
| `TreeParameters.hpp` | Complete generator input snapshot: species/age/LOD metadata, legacy crown/growth/taper fields, distribution/noise/mask block, growth strategy/environment, branching/trunk controls, thickness extras, variation strengths, foliage block, mesh leaf size and light-emission fields plus `sameGeometry()`. |
| `TreeLightEmitter.hpp/.cpp` | World-space tree light helper: `treeLightEmitter(params, model)` maps the crown center through the SDF model transform and derives the halo radius; returns a disabled emitter when `emitLight` is off. |
| `Attractor.hpp` | One crown attractor plus its cached nearest skeleton node. |
| `AttractorField.hpp/.cpp` | Deterministic crown point cloud: modular distributions, spatial grid blue noise, displacement, masks and average-normalized density acceptance; reports `Stats` (requested/candidates/accepted/rejected/clusters). Preserves the original volume/shell path for legacy parameters. |
| `TreeNode.hpp` | One skeleton node: position, radius, parent index, depth and branch order. |
| `FoliageCluster.hpp` | One placed foliage volume: centre, oriented frame, half extents and color tint. |
| `TreeGenerator.hpp/.cpp` | Species-driven generator: pre-grown trunk, composable growth strategies/environment, branch topology/angle/curvature controls, order pruning, stable taper/radius assignment, architecture-aware foliage placement and generation LOD; reports extended `Stats` including accepted/consumed attractors, max order, generation ms and geometry memory estimate. |
| `TreeSegment.hpp` | One flat parent→child branch segment (start/end, radii, depth) in generator space. |
| `TreeGeometry.*` | The complete tree as one SDF: owns every branch capsule in one collection, references them from one `MultiUnionDistanceFunction`, and exposes the single AABB enclosing the complete union. Species-independent packaging. |
| `TreeHandler.*` | Turns a generated skeleton into geometry: emits the flat `TreeSegment` list (parent to child, for renderers), packs every segment into one `TreeGeometry` and applies that complete tree to the octree once. The foliage clusters are not tree-octree SDF volumes; they feed the default SDF-repetition leaf-cluster scene (`SdfVegetationSceneBuilder`), the instanced leaf cards (`sdfLeaves=false`) and the impostor bake. |
| `TreePresets.hpp` | Runions/Lane/Prusinkiewicz paper archetypes plus the Cork Oak age series, with names and source N/dk/di values; Cork presets also carry species/age metadata. |
| `species/` | Immutable species profiles (10 named species + generic broadleaf/conifer/shrub), age-stage profiles, registry and parameter applicators; see [`species/README.md`](species/README.md). |

## Notes

- Generation is pure CPU work with explicit deterministic seeds/streams; the scene loader runs it on the content build thread, never while the renderer reads the tree.
- Legacy paper/Cork presets retain their authored fields and default parameter values; new species profiles are applied into per-instance snapshots and never mutate the shared registry.
- Attractor distributions report actual requested/candidate/accepted counts; position displacement and density modulation are independent stages, and masks are evaluated before growth.
- Foliage distances are deliberate lower bounds: under-estimation costs extra octree subdivision, over-estimation would punch holes in the surface.
- `TreeHandler::applyToOctree` builds the complete tree first: one `TreeGeometry` collects every branch capsule, one multi-input union combines them, and one AABB encloses the result. The octree then receives a single `Octree::apply` per tree; the union's BVH bounds each query to the branches near it. The optional `uvScale` argument (default `0.01`) is forwarded to `TriplanarMappingPainter`; Open World passes `1.0` for a real-world 1 m texture cycle. See `docs/specs/procedural_tree.md`.
- Tree light emission is off by default and every preset keeps it off. Light-only parameter changes compare equal under `TreeParameters::sameGeometry`, so the editor updates them without regenerating the skeleton preview or restamping the octree; `treeLightEmitter()` turns the parameters and tree model transform into a world-space point light + halo description.
- `treeGenerationConfig(params)` hashes explicit fields for `BiomeTreeCache` keys; no padding or uninitialized bytes enter the hash. Generation LOD changes only the skeleton/foliage generation work, while branch SDF, leaf-card and impostor rendering LOD stay unchanged.
