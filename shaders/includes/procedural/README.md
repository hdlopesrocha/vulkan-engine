# `shaders/includes/procedural/`

Shared procedural material definitions and 3D SDF library. Every procedural
material profile is a true volumetric 3D SDF composition of four components
(primary, secondary, joint/crevice, accent) plus a water film/puddle component
for wet profiles, evaluated live by the octree raymarcher and solid shading
path and evaluated at a representative slice by the GPU texture generator for
preview/fallback. Each material picks a composition technique (union of distinct
SDFs, intersection with a cutter/motif field, or a scalar surface shift) from
its profile (`componentB.z`). The material library contains 113 original
catalogue profiles plus 48 expanded subtype materials plus two stadium-specific
recipes, each in its own
categorized file under `materials/`; coordinates are continuous 3D functions
(world or rigid local frame) and the true-SDF displacement field supports
independent positive/negative gains and up to four band-limited detail scales.

**API reference:** [API.md](API.md)

## Modular shader layout

The procedural shader sources are split by responsibility so common code is
shared and each material/effect has its own file:

- `common/` — shared 3D SDF noise/primitives/extended primitives/Lipschitz/repeat
  libraries (`ProceduralSdf*.glsl`) and `Proc3` types/math/lattice/components/
  block/composition/displacement/subtype-detail/appearance helpers.
  [`common/README.md`](common/README.md)
- `materials/` — 14 category folders (ground, snow_ice, grass, rock, sand, mud,
  gravel, masonry, tile, wood, bark, metal, coating, organic) with one
  `Category.glsl` dispatch header + shared `Recipe.glsl` builder each, plus one
  include-guarded GLSL file per material profile (163 material files: 113
  original + 48 expanded subtypes + 2 stadium-specific recipes; 191 files total), scope-included with zero
  call/context overhead. [`materials/README.md`](materials/README.md)
- `graph/` — shared graph op ids/domain/primitives/noise/value/material-tint
  helpers. [`graph/README.md`](graph/README.md)
- `effects/` — one file per realism effect (15, scope-included shading bodies)
  and per structural displacement effect (5 callable functions + dispatcher).
  [`effects/README.md`](effects/README.md)
- `ProceduralSdf.glsl` remains the compatibility facade over the split
  `common/ProceduralSdf*.glsl` files; `ProceduralMaterial3D.glsl` owns the
  family dispatcher and `Proc3FamilyFields`, and `ProceduralSdfGraph.glsl`
  owns the bounded graph evaluator loops and dispatches to the graph/effect
  files.

## Contents

| File | Purpose |
|---|---|
| `common/` | Shared modular helpers: `ProceduralSdfNoise/Primitives/ExtendedPrimitives/Lipschitz/Repeat.glsl` and `Proc3Types/Math/Lattice/Components/Block/Composition/Displacement/SubtypeDetail/Appearance.glsl`; see [`common/README.md`](common/README.md). |
| `materials/` | 14 category folders with `Category.glsl` (selects per-profile material file, calls shared `Recipe.glsl` builder) and 163 per-material profile files (113 base + 48 expanded subtypes + 2 stadium-specific recipes; 191 GLSL files total); see [`materials/README.md`](materials/README.md). |
| `graph/` | Shared graph interpreter modules (`ProcGraphCommon`, `ProcGraphPrimitives`, `ProcGraphNoise`, `ProcGraphValue`, `ProcGraphMaterialTint`); see [`graph/README.md`](graph/README.md). |
| `effects/` | One file per realism effect (15) and structural displacement effect (5) plus `ProcGraphDisplacement.glsl`; see [`effects/README.md`](effects/README.md). |
| `ProceduralSdf.glsl` | Compatibility facade including the split `common/ProceduralSdf*.glsl` library: branchless-decode periodic 3D gradient noise/fBm (`procTilePerlin3` unrolls eight scalar `procSdfHash...` corner dots with one precomputed seed vector and immediate mixes, no lane-divergent branches; `procTileFbm3`), periodic 3D Voronoi (`procTileVoronoi3`, seed vectors hoisted out of the neighbour loops), SDF primitives (`procSdRoundBox`, `procSdSphere`, `procSdEllipsoid`, `procSdCapsule`, `procSdVerticalCapsule`, `procSdCylinder`, `procSdTorus`, `procSdHexPrism`, `procSdHexagon2`), smooth CSG operators and analytic top/AO helpers. |
| `ProceduralSdfGraph.glsl` | Data-driven GPU SDF graph interpreter (uses `graph/` common modules and effect files in `effects/`; each realism effect body is included in its operator branch scope, each structural displacement effect is a callable file dispatched by `ProcGraphDisplacement.glsl`) reading `proceduralLab.entryGraphs` / `definitionGraphs` directly from the studio table (set 0 binding 46) by `(useEntryGraphs, graphIndex, paramsSeed)` instead of passing 1.7 KB graph/288 B profile structs by value: 57 node ops across domain/instancing, 16 primitives, periodic noise, material-aware CSG, multi-scale displacement and 15 realism operators; bounded 24-node sequential evaluation, seamless integer-periodic domain wrapping, per-node materials, fragment/material blending and `ProcGraphSample`; geometry-only build compiles out material/realism branches and returns structural `sd`/`mask`; full shading builds query structural geometry through `procGraphEvaluateGeometrySdf()` so shading/realism code is not duplicated into the geometry path. The geometry evaluator reads node fields only on demand, caches one `procGraphLocalPoint` per domain across consecutive primitive nodes, writes disabled/domain entries directly instead of pre-filling `vals[24]`, and funnels all noise/displacement requests through one `procGraphTileNoise` call site; `procGraphTileNoise` folds the Perlin family into one bounded octave loop with one `procTilePerlin3` call site (and one shared Worley/Voronoi call). Requires `SceneBindings.glsl` (`proceduralLab`); included via `ProceduralMaterialScene.glsl` and `shaders/includes/surface/SurfaceRuntime.glsl` (so it is compiled into flat/geometry-only Surface Effects paths as well). |
| `ProceduralMaterial3D.glsl` | Pure binding-free true 3D composite evaluator and per-category dispatcher; shared helpers live in `common/Proc3*.glsl`, each of the 14 category dispatch headers (`materials/<category>/Category.glsl` + `Recipe.glsl`) and 163 per-material profile files live under `materials/` (included in branch scope, zero call overhead). Core evaluator: `Proc3Cell`/`Proc3Fields` (with `materialStyle`) / `Proc3Sample` (with `emissive`), integer-periodic 3D cell lattice (`proc3Cell`, gravel constant offset via `cellParams.w` bit 4), cheap analytic periodic 3D wave field (`proc3Wave`) for structural geometry plus one periodic 3D fBm for shading detail (the grain channel uses `proc3Wave1`), composition technique decoding (`proc3Technique`/`proc3SurfaceShift`; union/intersection/surface shift), 13 family recipes (Ground, Grass, Rock, Sand, Mud, Gravel, Masonry, Tile, Wood, Bark, Metal, Coating, Organic) with distinct per-component SDFs and material/colour roles (dual pebble unions, embedded stones/leaf cards/blades/chunks, brick+rivet+plate unions, motif/pattern colour masks for azulejos/patchwork/checker/plaid, terrain/slab intersections, crystal facet intersections), accent + water film/puddle compositing (`proc3BuildAccent`/`proc3BuildWater`), geometric role weighting (`proc3ComponentWeights`), `procMaterial3DSolidWorld()` (world-metre 3D solid/gap SDF for raymarch CSG), `procMaterial3DShiftWorld()` (scalar surface shift for SurfaceShift materials), scalar `procMaterial3DField()`/`procMaterial3DHeight()` slice helpers and full `procEvaluateMaterial3D()` (albedo/roughness/metallic/AO/water/wet). `OCTREE_PROCEDURAL_GEOMETRY_ONLY` compiles out the shading-only functions/fields, water mask/SDF, fBm and accent-mask writes and keeps a reduced `Proc3Fields` for the march-only trace/telemetry variant; `procEvaluateMaterial3D` builds `Proc3Fields` once for all outputs. |
| `ProceduralMaterialScene.glsl` | Scene-side bridge requiring `SceneBindings.glsl`: `proc3BrushParams()`, `proc3BrushEnabled()`, `proc3TableReliefMeters()`, `proc3WorldScale()`/`proc3TileCoord()` (legacy UV-scale base frequency), profile-aware continuous coordinate helpers `proc3ProfileWorldScale()`/`proc3ProfileTileCoord()` (signed frequency in `lipParams.z` + local rigid frame in `cellOffset`), `proc3ReliefMeters()`, effective displacement bound helpers `proc3ProfileSurfaceShiftMaxAbs()`/`proc3ProfileCsgDetailMaxAbs()`/`proc3BrushDisplacementMaxAbs()`/`proc3BrushDetailLipschitzWorld()`, table-aware `procGraphShiftWorld()`/`procGraphShiftLipschitzWorld()`/`procGraphSampleToProc3()`, `procEntryGeometrySd()`/`procProceduralBrushGeometry()` (one shared geometry call site taking table selectors+seeds rather than profile structs), `proc3Brush*` metadata helpers reading packed fields directly, `proc3DisplacementMeters()`, `procEntrySampleLod()`/`procEntrySampleAndGeoRelief()`/`procEntryRaw()`, and `proc3EvaluateBrushSampleAndHeightLod()` (fused shading sample + normalized geometry height). Reads profile table binding 45 and studio table binding 46 (definition graphs for base brushes, entry graphs for the lab). `proc3DisplacementMeters()`/the shading-sample helpers are compiled out under `OCTREE_PROCEDURAL_GEOMETRY_ONLY`; the geometry bridge and graph structural SDF remain available there. |
| `ProceduralTextureLab.glsl` | Studio composition evaluator: coverage/spatial distribution weights (`procLabComputeWeights`), mapping-space coordinates with deterministic flow offset (`procLabFlowOffset`, packed `biome.z`; biome band X stays anchored to the unshifted base coordinate), table-direct graph/legacy weighted multi-entry 3D SDF relief geometry (`procLabGeometryLipschitzWorld`; legacy cell boundary only for graph-disabled fallback entries, graph-backed entries skip the unrelated legacy lattice; the raymarch field path routes through `procProceduralBrushGeometry()` while `procLabGeometryDisplacementMeters` is defined in `ProceduralMaterialScene.glsl` as a thin wrapper over the same shared geometry loop for debug/preview callers), full shading blend (`procEvaluateLabSample` via graph samples or legacy `procEvaluateMaterial3D`, blending albedo/roughness/metallic/AO/water/wet/relief/component weights + background record), and debug helpers (`procLabDebugSample`) for distribution/noise/SDF/height previews. Entry fields are read directly from `proceduralLab.entries[i]` (no 336-byte entry copies) and `procLabComputeWeights` accumulates raw weights in place in `r.w` (no `raw[8]` scratch buffer) and masks each entry to its normalized test-plane biome band (`entries[i].region` start/end/intensity/softness) with noise-warped organic edges. Shading/debug helpers are compiled out in geometry-only trace variants; weight/geometry/Lipschitz/cell helpers remain. |
| `ProceduralTextureFields.glsl` | Binding-free generator adapter over `procEvaluateMaterial3D(p, vec3(uv, 0.5))` returning `ProcTexSample` for the surface -> normal -> preview stages and the material-picker thumbnail pass; callers declare the profile binding (`procTex` or the 253-record array). |
| `ProceduralPreview.glsl` | Shared fixed-light preview used by `ProceduralTexturePreview.comp` and `ProceduralTextureThumbnail.comp`: `kProceduralPreviewNormalScale` and `procPreviewLighting()` (normal normalization, ndl/specular, AO ambient, display gamma). |

## Notes

- The 3D definition is the single source of truth. All structural shapes are 3D
  SDF primitives/CSG on integer-periodic lattices; components are selected by
  the profile's primary/secondary/joint/accent percentages and `organicBlend`.
  No family is a painted 2D pattern or fixed-depth 2D substitute.
- Coordinates are continuous 3D functions: World space evaluates
  `q = worldPos * worldScale * |frequency|` (seamless across octree cells and
  independent of UV charts); Local space evaluates
  `q = R_y(yaw) * (worldPos - origin) * worldScale * |frequency|` using the
  material-local origin/yaw packed in `cellOffset` and the signed frequency in
  `lipParams.z` (positive = world, negative = local). The rotation is
  orthogonal so the Lipschitz scale is uniform; all noise/lattices wrap
  exactly at integer-periodic tile boundaries. The existing base world scale
  (`worldUVScale`) multiplies the profile coordinate frequency, and all
  downstream coordinate-aware code (geometry, normals, shading, LOD, cell
  boundaries, Lab, generator) uses the same transform.
- **Per-material techniques:** `componentB.z` selects `Union` (distinct SDF
  solids unioned with own colours/materials: gravel's two pebble lattices,
  leaves+soil, blades+soil, rubble/cobble stones, planks+knots, brick/rivet/
  greeble plates, terrazzo chips, organic cells/rings/plaid bars),
  `Intersection` (slabs clipped by cutters/patterns: barrel roof tiles, hex/
  octagon tiles, crystal facet planes, azulejo/patchwork motif fields) or
  `SurfaceShift` (one continuous surface offset by the signed field: plaster,
  concrete, asphalt-free coating, linoleum, sand ripples, raw grain, smooth
  bark, brushed metal). The raymarcher uses true union/carve CSG for Union and
  Intersection materials and a bounded scalar offset for SurfaceShift
  materials (`procMaterial3DShiftWorld`).
- **Water:** `surfaceA.w` (wetness) builds `Proc3Water`; recessed joints and
  shallow basins fill with a standing water puddle mask plus a thin wet film.
  Shading darkens the substrate, drops roughness toward ~0.04, lifts AO in
  puddles and exposes `Proc3Sample.water`/`wet`; `MaterialMixSample` raises
  procedural reflection strength and flattens the shading normal in puddles so
  the existing Fresnel sky reflection/specular path reads as water. Wet
  defaults cover mud/clay/slurry, wet ground, wet pebbles/rocks, wet sand and
  wet organic/flesh surfaces; dry materials have zero water.
- The octree raymarch field composes the material geometry with the base
  terrain through real union/carve CSG inside a bounded shell, so protruding
  bricks (square X/Z footprint: equal in-plane cell counts and half extents)/pebbles/leaves and carved mortar/joints change silhouettes, cast
  shadows and use the final-field normal; SurfaceShift profiles and multi-scale
  detail use the scalar `F(p) = d(p) - h(p)` path, where `h(p)` combines the
  asymmetric structural shift `clamp(-sd*1.65,-1,1)` scaled independently by
  positive/negative gains with up to four integer-periodic detail layers
  (`Proc3Displacement.glsl`) and subtype-specific anisotropic waves
  (`Proc3SubtypeDetail.glsl`). Accepted hit normals (primary, shadow, AO,
  water reflection/refraction, GI/continuation) use adaptive central differences
  of the canonical final field (`rmFinalFieldCentralNormal` /
  `rmIndirectGeoNormal`) clamped inside the owning cell. Shading uses
  `procEvaluateMaterial3D()`/Graph samples plus `proc3ApplyProfileAppearance()`
  for world-space albedo/roughness/metallic/AO/water/emission/component weights.
  The generator bakes the `z = 0.5` slice into the existing five texture arrays
  (water appears as dark, smooth, AO-open puddles) for preview/fallback only.
- `ProceduralMaterial3D.glsl` (plus its `common/Proc3*.glsl` and `materials/<category>/*.glsl` includes), `ProceduralSdfGraph.glsl` (plus `graph/` and `effects/` includes), `ProceduralTextureFields.glsl` and
  `ProceduralMaterialScene.glsl` are pure except for the binding-45 profile
  table and binding-46 studio graph table declared by `SceneBindings.glsl`; the generator compute stages bind their
  profile payloads in their own shaders rather than through
  `ProceduralTextureFields.glsl`. The normal stage and thumbnail pass share
  `ProceduralPreview.glsl`'s slope constant and preview lighting.
- Subtype ids decode `header.z` inside each family and mirror
  `src/geometry/procedural/ProceduralTextureFamily.hpp`.
- **Geometry-only variant (`OCTREE_PROCEDURAL_GEOMETRY_ONLY`)**: procedural trace and march-telemetry shaders include only the structural solid/gap path (`proc3FamilyFields` geometry outputs, `proc3BuildAccent(p,q,sdSolid,seed,bias)` SDF with wide Lipschitz crevice mask, `procMaterial3DSolidWorld`, `procMaterial3DShiftWorld`). A reduced `Proc3Fields` record and compiled-out shading-only outputs/helpers (`proc3Fbm`, `proc3BuildWater` SDF/masks, `Proc3Sample`, `proc3ReliefField`, `proc3ComponentWeights`, `procEvaluateMaterial3D`, `procMaterial3DField`/`Height`, scalar scene helpers) and bump/accent-mask/styling branches keep the trace module under its SPIR-V budget; `proc3FamilyFields` still evaluates the full structural union/intersection geometry. The Graph value interpreter is compiled out under this macro, but `procGraphEvaluateGeometrySdf()` remains available for Surface Effects Graph geometry/masks. Full procedural shading (`OctreeRaymarchShade.frag`/`OctreeRaymarchWaterShade.frag`) keeps the Graph runtime and (when legacy is enabled) the complete legacy evaluator; current base procedural variants define `OCTREE_NO_LEGACY_PROCEDURAL=1`, which excludes `ProceduralMaterial3D.glsl` / the legacy `Proc3` recipe dispatch while keeping `common/Proc3Types/Math/Lattice.glsl` and the Graph runtime. The grain channel is the analytic periodic `proc3Wave1`, leaving one 2-octave 3D fBm for detail.
- **Flat variant (`OCTREE_NO_PROCEDURAL_SDF`)**: octree flat modules exclude `ProceduralMaterialScene.glsl` and all legacy procedural (`Proc3`/`d.procedural`) branches, but **still compile the Graph interpreter** through `shaders/includes/surface/SurfaceRuntime.glsl` (included by `SurfaceEffectField.glsl` and `SurfaceEffectShading.glsl`) so Graph layers/masks, Graph-driven geometry and live Graph additional material sources work without the procedural variant. Only legacy `Proc3` is excluded from the flat path; do not describe Graph as excluded from flat variants.
- **Graph inclusion and CPU compiler:** `ProceduralSdfGraph.glsl` is included by `ProceduralMaterialScene.glsl` and by `shaders/includes/surface/SurfaceRuntime.glsl`; it requires `SceneBindings.glsl` (`proceduralLab`). The CPU compiler in `src/geometry/procedural/ProceduralSdfGraphCompiler.{hpp,cpp}` validates, dependency-prunes/remaps/compacts and deterministically packs graphs for `LabGpuPack`; graph edits only update table buffers (no shader recompilation).

- **Masonry/tile geometric irregularity:** `proc3ImperfectBlock()` (used by the masonry block branch and generic tile slabs) applies per-cell half-extent shrink, a mortar-limited center shift and one/two conservative sphere-cut chipped corners to the rounded-box SDF, plus per-cell bevel variation. It returns the shifted local coordinates so tile motifs stay attached to their tile. The chip/box fields remain bounded by the existing 2*C recipe bound (both 2-Lipschitz in cell-local coordinates and max-preserving), so `ProceduralSdfBounds::lipschitzBoundQ()` needs no heuristic increase; the GPU numerical gradient validation covers it over all 113 profiles. `src/geometry/procedural/ProceduralSdfBounds` now mirrors the shader's float32 count/rounding arithmetic (including `floor(cellY * aspect + 0.5f)`) so packed `cellParams` matches the actual `proc3Cell` shader lattice; borderline counts (e.g. Roof_Tiles_Terracotta_007 cellX=11) no longer differ between CPU and GPU.
- **Per-sample distance LOD:** `procNoiseOctaveBudget`/`procOctaveWeight` fade shading noise octaves continuously across the Nyquist band without moving frequencies/seeds. `procTileFbm3Lod`/`procTileRidged3Lod`/`procTileTurbulence3Lod`, `procEvaluateMaterial3DLod`, `procGraphEvaluateStudioLod`/`procGraphEvaluateValueLod`, `procEvaluateLabSampleLod`, `procEntrySampleLod` and `proc3EvaluateBrushSampleAndHeightLod` propagate the world pixel footprint (`rmPixelWorldSize` in `MaterialMixSample`) into q-space; geometry trace/validation/generator callers pass `qPixel = 0` for full detail. Debug view 109 reports the sample's detail-LOD value in red, geometry detail in green and octave count in blue.
- **Conservative Lipschitz metadata:** `src/geometry/procedural/ProceduralSdfBounds` derives the q-space bound `L_q` analytically from each profile recipe (warp Jacobian `1+4*pi*amount`, wave partials `(4,3,4)*(0.8/3)*2*pi*f_i`, noise bounds `PROC_LIP_PERLIN_TILE=17`/`PROC_LIP_PERLIN_3D=21.25`, Worley `1`/Voronoi edge `2`, smoothstep `1.5/|e1-e0|`, primitive bounds and smooth-CSG max-preservation) and precomputes the geometry `proc3Cell` lattice metadata. `packProceduralTextureParameters()` stores `lipParams=(L_q,1/L_q,signedCoordFreq,packedDisplacementWord)`, `cellParams=(counts,bond|warp|valid|gravelOffsetBit4)` and `cellOffset=(origin xyz,yawRad)` in the unchanged 288-byte record; displacement conservative bounds add `proc3ShiftLipschitzWorld`/`proc3DetailLipschitzWorld` effective terms (asymmetric gains, strength, multi-scale detail, coordinate frequency) to `rmDisplacementParams`/`rmDisplacementBoundForMaterial`/`rmFieldExLip`. `procMaterial3DSolidWorld()` returns `sd*tileWorld/L_q` (provably 1-Lipschitz in world metres); `procMaterial3DShiftWorld()` returns `clamp(-sd*1.65,-1,1)*reliefM` with bound `1.65*|reliefM|*L_q/tileWorld`. `proc3Wave`/`proc3Warp` reduce seed phases and sine arguments modulo 2*pi to avoid float32 phase-quantization noise. `proc3CellBoundaryDistanceFields()`/`proc3CellBoundaryDistance()` bound the next cell-face discontinuity using per-axis warped velocity bounds and, when the axial term dominates the off-diagonal warp derivative, only the forward face in the direction of travel; this avoids tiny-step crawls near behind/parallel lattice faces. Graph-backed Lab entries do not clamp against the legacy profile lattice.

## Modularization notes

- `materials/` has 14 category folders, one `Category.glsl` + `Recipe.glsl` per
  category (14 headers, 13 builders; `snow_ice` delegates to ground) and one include-guarded
  material file per profile (163 material files: 113 original + 48 expanded
  subtypes + 2 stadium-specific recipes; 191 GLSL files total). Each material file only assigns the four
  `recipeA`..`recipeD` `vec4` parameter blocks; the category builder consumes
  them, and the category header is called from the matching `if (fam == ...)`
  branch of `proc3FamilyFields()`. All material files are scope-included in
  branch scope, so the modularization emits no per-material functions/context
  copies; the compiled procedural trace measures 686,812 B under the 740,000 B
  guard, flat trace 561,816 B under 600,000 B (glslc --target-env=vulkan1.3,
  no -O, December 2026).
- Realism effect files are scope-included bodies inside the shading realism
  operator branch (full variant only); geometry-only trace/telemetry modules
  compile them out. Structural displacement effects are callable per-effect
  functions shared by both the shading and geometry evaluators through
  `ProcGraphDisplacement.glsl`.
- Every material profile has a unique parameter tuple and its own file;
  `tests/procedural_displacement_test.cpp` enforces file existence, unique
  guards, category index references and per-file parameter uniqueness. The
  CPU recipe catalogue (`ProceduralMaterialRecipeCatalog`) maps curated names
  and all 48 expanded subtypes to those files.

## Football Stadium procedural extension

| Path | Contents |
|---|---|
| `common/Proc3Math.glsl` / `common/Proc3Stadium.glsl` | `Proc3Math.glsl` owns the always-available stadium material-base mapping (`PROC3_STADIUM_MATERIAL_BASE=199`, `PROC3_STADIUM_MATERIAL_LAST=252`, `PROC3_STADIUM_PROFILE_BASE=113`, `proc3StadiumMaterialSlot`, `proc3StadiumProfileId`), so category dispatch and geometry-only traces agree. `Proc3Stadium.glsl` is the shading-only, binding-free extension keyed by the mapped profile ID 113--166; the compact RADV module includes `Proc3StadiumCompact.glsl` instead (same constants/API plus strict Nyquist filtering and compact acrylic/metallic helpers), leaving full/flat SPIR-V byte-identical (`proc3StadiumSlot`, `proc3StadiumId`, per-material microgeometry height, geometry-aware weathering from `uvec4 surfaceRuntime.y/z/w`, LED pixel/lamp emission, optical/material clamps, and `proc3ApplyProfileAppearanceScene`). Guarded out of geometry-only/flat builds so baseline geometry/fallback shaders remain byte-compatible. |
| `Proc3Appearance.glsl` (`proc3ApplyProfileAppearanceAt/Scene`) | Existing appearance refinement plus the stadium hook; `proc3ApplyProfileAppearance` keeps the waveform-compatible signature for the texture bake; `proc3ApplyProfileAppearanceScene` decodes the packed weathering controls and receives world position/normal from the live scene shading path. |
| `Proc3Composition.glsl` (`proc3EvaluateFieldsLodAt/Scene`) | Shared family evaluation with an optional scene context; `procEvaluateMaterial3DLodScene` is used only by the live solid shading path. Bake/preview calls stay scene-independent. |

The flat `OCTREE_NO_PROCEDURAL_SDF` module excludes these helpers to preserve
the cached RADV-compatible flat pipeline; its generated textures therefore
show baked albedo/roughness/height/normal/AO while geometry-aware live
weathering, optical reflection refinement, metal tint and LED emission remain
live-procedural features (documented limitation in the stadium reports).
The dedicated stadium material bases 199--252 map one-to-one to profile IDs
113--166; category dispatch selects `Stadium_Smooth_Coating` for glass/polymer/
paint/fabric/net/lamp/flower profiles, `Stadium_Brushed_Metal` for polished/
chrome/mirror profiles, `Pavement_006` for concrete paving and keeps the source
recipes for concrete/asphalt/wood/bark/grass/soil/rock/ceramic/metal panels.
Under `OCTREE_NO_LEGACY_PROCEDURAL` the live solid-shading module has no legacy
Proc3 evaluator; graph-less stadium brushes fall back to their generated cache
layer in `MaterialMixSample.glsl`, and all `definitionGraphs` lookups are
bounds-checked against the 113-entry table.
