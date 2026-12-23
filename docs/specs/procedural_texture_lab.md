# Procedural Texture Lab / Procedural SDF Texture Studio

The **Procedural Texture Lab** built-in isolated scene
(`procedural-texture-lab`) is the scene host for the **Procedural SDF Texture
Studio** (the studio workspace title): real-time composition, per-pack graph
authoring and analysis of the engine's 113 procedural materials in a neutral
studio. The GPU graph system, all 113 individual definitions, node/material
editing, realism operators and validation are documented in
[procedural_sdf_studio.md](procedural_sdf_studio.md); this document describes
the scene, viewer, composition, GPU table and integration that both share.

The scene reuses the existing procedural catalogue, settings model, GPU
evaluator, octree/raymarch geometry path, generator thumbnails and scene light
collection. It introduces no second material catalogue or generator.

## Quick start

- UI: **File → Generate Scene → Procedural Texture Lab**, or the `+`
  new-tab popup → **Procedural Texture Lab**.
- Headless:

```bash
(cd bin && VULKAN_PROCEDURAL_TEXTURE_LAB=1 VULKAN_LAB_PRESET="Rock + Moss" \
  VULKAN_BENCH_EXIT_AFTER=4 ./app)
```

The scene uses its own `ProceduralTextureLabState` document (defaults to `LabShape::Plane` with rock → sand → water biome bands) and a fixed-size
GPU composition table bound at set 0 binding 46. Leaving the tab restores the
pre-lab debug mode, raycast quality, displacement/weather/effect gates,
weather enabled state and saved live sky/cloud/atmosphere/water/wind blocks,
and clears the generator's active lab flag. Material
edits never rebuild the octree; only shape/object scale/rotation changes request
an in-place scene rebuild.

## Scene and viewer

`src/world/scenes/SceneDocumentScene.hpp` rebases layer 0 to a 512 m half-extent
root cube and stamps one viewer object at the origin with the reserved lab
brush (`makeLabBrush()` = procedural MSB | base 253). The unused Transparent
and Video layers are reset to the same cube and marked `SpaceType::Empty`, so
no stray all-INFINITY root is published in the raymarch table. Bases 254/255 are the
existing Normal/Land brush sentinels, so 253 is reserved for the lab and
`MyApp::setupTextures()` pads the material table to include material slot 253
as a valid fallback record (mapped to source layer 7). No other scene stamps
the lab brush.

Shapes (`LabShape`):

- Existing compatible TestShape geometry reused through `TestObjectCatalog`
  (which now supports an optional catalog object scale/Euler rotation):
  Cube, Torus, Cone, Cylinder, Pyramid, Rock, Tetrahedron, Octahedron,
  Dodecahedron, Icosahedron, Star Icosahedron.
- Lab-specific CPU SDF shapes: `RoundedCube`, `Plane` (the default main test
  shape: a 256 m × 8 m × 256 m slab from the shared `kLabPlaneHalfExtentXZ = 128`,
  `kLabPlaneHalfThickness = 4` and `kLabPlaneCornerRadius = 2` constants, viewed
  front-on from +Z), `Extend` (elongated rounded box, using
  `RoundedBoxDistanceFunction`) and `Sphere`. The Plane camera distance is fitted
  to all eight rotated slab corners for the default 16:9 aspect, 60-degree
  vertical FOV and a 0.82 framing margin, so the whole plane fills the view
  while staying centered horizontally.

The viewer toolbar exposes shape, object scale, Euler object rotation
(X/Y/Z), object reset, mapping scale/space, preview mode and camera reset.
The centre viewport accepts drag-to-orbit (left), wheel zoom and right-drag
object rotation. Orbit/zoom update the existing `Camera` directly; object
transform edits request a scene rebuild with `keepCamera=true`. The three
starter `BrushEntry` records default to `renderEnabled = false` (Render Brush
unchecked in the Brush Editor), and the preview controller publishes
zero-radius bounds for any entry with `renderEnabled = false`, so the lab
viewer is not covered by the brush preview overlay; enabling Render Brush or
adding a new brush restores the preview.

Lighting is an independent studio rig (`LabStudioSettings`): key/fill/rim
directional or point lights with colour/intensity/position/range or
azimuth/elevation, rig rotation, ambient colour/intensity, background and
zenith environment colours, and an optional shadow-casting gate. Point lamps
use the engine's physical inverse-power falloff
`A(d) = 1 / (kc + kl*d + kq*d*d)`; the default fill is a soft point light
(`intensity 60`, attenuation `(1, 0.04, 0.001)`, range 1000 m), not a second
key light (the earlier default `(1, 0.002, 0.00002)` at intensity 140 produced
~30x key radiance and blew out the procedural surface). The rig is applied to
the active scene's existing `lighting::LightCollection`; clouds, atmosphere
and weather transitions are disabled while the lab is active and the sky
renders a neutral gradient. No Open World, vegetation, terrain or
atmosphere systems are loaded (`globalForest=false`).

## Composition model

A composition stores up to `kLabMaxCompositionEntries = 8` entries. Each
`LabCompositionEntry` has:

- `instanceId`, `baseMaterial` (0..112), `enabled`;
- relative **coverage amount** (weight), per-entry mapping `scale`,
  `blendIntensity`, `blendSoftness`, `randomVariation`;
- **biome region** `region = [start, end]` normalized along the test plane X
  axis (0 = left, 1 = right), `regionIntensity` in [0..1] and `regionSoftness`
  in [0..1]. Default Plane composition: Rough_rock_021 [0.00–0.44],
  Sand_007 [0.34–0.76] and wet Ground_Wet_003 [0.64–1.00] with overlapping
  bands so the organic noise gives warped transitions rather than hard seams;
  `regionIntensity` scales a material inside its band and the shared
  low-frequency macro warp plus `domainWarp` / `transitionSoftness` /
  per-entry softness drive the lobe-like organic edges;
- a complete independent `ProceduralTextureSettings` record, including
  `seed`, `sdfEnabled`, `technique`, all pattern/imperfection/PBR fields and all
  internal component fractions (`primaryFraction`, `secondaryFraction`,
  `jointFraction`, `accentFraction`, `organicBlend`, `sdfRelief`).

The coverage model is deliberately separate from the internal component
fractions of each material. `src/geometry/procedural/lab/LabCompositionMath.cpp` implements the
deterministic CPU rules:

1. Active entries are enabled, have `amount > 1e-6` and `sdfEnabled == true`.
   They are sorted deterministically by descending amount (earlier index wins
   ties) and truncated to `distribution.maxActiveMaterials` (clamped 1..8).
2. Entry weights normalize their relative amounts among the selected entries
   to sum to 1. Internal fractions (`componentA`) never affect these weights.
3. `backgroundCoverage` in [0..1] is the explicit unassigned/background share.
   With no active entries background coverage is forced to 1. Otherwise
   material coverage is `1 - backgroundCoverage`. Background is a real surface
   record (albedo, roughness, metallic) participating in shading and previews.

Duplicate entries copy the complete settings record and get a new instance
id; editing a duplicate or its seed never mutates the original. Duplicates of
the same base material coexist as independent GPU profile records and
independent random seeds.

## GPU composition table (set 0 binding 46)

`ProceduralLabGpuTable` (`src/geometry/procedural/gpu_types/ProceduralLabGpuTable.hpp` and the GLSL
mirror `shaders/types/ProceduralLabGpu.glsl`) is a fixed 215776-byte std430
record (2816-byte base + graph pool):

| Offset | Field | Meaning |
|-------:|-------|---------|
| 0 | `header` (`uvec4`) | active count, distribution style, noise algorithm, distribution seed |
| 16 | `background` | background albedo RGB, background coverage |
| 32 | `backgroundResponse` | background roughness, metallic, material coverage, global mapping scale |
| 48 | `noiseA` | noise scale, frequency, octaves, persistence |
| 64 | `noiseB` | domain warp, cell jitter, contrast, transition softness |
| 80 | `mapping` | mapping space (0 world, 1 object), inverse object scale, max radial `relief*Lq` bound, max live SDF relief |
| 96 | `objectInvRotation` | inverse object rotation quaternion |
| 112 | `biome` | test-plane half span (base-coordinate units), organic boundary warp amplitude, deterministic flow time in seconds (`distribution.flowTimeSeconds`; 0 = static), reserved |
| 128 | `entries[8]` | 336 B each: 288 B packed `ProceduralTextureParamsGpu` profile + coverage control + identity/random variation + biome `region` (start/end/intensity/softness) |
| 2816 | `definitionGraphs[113]` | 1760 B each: authored per-pack `ProceduralSdfGraphGpu` |
| 201696 | `entryGraphs[8]` | 1760 B each: live (possibly edited) graph for each packed active entry |

`src/geometry/procedural/lab/LabGpuPack.cpp` packs the table deterministically from the CPU document
using the existing `packProceduralTextureParameters()` and the graph packer
(same quality preset, Lipschitz bound and cell lattice data). `src/app/controllers/ProceduralTextureLabGpu`
owns the host-visible/host-coherent buffer. Uploads are revision-gated; when a
change occurs only the changed regions — the header block, modified 336-byte
entry records, the definition-graph block when first published and modified
1760-byte entry-graph records — are copied into the persistent mapping
(`lastChangedEntries`/`lastUploadBytes` are exposed in the bottom profile
bar). No descriptor set, buffer or pipeline is rebuilt for material/graph
edits.

The table is included in `shaders/includes/SceneBindings.glsl`; the descriptor
layout, classic writes, descriptor-buffer mirrors, per-frame copies and tiled
`SceneViewRenderer` copies all include binding 46. The fixed buffer is created
once at renderer init; the table never reallocates.

## Shader evaluation (`ProceduralTextureLab.glsl`)

`shaders/includes/procedural/ProceduralMaterialScene.glsl` routes the reserved
lab brush to the new lab evaluator (shading uses `procEvaluateLabSampleLod`
  with the per-sample pixel footprint from `proc3EvaluateBrushSampleAndHeightLod` (via `procEntrySampleLod`), while
  geometry keeps full octave detail):

- **Geometry:** `procLabComputeWeights()` supplies the same spatial blend
  weights to geometry and shading. The plane coordinate along X is normalized
  by the packed test-plane half span (`proceduralLab.biome.x`) from the
  unshifted base coordinate; each entry's biome band `region` is feathered
  inward/outward by its softness and warped by the per-entry distribution
  noise (`biome.y`), multiplied by `regionIntensity`, then normalized with the
  organic distribution style. Non-zero `distribution.flowTimeSeconds` packs
  into `biome.z` and `procLabFlowOffset()` translates the evaluation/shading
  coordinate (distribution noise and material samples) over time while the
  biome band X anchor stays fixed. Empty gaps fall back to
  the background record. The raymarch field path routes through
  `procProceduralBrushGeometry()` (shared with non-Lab procedural geometry),
  applying each entry's continuous coordinate transform (`proc3CoordinateTransform`
  with signed frequency/local origin/yaw), asymmetric/multi-scale shift
  (`proc3ShiftFromSignedRelief` with up to four detail layers + subtype detail)
  and `displacementInfluence` weight coupling (`w^(1+influence)`), while
  `procLabGeometryDisplacementMeters()` remains the debug/preview helper that
  sums each active entry's true 3D SDF relief field (graph sd or
  `procMaterial3DShiftWorld` legacy fallback) at its own coordinate, scale and
  entry weight. All hot Lab helpers and graph evaluators read the
  active entries/graphs/nodes directly from the binding-46 `proceduralLab`
  table by index+seed instead of copying 336-byte entries, 288-byte profiles or
  1,760-byte graph records by value per field sample; the non-Lab profile
  branches in `rmDisplacementParams`/`rmBaseFieldExLip` likewise read only the
  needed `componentB`/`lipParams`/`header` fields from the binding-45 table
  instead of returning the 288-byte profile struct. The raymarcher uses the
  composed scalar displacement in `rmBaseFieldExLip` through a table-direct Lab
  fast path (no `RmDisplacement` materialization), a composed conservative
  Lipschitz bound and cell-boundary clamping only for graph-disabled legacy
  fallback entries (graph-backed entries evaluate the graph SDF rather than the
  legacy profile cell lattice). Normals come from adaptive six-tap central
  differences of the canonical final field (`rmFinalFieldCentralNormal`, also
  used by GI/continuation `rmIndirectGeoNormal`; cell/face-clamped epsilon and
  snow/effects/CSG/detail/displacement all included); `procTilePerlin3` uses
  branchless scalar corner-gradient dots
  with one seed vector, `procGraphTileNoise` folds the Perlin family into one
  octave loop/call site, and `procLabComputeWeights` accumulates raw weights in
  place.
- **Shading:** `procEvaluateLabSample()` / `procEvaluateLabSampleLod()`
  evaluates every active entry through `procEvaluateMaterial3D()` /
  `procEvaluateMaterial3DLod()` or Graph sample (with per-sample coordinate
  transform and distance octave filtering in the Lod path; Graph samples pass
  through shared `proc3ApplyProfileAppearance()`) and blends the actual
  physical outputs — albedo, roughness, metallic, AO, water/wet response,
  emissive, relief/height and internal component weights — plus the explicit
  background record. Normals stay the composed ray-marched final-field SDF
  normal (with the puddle flattening rule). `Proc3Sample` carries explicit
  `metallic` and `emissive` channels, blended through `CornerMix` and consumed
  by final shading and the metallic preview.
- **Distribution:** spatial weights use the existing procedural SDF noise
  library (`procTileFbm3` for Perlin fBm, `procTileVoronoi3` for Voronoi
  cells, `proc3Wave` for periodic waves) with domain warp, contrast,
  per-entry blend intensity/softness, random variation and independent seeds.
  A shared entry-independent `procLabMacroNoise` field (55% frequency,
  3-octave fBm, stronger domain warp) bends the biome bands into broad organic
  lobes while each entry's noise adds independent peninsulas; `biome.y` packs
  `clamp(0.08 + 0.20*domainWarp + 0.16*transitionSoftness, 0, 0.55)` (shader
  clamp 0.75) and the edge feather spans 0.03..0.42. The default Plane
  composition uses noise scale 0.018, domain warp 0.85, transition softness
  0.58, region softness 0.56/0.50/0.58 and blend intensity 0.72/0.72/0.78.
  Styles are Smooth, Organic, Sharp and Noise-Driven. Weights are recomputed
  from the same CPU-normalized entry weights on every sample, so geometry and
  shading always agree.
- **Mapping:** world-space mapping uses world positions; object-space mapping
  inverse-rotates/scales positions with the object transform so texture and
  distribution noise follow the object. Mapping scale applies globally and per
  entry.
- **Fallback:** when every entry has `sdfEnabled=false` (or no entries are
  active), the lab brush evaluates as disabled and the existing loaded-texture
  flat path renders the fallback lab material layer, providing a loaded-vs-
  procedural comparison path.

### Preview modes

Lab previews map to real shader debug views evaluated on the same rendered
surface:

| Lab preview | Debug mode |
|-------------|-----------|
| Final | 0 (`Default Render`) |
| Albedo | `Albedo` (4) |
| Normal | `Shading Normal` (1) |
| Height / Relief | `Lab Height / Relief` (133) |
| Roughness | `Roughness` (7) |
| Metallic | `Lab Metallic` (129) |
| Ambient Occlusion | `Ambient Occlusion` (8) |
| Material Distribution | `Lab Material Distribution` (130) |
| SDF Geometry | `Lab SDF Geometry` (131) |
| Noise Visualization | `Lab Noise Visualization` (132) |

New debug ids 129–133 were appended to both `DebugModes.glsl` and
`DebugMode.hpp`.

## Generator / active-brush integration

`ProceduralMaterialGenerator::setActiveLabComposition(bool, float)` lets the
app include the lab brush's live relief in
`hasActiveProceduralMaterials()`, `hasActiveSdfMaterials()` and
`maxSdfReliefMeters()` without touching the 113 base profiles or the cache
slots. `refreshActiveProceduralBases()` recognizes `isLabBrush()` and does not
treat it as an unresolved catalogue base. The lab scene forces the true
displacement path and finer raycast resolution (`raycastPixelSize=2`;
engine default is 4) while active, and restores saved settings/environment
on deactivation.

The generator's existing GPU thumbnails (`thumbnailDescriptorSet(base)`) and
`TextureArrayManager` loaded textures power the library's loaded-vs-procedural
comparison. The existing Procedural Materials widget remains available for
editing global per-base profiles; lab entries carry independent copies of the
same `ProceduralTextureSettings` struct and never modify those global profiles.

## UI layout

`ProceduralTextureLabWidget` is a full-window workspace active only for the
lab scene:

- **Left panel:** search (name/family/subtype), family filter, all 113
  materials with GPU thumbnails, selected loaded vs procedural comparison,
  Add to Composition (respects max 8 stored entries).
- **Centre:** large transparent 3D viewport with mouse orbit/zoom/right-drag
  object rotation; top toolbar with shape/object scale/rotation/reset, camera
  reset, mapping scale/space and preview mode.
- **Right panel (scrollable):** composition entry list with enable/duplicate/
  delete, selected entry sliders (weight, biome region drag interval + start/end and
  size/center drag inputs, biome intensity and edge softness, scale, blend
  intensity/softness, random variation, independent seed), collapsible
  Distribution/Noise/Coverage controls, Mapping/Viewer, **GPU SDF Graph
  Studio** (definition inspector, multi-scale sliders, reusable node list and
  add/duplicate/delete/reorder, selected-node op/inputs/params/material/seed
  editor, six per-node material slots, graph reuse from a library pack and
  live validation), Studio Lighting, and the complete collapsible
  selected-material parameter editor (`src/ui/widgets/ProceduralSettingsEditor`)
  exposing every `ProceduralTextureSettings` field, including the new
  **Continuous 3D Coordinates** and **True SDF Displacement** groups. The
  **Material Library / Recipes** selector is available in the Procedural
  Materials widget (`ProceduralMaterialRecipeCatalog`, 112 recipes over the 113
  base profiles + 48 expanded subtypes).
- **Biome plane controls:** the default test shape is `Plane` viewed front-on; the selected entry exposes a normalized start/end biome region drag input and dual slider, width/center drag inputs, a biome intensity slider and an edge-softness slider. Combined with the global Organic distribution style, domain warp and transition softness, these produce organic rock → sand → water transitions across the plane X axis.
- **Bottom panel:** built-in/user preset controls (load, save, save overrides,
  duplicate, delete, rename, restore defaults, randomize), preview mode,
  active/max entry count, background coverage, `[Bench]`-sourced GPU frame and
  solid/traversal/shading times, CPU update/pack/upload times, bytes/entries
  updated and status/debug info.

## Presets

`LabPreset` uses the versioned binary format `PTLABP01`, version
`kLabPresetVersion = 3` (v3 appends each entry's biome region
start/end/intensity/softness; v2 files still load with full-plane default
regions; v2 appended each entry's graph document, graph material slots and
graph edit/enable flags), implemented in `src/geometry/procedural/lab/LabPreset.cpp`. It
stores viewer shape/object transform/mapping/space, preview mode, every
distribution/noise/background field, every entry identity/coverage/blend
setting and the complete `ProceduralTextureSettings` field-by-field, the
per-entry SDF graph, plus the complete studio lighting block. Bad magic,
unsupported older/future versions, truncation, invalid enums/node ops or
trailing bytes are rejected with a diagnostic; loading sanitizes numeric
ranges, repairs graph bounds and bumps the revision. User presets are stored as
`lab_presets/<name>.ptlab` relative to the application working directory.

Eight built-in representative presets are always available: **Rock + Moss**,
**Sand + Gravel**, **Soil + Grass**, **Rock + Sand + Soil**, **Wood + Moss**,
**Metal + Rust**, **Brick + Mortar**, **Snow + Rock**. They span all four
transition styles, all three noise algorithms, 2–3 entries, object mapping,
and explicit background coverage.

## Profiling and active material cap

- The bottom bar reports actual engine GPU profiler times (frame GPU total,
  solid pass, octree traversal, shading), CPU update/pack/upload times,
  upload counts/bytes and the number of entries changed by the last upload.
- `scripts/bench_procedural_texture_lab.sh` measures real headless frame
  times for active-entry caps 1, 2, 4 and 8 using the existing `[Bench]` GPU
  timestamp report and writes JSON/log summaries under
  `logs/procedural_texture_lab/`.
- The fixed GPU loop is bounded by `kLabMaxCompositionEntries = 8`; the
  default configurable cap `maxActiveMaterials` is **4**, selected because
  representative 2–3 material compositions fit within it while limiting the
  expensive per-sample 3D evaluator loop. The cap is user-configurable 1..8
  from Distribution settings; entries above it are deterministically excluded
  by coverage amount. Run the benchmark on the host to record measured costs
  (no unverified performance numbers are hard-coded).

## Validation

- CPU: `tests/procedural_texture_lab_test.cpp` covers coverage weight
  normalization, explicit background, zero/disabled/SDF-off exclusions,
  configurable max active selection, duplicates, independent seeds, full
  parameter packing, CPU/GPU layout parity, update propagation (only modified
  entry bytes change), deterministic packing/randomization, built-in presets
  and versioned serialization/error handling, plus all 113 studio definitions,
  graph validation/hash/topology uniqueness, graph GPU packing/fallback, the
  extended table layout, biome region packing/round-trips, preset v3 biome/graph round-trips and balanced default studio fill lighting (2660 checks);
  `tests/procedural_displacement_test.cpp` additionally verifies coordinate/
  displacement encoding, final-field normals, conservative bounds, categorized
  per-material files and recipe catalogue used by Lab entries/Loaded recipes.
- GPU/headless: `scripts/test_procedural_texture_lab.sh` runs the CPU test,
  then the real app for all eight built-in compositions (validation-clean,
  screenshots saved under `logs/procedural_texture_lab/`), the loaded-fallback
  comparison, all ten shader preview modes, a live material edit confirming
  the table re-uploads without an octree rebuild, and rounded cube/plane/
  extend shape/transform rebuilds.
- `PROCEDURAL_LAB_SKIP_GPU=1` runs the CPU check only.
- Regression note: opening the Lab previously could trip the RADV GPU watchdog
  (`context is lost` / `VK_ERROR_DEVICE_LOST`). Three compounding costs caused
  the long frame: every field sample copied large graph/profile records by
  value in the unoptimized shader path; the Empty/Solid child skip used the
  scene-wide 24 m pattern displacement bound instead of the Lab relief
  (~0.95 m), defeating empty-space skipping; and because the Lab's stored
  surface AABB is the full 1024 m root cube, expanding the solid root
  rejection box by that 24 m bound made the march interval leave the root cube,
  where every child-exit plane lies behind the ray and the traversal burns its
  full 512-step displaced budget on hair-length nudges. The table-direct
  evaluator, per-material skip bound (`rmDisplacementBoundForMaterial`) and
  root-box clamp to the root node cube (`rmRootTestBox` and the shadow march)
  remove all three. The remaining per-sample cost is reduced by branchless
  unrolled Perlin corner dots, consolidated graph-noise call sites, adaptive
  central-difference final-field normals, table-direct profile reads (including
  the non-Lab branches), in-place weight accumulation and a register-based
  displaced-child skip with a vector finite check; the full Lab shader variant
  remains guarded by the 600,000 B flat / 740,000 B procedural trace limits
  (measured December 2026: flat trace 561,816 B, procedural trace 687,496 B).

### Environment overrides (headless/test)

| Variable | Effect |
|----------|--------|
| `VULKAN_PROCEDURAL_TEXTURE_LAB=1` / `VULKAN_LAB_SCENE=1` | Start the lab scene |
| `VULKAN_LAB_PRESET=<name>` | Load a built-in preset name or a user preset file `lab_presets/<name>.ptlab` |
| `VULKAN_LAB_MAX_ACTIVE=<1..8>` | Override active-entry cap |
| `VULKAN_LAB_FILL_ENTRIES=<1..8>` | Add catalogue entries until stored count reaches N |
| `VULKAN_LAB_SHAPE=<LabShape index>` | Select viewer shape |
| `VULKAN_LAB_OBJECT_SCALE=<f>` | Viewer object scale |
| `VULKAN_LAB_ROTATION="yaw,pitch,roll"` | Viewer object rotation degrees |
| `VULKAN_LAB_MAPPING_SCALE=<f>` | Global mapping scale |
| `VULKAN_LAB_OBJECT_SPACE=1` | Object-space mapping |
| `VULKAN_LAB_BACKGROUND=<0..1>` | Explicit background coverage |
| `VULKAN_LAB_LOADED=1` | Disable SDF on all entries (loaded fallback path) |
| `VULKAN_LAB_PREVIEW=<0..9>` | Preview/debug view index |
| `VULKAN_LAB_PREVIEW_SWEEP=1` | Cycle all ten shader preview modes one per ready frame (headless validation) |
| `VULKAN_LAB_STATS=1` | Log GPU table uploads (bytes/entries/timing) |
| `VULKAN_LAB_LIVE_EDIT=1` | Apply one headless live material edit and table upload |

## Limitations and notes

- Lab shading applies the same per-sample distance LOD as single-profile
  procedural materials (noise octaves fade continuously with pixel footprint;
  geometry, repetition positions and seeds are unchanged).
- Geometry composition evaluates the weighted sum of each active entry's
  graph SDF / legacy scalar relief field on the viewer object's base octree
  SDF; separate per-material solids are not re-stamped into the octree.
  Material/graph edits stay GPU-only and never require an octree rebuild.
- The experimental Shared Virtual SDF Octree controls (`docs/specs/virtual_sdf_octree.md`)
  are off by default; when enabled, their diagnostic views 138–147 (`Virtual
  SDF ...`) are available from the Debug Mode list while viewing the lab and
  work across active lab compositions.
- The lab is intended for a single viewer object and bounded entry/graph count
  (8 stored compositions, 24 graph nodes and six material slots per graph);
  the 113 global catalogue profiles remain owned by
  `ProceduralMaterialGenerator`, while the studio definitions and live edited
  entry graphs are described in [procedural_sdf_studio.md](procedural_sdf_studio.md).
