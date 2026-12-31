# `tree/`

Species-driven procedural vegetation and octree integration. Trees grow in a
normalized space (root at origin, +Y up) using a configurable attractor
distribution, optional noise/masks, and a composable growth solver whose
reference strategy remains space colonization. The botanical library contains
27 distinct species profiles (including Madeira/tropical species) plus three
generic archetypes, five non-scalar development stages, trunk/bark/damage
controls, connected root architectures, extended foliage morphology and
seasonal states, flowers/fruits, deterministic specimen variation, validation
catalogues and v3 tree-document (v2 foliage sidecar) / VK model export.

The handler packs every branch, root and trunk-detail segment into one
tapered-capsule SDF union and stamps that complete tree once; the tree-octree
SDF stays branches/roots only. Leaves come from the generated foliage clusters
as the default runtime SDF-repetition leaf clusters (`SDF_PRIM_LEAF_CLUSTER`
built by `SdfVegetationSceneBuilder`) or as instanced leaf cards when
`sdfVegetation.sdfLeaves=false`; flowers/fruits are precomputed cluster/feature
metadata exported as SDF proxies and never rebuilt from botanical rules at
runtime.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
| --- | --- |
| `document/` | Authored `.vktree` v3 (v1/v2/versionless migration supported; six-slot `parameters.materials`) / `.vkfoliage` v2 documents and recursive `TreeDocumentLibrary` discovery ([README](document/README.md)). |
| `species/` | Immutable 27-species botanical registry, bark/root/botanical/feature profile blocks, five age-stage profiles, deterministic species/specimen applicators and variation ranges; see [`species/README.md`](species/README.md). |
| `CrownShape.hpp` | Crown envelope shape enum and its `crownShapeName()` display names. |
| `AttractorDistribution.hpp` | Distribution enum: volume, shell, blue noise, uniform random, stratified, Perlin/fBm density, clustered and hybrid, with display names. |
| `AttractorDistributionParameters.hpp` | Sampling controls: blue-noise separation/attempts, stratified cells/jitter, cluster controls, hybrid weights, budget/target limits, separate displacement and density noise blocks and `AttractorMask`. |
| `AttractorMask.hpp` | Composable crown/surface/height/radius/direction/light/environment/procedural masks. |
| `TreeNoiseType.hpp` / `TreeNoiseParameters.hpp` | CPU noise mode enum and deterministic noise configuration. |
| `TreeSpatialGrid.hpp/.cpp` | Uniform-grid spatial accelerator for blue-noise separation, competition and local density queries. |
| `TaperFunction.hpp` | Branch radius falloff enum and its display names. |
| `FoliageShape.hpp` | Leaf/cluster silhouette enum: Round, Elliptic, Lanceolate, Lobed, Needle, Compound, Serrated, Palmate, Cordate, Paddle. |
| `FoliageBump.hpp` | Surface displacement enum and names. |
| `FoliageArchitecture.hpp` / `FoliageDistributionMode.hpp` | Foliage architecture enum (broadleaf, needles, scale, narrow leaves, compound) and placement mode enum. |
| `FoliageParameters.hpp` | Foliage placement, architecture/distribution, silhouette, morphology (serration/tip/curvature/midrib/veins/compound leaflets), inner/outer/sun/shadow densities, multi-tone seasonal palette, bump and wind-response value type. |
| `TreeGrowthStrategy.hpp` / `TreeGrowthParameters.hpp` | Growth strategy enum and strategy fields/weights. |
| `TreeGrowthEnvironment.hpp/.cpp` | Optional spatial light/wind/moisture/soil/space/environment context. |
| `TreeGenerationLod.hpp` / `TreeGenerationLodSettings.hpp` | Generation-detail tier enum and reduction settings. |
| `TreeGenerationConfig.hpp/.cpp` | Stable explicit-field FNV-1a hashes: byte-compatible legacy `treeGenerationConfig()` (mixed fields), plus domain-tagged/revisioned `treeGeometryConfig()` and `treeMaterialConfig()` for geometry/material separation. |
| `TreePreviewMode.hpp` | Tree Lab preview-mode enum and names. |
| `TreeSeason.hpp` / `BotanicalFeatureType.hpp` | Seasonal state enum (Spring/Summer/Autumn/Winter) and species feature type enum (acorns, husks, cones, pods, blossoms, catkins, etc.). |
| `BotanicalFeature.hpp` | Placed flower/fruit/cone feature record (center, axes, half extents, colour, season, maturity, flower flag). |
| `RootNode.hpp` / `TreeCavity.hpp` / `TreeSegmentKind.hpp` | Root skeleton node, trunk/branch cavity record and SDF segment role enum. |
| `TreeParameters.hpp/.cpp` | Complete generator input snapshot: species/age/season/LOD metadata, crown/growth/distribution/taper blocks, bark/trunk/damage/root/flower-fruit fields, variation strengths, foliage block, semantic `BotanicalMaterialBinding materials` (empty legacy default), mesh leaf size and light fields. Explicit `sameGeometry()`, `sameMaterial()` (excludes light) and `sameLight()` live in `TreeParameters.cpp`; defaulted `operator==` includes all fields. |
| `TreeParametersValidator.hpp/.cpp` | Finite/botanical plausibility validation and authoring-range sanitization for `TreeParameters`; accepts empty legacy binding or validates all six semantic slots through `BotanicalMaterialCatalog::validateBinding()` without resolving or rewriting keys. |
| `TreeValidationCameraKind.hpp` / `TreeValidationCamera.hpp` / `TreeValidationEntry.hpp` / `TreeValidationCatalog.hpp/.cpp` | Seven-view validation camera rig, species x five-stage catalogue, validation manifest JSON and output paths. |
| `TreeExportStats.hpp/.cpp` | Deterministic export/load statistics (primitive/root/feature/LOD counts, memory/GPU estimates, serialized size, content hash, measured durations). |
| `TreeLightEmitter.hpp/.cpp` | World-space tree light helper. |
| `Attractor.hpp` | One crown attractor plus cached nearest skeleton node. |
| `AttractorField.hpp/.cpp` | Deterministic crown point cloud with modular distributions, noise, masks and density normalization. |
| `TreeNode.hpp` / `TreeSegment.hpp` | Skeleton node (dead/broken/trunk flags) and flat branch/root/trunk-detail SDF segment. |
| `FoliageCluster.hpp` | One placed foliage volume: center, oriented frame, half extents, legacy tint, age/sun tone, season, leaf shape and evaluated colour. |
| `TreeGenerator.hpp/.cpp` | Species-driven generator: trunk (clusters/pseudostems, flare, twist), growth strategies/environment, branching/deadwood damage, radii/trunk detail, connected roots (modes/architectures), cavity/hollow records, species/seasonal foliage placement and flower/fruit placement; reports extended `Stats`. |
| `TreeGeometry.*` | Complete tree as one SDF: owns every branch/root/trunk-detail capsule in one collection, one `MultiUnionDistanceFunction` and one conservative AABB. |
| `TreeMaterialSlot.hpp/.cpp` | Exhaustive `TreeSegmentKind` to six-slot organ mapping (`TrunkBark`, `BranchBark`, `RootBark`, `ExposedRoot`, `Deadwood`, `DetailWood`) and stable diagnostic names. |
| `TreeMaterialLookupStats.hpp` | Caller-owned per-query diagnostics (`visitedNodes`, `candidateCapsules`, `evaluatedCapsules`). |
| `TreeMaterialSelection.hpp` | Complete deterministic selection tuple (`slot`, original `segmentIndex`, exact `distance`, `brush`). |
| `TreeMaterialBrush.hpp/.cpp` | Immutable position-aware `BrushPainter`: exact tapered-capsule parity, deterministic `(distance, slot priority, original segment index)` tie-break, local-space conservative AABB BVH with `m_minScale` lower-bound scaling, no per-node allocation/string/catalog lookup, optional index-less brute reference. |
| `TreeMaterialStampPlan.hpp/.cpp` | Immutable reusable CPU stamp plan: validates all six slots once through `BotanicalMaterialCatalog`, stores typed resolutions and resolved octree brushes plus diagnostics; rejects empty/partial/invalid/unavailable bindings and owns no GPU resources. |
| `TreeHandler.*` | Emits branch, root and trunk-detail segments, packs all of them into one `TreeGeometry`, and applies the complete tree to the octree once. |
| `TreePresets.hpp` | Legacy Runions/Lane/Prusinkiewicz paper archetypes plus Cork Oak age series (unchanged compatibility surface). |
| `TreeBiomeCatalog.hpp` | Nine canonical biome units (three families x young/mature/old) now sourced from the botanical species profiles at forest-LOD budgets while preserving asset identities/heights/materials. |
| `TreeImpostor.*` | CPU impostor atlas bake/forest placement using the same skeleton and foliage clusters. |

## Notes

- Generation is pure CPU work with explicit deterministic seeds/streams; the scene loader runs it on the content build thread, never while the renderer reads the tree.
- Legacy paper/Cork presets retain their authored fields and branch-only geometry (botanical passes stay disabled/neutral); new species profiles are applied into per-instance snapshots and never mutate the shared registry.
- Age stages (Sapling, Young, Mature, Old, Ancient) change trunk flare, bark, roots, deadwood, cavities, crown irregularity, foliage age tone and feature scale as well as generation scalars — never a uniform post-generation scale.
- Deterministic specimen generation uses `treeSpecimenParameters(species, stage, seed, season, variationIntensity)`; the same inputs reproduce bit-identical snapshots/geometry, while seeds vary trunk curvature/thickness, crown dimensions/asymmetry, branching, foliage, bark, roots and damage within biological clamps. `TreeParametersValidator` rejects implausible snapshots.
- Geometry/material/light separation (Task 24): `sameGeometry()` compares only fields that can change generated skeleton, topology, radii/roots/details, foliage placement/extents, feature geometry or `meshMinSize`; `sameMaterial()` compares semantic binding, bark/foliage/feature material and presentation fields and excludes the five light fields; `sameLight()` compares light emission independently. `treeGeometryConfig()`/`treeMaterialConfig()` mirror those groups with distinct domain tags and schema revisions, while legacy `treeGenerationConfig()` stays byte-compatible. Material-only edits preserve tree generator output: the foliage legacy-path predicate ignores palettes, bump and leaf morphology, and `BotanicalBarkMaterial::applyAppearanceToTreeParameters()` never writes `trunkTwist`/`trunkKnotTendency` (morphology is applied once by `applyMorphologyToTreeParameters()` during species preset construction). Species presets receive deterministic catalog default bindings; legacy `treePresetParameters()` stays empty; `.vktree` v3 persists the binding and all 159 committed production assets are migrated to v3 with authoritative six-slot bindings (legacy v1/v2 documents still load with empty bindings). `TreeWidget::refreshPreviewMaterial()` re-evaluates palette colours on cached preview leaves without skeleton regeneration; `MyApp` routes material-only active TestShape edits through an explicit temporary TestShape reload fallback (no-generator cache refresh is deferred).
- Root modes (`UndergroundOnly`, `VisibleOnly`, `Both`) and architectures (taproot, heart, lateral, surface, buttress, fibrous) generate parent-indexed `RootNode` chains; roots are included in `TreeHandler::rootSegments()`, `TreeGeometry`, the tree octree stamp, `.vktree` snapshots and `.vkmodel` exports.
- Foliage distances are deliberate lower bounds: under-estimation costs extra octree subdivision, over-estimation would punch holes in the surface. Foliage shapes/parameters extend the existing cluster/card/leaf-cluster architecture without changing the 80-byte `FoliageInstance` ABI; the runtime `SdfVegetationSceneBuilder` remains owned by its app team and ignores additive fields it does not consume.
- `TreeHandler::applyToOctree` has semantic overloads accepting either a complete
  `BotanicalMaterialBinding` or a prevalidated immutable `TreeMaterialStampPlan`,
  both returning `bool` with descriptive `error`. `TreeMaterialStampPlan::build`
  validates all six slots once (typed catalog resolution plus
  `BotanicalMaterialCatalog::toOctreeBrush`), so repeated instances of one model
  reuse the same plan without re-resolving the binding. Preflight occurs before
  any octree mutation; stamping collects the complete flat segment list and
  radius floor once, builds one `TreeGeometry`, uses `SimpleBrush` when all six
  validated brushes are equal or one immutable `TreeMaterialBrush` otherwise,
  and issues exactly one `Octree::apply`. The optional explicit `stampMinSizeOverride`
  changes only the `Octree::apply` minimum cell size for validation-scene
  resolution (`radiusFloor` continues to derive from `params.meshMinSize`); its
  default `0` preserves existing behavior. The original raw-int `applyToOctree`
  overload remains unchanged for explicit legacy compatibility.
  `scripts/test_tree_material_stamp.sh` covers the exhaustive slot mapping,
  plan reuse/validation, capsule/floor parity, BVH/brute-force parity with scaled
  lower bounds, min-size override, 14 stamping categories and the stress report.
- `TreeHandler::applyToOctree` builds the complete tree first: one `TreeGeometry` collects every branch/root/detail capsule, one multi-input union combines them, and one AABB encloses the result. The tree octree SDF carries branches/roots; leaves remain vegetation-cluster/card representations.
- `TreeDocument` v3 (`vulkan-tree`; explicit v1/v2 and versionless legacy documents load transparently, canonical writer emits v3 with six-slot `parameters.materials`) and `FoliageDocument` v2 (`vulkan-foliage`; unchanged sidecar, populate only `parameters.foliage`) serialize botanical/root/feature/cavity/season/LOD metadata; missing tree version means implicit legacy v2 and legacy documents never infer semantic bindings. Committed production assets are v3 with preserved snapshots migrated by `scripts/migrate_tree_asset_semantic_bindings.sh`; `.vkmodel` export remains `ModelDocument` v1 with legacy material indices: procedural materials, branch/root/trunk capsules, foliage/flower/fruit ellipsoid proxies, cavity `cut` operations, impostor solids, LOD summaries in `extraFields.tree.lods` and deterministic stats/hash via `TreeExportStats`.
- `TreeValidationCatalog` exposes 30 entries x five stages (150) and seven camera presets with output paths under `assets/trees/library/<slug>/` and `assets/models/trees/library/<slug>/`; `scripts/generate_tree_assets.sh` (and `tests/tree_document_test.cpp --generate-assets/--generate-library/--generate-all`) runs the headless export pipeline without launching the app.
- See `docs/specs/procedural_tree.md`, `docs/specs/tree-document.md`, `docs/specs/foliage.md` and `docs/tree_lab_botanical_evolution.tex`.

## Phase 10 ecosystem guidance

`tree::findBiomeForests` and `findFamilyForest` accept an optional shared
`const EcosystemField*` (null by default) alongside the Phase 3 density field
and Phase 4 linear-feature clearances. With an active ecosystem field, each
candidate multiplies its existing density by the ecosystem tree-family
placement multiplier, uses the strongest enabled tree/small-tree profile
spacing, applies deterministic age-variation generation/scale guidance, and
participates in cross-family spacing. `sceneforest::BuildSettings` carries the
shared field and, when present, `OpenWorldTerrain` enables the existing
species-profile path (`useSpeciesProfiles` + mapped `familySpecies` for the
three renderer families). The nine canonical tree layers, authored `.vktree`
library, SDF/impostor/card architecture and default legacy behavior are
unchanged when the pointer is null.

## Phase 14 persistent ecological snapshot placement

`tree::findBiomeForests` and `findFamilyForest` accept an optional shared
`const EcologicalRenderSnapshot*` (null by default) after the Phase 10
`EcosystemField*`. When valid, exact persistent snapshot tree instances are
filtered by family/map volume/forest mask/slope/material/road clearance,
deterministically capped by hash/ID and emitted through the existing nine-layer
family/generation `Spot` assets and patch summaries; null preserves prior
Phase 1--10 placement exactly. `sceneforest::BuildSettings::ecologicalSnapshot`
forwards the shared snapshot from `OpenWorldTerrain` through
`BiomeForestBuilder`. The renderer never owns or mutates the ecological
simulation.
