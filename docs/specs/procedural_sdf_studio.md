# Procedural SDF Texture Studio

The **Procedural SDF Texture Studio** is the advanced form of the built-in
Procedural Texture Lab (`procedural-texture-lab` scene). It keeps the existing
113-pack catalogue, scene/viewer integration, studio lighting, presets and
GPU-only live update path, and adds a data-driven **reusable GPU SDF graph
system** with an individual authored definition for every one of the 113
source texture packs.

All evaluation, previewing and texture generation remain GPU-only. CPU code
only authors, validates, packs and uploads graph data; no intermediate CPU
mesh, heightmap, image or texture is produced.

Related: [procedural_texture_lab.md](procedural_texture_lab.md),
[procedural_materials.md](procedural_materials.md),
[procedural_texture_analysis.md](procedural_texture_analysis.md),
[`../../shaders/includes/procedural/ProceduralSdfGraph.glsl`](../../shaders/includes/procedural/ProceduralSdfGraph.glsl),
[`../../shaders/includes/procedural/README.md`](../../shaders/includes/procedural/README.md).

## Audit baseline and source data

The audit of the 113 packs confirmed all five reference maps (`COLOR`, `HEIGHT`,
`NORMAL`, `OCC`, `ROUGH`) exist for every pack and revealed known anomalies that
the studio records per definition:

- 11 packs derive `ROUGH` from an inverted `SPEC` map;
- `Grass_003/OCC.jpg` is a generated neutral white 512² fallback while the
  other maps are 1024²; `Forest_Floor_004` is 2048²; `Plaster_002` is 256²,
  `Plaster_001` is 1025² and `Azulejos_001` is 2048²;
- 10 packs have constant/near-constant height, 13 low relief, 12 uniform
  roughness, 3 flat normals and 10 where the normal carries relief absent from
  height;
- 6 packs have a visible wetness target (`Ground_Wet_Rocks_001`,
  `Mud_001`, `Ground_Wet_002`, `Ground_Wet_Pebbles_001`, `Ground_Wet_003`,
  `Alien_Flesh_002`); `Lava_005` is a non-water fluid and `Snow_001` is frozen;
- 10 catalogue subtype/description mismatches are recorded so authored graph
  geometry overrides stale family/subtype labels where needed.

`src/geometry/procedural/ProceduralTextureSourceMetrics.cpp` is generated from
`docs/specs/procedural_texture_analysis.md` and `assets/textures/README.md` by
`scripts/generate_procedural_source_metrics.py`. Each entry stores measured
albedo/palette, luminance, height, normal, occlusion and roughness metrics,
recommended technique, wetness target/category, anomaly flags and composition
notes. This is CPU authoring/validation metadata only.

## Individual 113-pack definitions

`services/ProceduralTextureStudioCatalog.hpp/.cpp` builds one cached
`ProceduralTextureStudioDefinition` per catalogue index `0..112`, in exact
`SceneMaterialTable` order. Every definition owns:

| Field | Content |
|---|---|
| identity | canonical `id`, pack name, category, subtype, description |
| source data | measured `ProceduralTextureSourceMetrics` (including anomaly flags and wetness target) |
| graph | independent `ProceduralSdfGraph` with nodes, inputs, per-node material slots, scale factors and output node |
| materials | six independent `ProceduralSdfGraphMaterial` slots (primary, secondary, joint, accent, wet/water, special/rust/crystal), each with albedo, roughness, metallic, wetness, relief scale and AO strength |
| reference maps | five `ProceduralTextureReferenceMap` records with path, role, channel semantics, resolution, SPEC-derived/generated/anomaly flags and notes |
| parameters | editable `ProceduralTextureStudioParameter` metadata for every graph node `paramsA`/`paramsB` field (node, bank, component, label, value, bounds, scale level, material) |
| quality | `ProceduralTextureQualityInfo`: tier, target/min resolution, node budget/counts, geometry/noise/CSG/realism/material counts, unique material slots, map/anomaly counts, authoring score, reference match target, validation result and summary |
| validation | `uint64_t graphHash` and validation summary |

The graphs are built from reusable per-family/subtype primitives and explicit
per-pack overrides informed by the measured metrics, settings and anomaly
flags. A CPU test checks that all 113 graph hashes are unique, all definitions
pass structural validation and all are complete (geometry, CSG, three
multi-scale noise layers, realism and at least two material slots), and that
at least 60 distinct node-op topologies occur across the packs. Wet targets
include wet-film/puddle operators, `Lava_005` includes the lava operator and
frozen snow has no wet target.

## Reusable GPU SDF graph

`src/geometry/procedural/ProceduralSdfNodeOp.hpp` defines 57 reusable node operators in
seven categories, mirrored by constants in
`shaders/includes/procedural/ProceduralSdfGraph.glsl`:

- **Domain / instancing (4):** `Transform`, `Repeat`, `Instance`,
  `ResetDomain`. These configure translation, rotation, scale, periodic warp,
  integer repetition counts, lattice/staggered/hex/radial modes and per-cell
  jitter before following primitives evaluate.
- **Geometry primitives (16):** `Sphere`, `RoundBox`, `Box`, `Ellipsoid`,
  `Capsule`, `Cylinder`, `Cone`, `Torus`, `HexPrism`, `Pebble`, `Crystal`,
  `Brick`, `Plank`, `Blade`, `Leaf`, `FracturedSolid`.
- **Periodic 3D noise (9):** `NoisePerlin`, `NoiseFbm`, `NoiseRidged`,
  `NoiseTurbulence`, `NoiseWorley`, `NoiseVoronoi`, `NoiseDirectional`,
  `NoiseAnisotropic`, `NoiseWave`.
- **Material-aware CSG (7):** `CsgUnion`, `CsgSmoothUnion`,
  `CsgIntersection`, `CsgSmoothIntersection`, `CsgSubtraction`,
  `CsgSmoothSubtraction`, `CsgMaterialUnion`.
- **Multi-scale structural displacement (5):** `Displace`, `Strata`,
  `Terrace`, `Fracture`, `Erosion` (`effects/ProcGraphEffect<Name>.glsl`,
  dispatched by `effects/ProcGraphDisplacement.glsl`).
- **Realism operators (15):** `RealismWeathering`, `RealismMoss`,
  `RealismCracks`, `RealismPuddles`, `RealismWetFilm`, `RealismRust`,
  `RealismCorrosion`, `RealismInclusions`, `RealismSediment`,
  `RealismDirectionalWear`, `RealismEdgeWear`,
  `RealismManufacturingDefects`, `RealismCavityDirt`, `RealismLava`,
  `RealismMineral` — one `effects/ProcGraphEffect<Name>.glsl` file each,
  scope-included in the shading operator branch (compiled out in the
  geometry-only variant).
- **Material assignment (1):** `MaterialTint` blends an independent material
  slot over the current result; every primitive, CSG and realism node also
  carries its own material slot.

Graphs are bounded to `kProceduralSdfGraphMaxNodes = 24` node records and six
material slots. Nodes reference earlier node indices only, giving a compact
sequential DAG with no GPU recursion. A `ProceduralSdfGraphNode` stores op,
optional `inputA`/`inputB`, material slot, scale level (macro/medium/micro),
seed, enabled flag and two `vec4` parameter banks. `ProceduralSdfGraph` stores
version/flags/output node, macro/medium/micro scale factors, six material slots
and the node list. CPU helpers provide defaults, add/remove/move,
deterministic hashing, validation/warnings/quality score and GPU packing.

### GPU evaluation

`ProceduralSdfGraph.glsl` (built from `graph/` common modules and one file per
effect in `effects/`) evaluates the graph selected by
`(useEntryGraphs, graphIndex)` directly from the binding-46 `proceduralLab`
table (`entryGraphs` or `definitionGraphs`) at tile coordinate `q`, using the
entry profile's `header.w` seed; graph evaluators take table selectors and
that seed instead of copying the 1,760-byte `ProceduralSdfGraphGpu` and
288-byte `ProceduralTextureParamsGpu` records by value on every sample. The
geometry evaluator reads node/material/profile fields directly on demand,
caches one `procGraphLocalPoint` per domain across consecutive primitives,
writes disabled/domain `vals[]` entries directly instead of pre-filling the
24-node array, and keeps a single `procGraphTileNoise` call site; the shading
value interpreter likewise accesses graph/material records in place (loading
one 64-byte node record at a time as it walks the graph). `procGraphTileNoise`
folds the Perlin/fBm/Ridged/Turbulence/Anisotropic family into one bounded
octave loop with one `procTilePerlin3` call site (and one shared
Worley/Voronoi call), while `procTilePerlin3` uses an unrolled scalar
branchless gradient-corner dot product with a precomputed seed vector. Domain wrapping
uses integer repeat counts and wrapped cell hashes, all primitive and
displacement noise use integer-periodic lattices, and every primitive SDF is
divided by the domain repeat/scale so the field stays conservative and
seamless. CSG operations preserve and blend per-node material appearance
(albedo, roughness, metallic, wetness, AO, component weights), and realism
operators apply their own material slot plus periodic weathering, cracks,
moss, rust/corrosion, inclusions, sediment, directional/edge wear, defect pits,
cavity dirt, puddles/wet film, lava glow or mineral glints.

To keep the raymarch trace module within its SPIR-V budget, the
`OCTREE_PROCEDURAL_GEOMETRY_ONLY` build reduces `ProcGraphValue` to the
structural `sd`/`mask` pair and compiles out the material/realism shading
branches; structural domain, primitive, CSG, noise and displacement nodes are
identical in trace and shading, so geometry and shading stay coherent. The
full procedural shading/water variants evaluate the complete graph with per-sample distance LOD filtering (`procGraphEvaluateStudioLod`, `procGraphTileNoiseLod`, `procEvaluateMaterial3DLod`, `procEvaluateLabSampleLod`); geometry-only trace calls keep full detail
(MaterialTint and all realism nodes included).

Both ordinary procedural brushes and the lab composition route through the
same graph evaluator in `ProceduralMaterialScene.glsl` and
`ProceduralTextureLab.glsl`:

- base brushes read `proceduralLab.definitionGraphs[base]`;
- lab composition entries read `proceduralLab.entryGraphs[i]` (the live graph
  packed from each entry, including user edits);
- empty/disabled/invalid graphs fall back to the legacy profile evaluator or
  the catalogue definition graph, so the studio never renders an undefined
  material;
- graph geometry uses the continuous-3D coordinate transform
  (`proc3CoordinateTransform`, signed frequency `lipParams.z`, local frame
  `cellOffset`) and the shared scalar true-SDF shift
  `proc3ShiftFromSignedRelief()` (asymmetric positive/negative gains multiplied
  by relief × strength plus up to four band-limited detail layers / subtype
  detail) with a conservative graph Lipschitz multiplier (`2×` the profile
  effective bound); hit normals use adaptive central differences of the
  canonical final field (`rmFinalFieldCentralNormal` / shared
  `rmIndirectGeoNormal`), and the ray-march root rejection boxes are clamped to
  the root node cube;
- graph samples are converted to `Proc3Sample` (including `emissive`) and pass
  through `proc3ApplyProfileAppearance()`, so the authored profile roles,
  roughness, metallic, water/wetness, AO, emission and lab blending/preview
  debug modes remain effective live on the Graph path; Graph geometry-only
  builds compile out shading appearance.

The ray-march root rejection boxes (`rmRootTestBox` for camera/continuation
rays and the displacement-expanded shadow root box) are clamped to the root
node cube. The graph geometry only lives inside that cube, and an exit plane
beyond it would make every child-cell exit test fail once the ray left the cube,
leaving the march to advance by a hair-length nudge per iteration until its
step budget ran out.

### Multi-scale geometry

Every definition includes explicit macro, medium and micro layers. The graph
header exposes `macroScale`/`mediumScale`/`microScale`; noise nodes are tagged
with scale level 0/1/2, structural displacement nodes contribute strata,
terracing, fractures or erosion, and realism nodes are tagged in the editor.
The builder assigns noise frequencies at three orders of magnitude and
different noise operators per family/subtype, with per-pack seeds and
parameters.

## GPU table and upload layout

The scene table at set 0 binding 46 (`ProceduralLabGpuTable`) grew from
2816 bytes to **215776 bytes**:

| Offset | Field |
|---:|---|
| 0 | 112-byte header (`header`, `background`, `backgroundResponse`, `noiseA`, `noiseB`, `mapping`, `objectInvRotation`) |
| 112 | `entries[8]` (320 bytes each) |
| 2816 | `definitionGraphs[113]` (`ProceduralSdfGraphGpu`, 1760 bytes each) |
| 201696 | `entryGraphs[8]` (`ProceduralSdfGraphGpu`, 1760 bytes each) |

`ProceduralSdfGraphNodeGpu` is 64 bytes (`code` uvec4, `paramsA`/`paramsB`
vec4, `meta` uvec4); `ProceduralSdfGraphMaterialGpu` is 32 bytes; the graph
header is `uvec4 header` (node count, base id, version, output node),
`vec4 params` (macro/medium/micro scales and flags), six materials and 24
nodes. `src/geometry/procedural/ProceduralSdfGraphGpuPack.cpp` packs deterministically with
bounds/clamps and no evaluation.

`app::ProceduralTextureLabGpu` uploads the static definition-graph block once
(or when the table is recreated) and diffs the live `entryGraphs[8]` records
so a node/parameter edit copies only changed graph records. Entries whose
graph was not explicitly edited (`graphEdited == false`) keep the existing
flat settings editor live by mapping its four colour roles and PBR response
onto graph material slots 0–4 during packing; once a user edits a graph its
material slots are authoritative.

## Authoring, editing and reuse UI

`ProceduralTextureLabWidget` (workspace title **Procedural SDF Texture
Studio**) keeps the existing library, viewport, composition, distribution,
mapping, studio lighting and material editor, and adds a **GPU SDF Graph
Studio** panel in the right drawer:

- per-pack definition inspector: id, category/subtype, quality tier, authoring
  score, node/material/map/anomaly counts, measured source metrics, wetness/
  technique data, notes, five reference maps (with resolution/SPEC/generated
  flags) and validation summary;
- graph enable toggle and reset-to-definition; graph scale sliders for macro,
  medium and micro geometry;
- searchable-by-list reusable node combobox and Add Node / Duplicate Node /
  Delete / Move Up/Down; node list with enabled toggles, scale layer and
  material slot;
- selected-node editor for op, scale layer, node material, seed, input A/B,
  both parameter banks, parameter labels and output node;
- per-node material slot editor (six slots: albedo, roughness, metallic,
  wetness);
- reuse a graph from any other pack (`Reuse Graph Source Pack` + `Load Graph
  from Pack`) and save/reload graphs through preset v3 files (v2 still loads);
- live graph validation display with errors/warnings and quality score.

Every graph edit touches the document revision and uploads only changed table
regions; no scene/octree rebuild is required for material, graph or realism
edits. Viewer shape/object transform edits still use the existing rebuild
path.

## Presets and serialization

`src/geometry/procedural/lab/LabPreset.cpp` bumps the preset format to `kLabPresetVersion = 3` and
appends per-entry graph serialization: graph version/flags/output/scales,
six materials, bounded node list (op, inputs, material, scale level, seed,
enabled flag, both parameter banks), plus `graphEdited` and `graphEnabled`.
Built-in presets are sanitized with catalogue graphs; user presets save and
restore edited graphs, node materials and graph flags. Bad magic, unsupported
versions, truncation, invalid node ops or trailing data are rejected; loading
sanitizes node counts, op ids, indices, materials, scale levels, parameters and
material colors.

## Validation

- CPU (`tests/procedural_texture_lab_test.cpp`, run by
  `scripts/test_procedural_texture_lab.sh`): 2660 checks covering graph model
  add/edit/move/hash/validation, all 113 definitions (id/name/metrics/maps/
  metadata/parameters/quality/hash uniqueness/topology diversity/wet/lava
  operators), reference-map size/SPEC/generated anomalies, graph GPU pack
  fields, all 113 definition graphs packed into the lab table, disabled/invalid
  graph fallback, preset v3 graph round-trip and deterministic packing.
- GPU/headless: the existing lab acceptance script exercises the real app
  through eight representative compositions, loaded fallback, all ten preview
  modes, live table edits without octree rebuild and shape/transform rebuilds;
  new graph records execute in both trace (geometry-only) and full shading
  shaders. `spirv-val` validates the compiled modules.
- Shader hot-path optimizations: `procTilePerlin3` precomputes wrapped integer
  cells and one seed vector, evaluates the eight corners with unrolled scalar
  `procSdfGradientCornerDot` calls and immediate mixes, and decodes the 12
  axis-plane gradients with branchless selects (identical gradient order);
  `procTileVoronoi3` hoists its three seed vectors out of the neighbour loops.
  `procGraphEvaluateGeometrySdf` uses one `procGraphTileNoise` call site,
  caches `procGraphLocalPoint` for consecutive primitives, skips the stale
  `vals[]` pre-fill, and folds Perlin-family graph noise into one octave loop.
  Octree/Lab hit normals use adaptive six-tap central differences of the
  canonical final field (`rmFinalFieldCentralNormal`/`rmIndirectGeoNormal`,
  cell/face-clamped epsilon including snow/effects/CSG/detail/displacement),
  replacing the former four-vertex tetrahedral displacement gradient and
  separate base+displacement normal split; the Lab/non-Lab displacement
  branches read packed profile fields directly rather than copying the
  288-byte `ProceduralTextureParamsGpu` by value and apply continuous
  world/local coordinates plus asymmetric/multi-scale displacement.
- SPIR-V size guards for the graph interpreter:
  flat trace <= 600,000 B, procedural trace <= 740,000 B (current sizes after
  the December 2026 true-displacement/material-category update, measured with
  `glslc --target-env=vulkan1.3 -Ishaders/includes` and the Makefile macros:
  flat trace 561,816 B, procedural trace 687,496 B, flat/procedural solid
  shade 1,369,780 / 1,560,356 B, flat/procedural water shade 1,245,916 /
  1,476,580 B, flat/procedural telemetry 647,684 / 773,396 B, procedural
  virtual trace 713,260 B; the uncompressed trace guards remain the enforced
  sizes). Flat trace remains below
  the procedural geometry-only trace; the generic Graph interpreter is
  compiled in flat modules too, while the legacy Proc3 evaluator is excluded;
  loaded-only frames still bind flat variants. The full procedural solid
  module disables the compact geometry-aware indirect branch and the
  water-only module skips Graph-backed appearance requests to stay within
  RADV/Rembrandt ACO compile limits (see the unified-surface notes).

## Limitations and notes

- Graph geometry is evaluated as a composed scalar relief field on the lab
  viewer/base procedural brush, not as separate re-stamped per-node octree CSG
  solids; per-node material identity survives within the GPU graph/CSG/shading
  evaluation and can be inspected via material/debug views.
- The studio is bounded to 24 graph nodes, six material slots, eight stored
  composition entries and four active entries by default (configurable 1..8
  via the distribution cap). Larger graphs are rejected by validation and not
  packed.
- The GPU graph Lipschitz allowance uses twice the legacy profile shift bound;
  it is conservative for the authored definitions but a hand-edited graph with
  extreme frequencies can require smaller relief values for clean marching.
- The generator/thumbnail compute stages continue to evaluate the shared
  legacy family profile adapter (`Proc3Appearance` applies profile roles and
  emission there too); live octree geometry/shading and the studio graph editor
  use the data-driven graph evaluator plus shared displacement/appearance
  injection.
- Source reference maps remain the audited five-map JPEG packs; the studio
  records but never reads back CPU image data for evaluation.
