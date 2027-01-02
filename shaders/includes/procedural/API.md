# `shaders/includes/procedural/` API

Shared true-3D procedural material evaluator. `ProceduralMaterial3D.glsl` is
binding-free and takes `ProceduralTextureParamsGpu` from
[`../../types/ProceduralTextureParamsGpu.glsl`](../../types/ProceduralTextureParamsGpu.glsl).

## Modular layout

- `common/` — shared SDF/evaluator helpers. See [`common/API.md`](common/API.md)
  (`ProceduralSdfNoise/Primitives/ExtendedPrimitives/Lipschitz/Repeat.glsl`,
  `Proc3Types/Math/Lattice/Components/Block/Composition.glsl`).
- `materials/` — 14 category folders with `Category.glsl` dispatchers +
  `Recipe.glsl` builders and 163 per-material profile files (113 base + 48
  expanded subtypes + 9 stadium-specific recipes); scope-included sub-bodies (no emitted per-material
  function signatures). See [`materials/API.md`](materials/API.md).
- `graph/` — graph op ids/domain/primitives/noise/value/material-tint. See
  [`graph/API.md`](graph/API.md).
- `effects/` — one file per realism effect (scope-included body) and per
  structural displacement effect (callable), plus `ProcGraphDisplacement.glsl`.
  See [`effects/API.md`](effects/API.md).
- `ProceduralSdf.glsl` remains a compatibility facade over the split
  `common/ProceduralSdf*.glsl` files (same functions/signatures below).

## 3D SDF primitive/noise library (`common/ProceduralSdf*.glsl`, facade `ProceduralSdf.glsl`)

- `uint procSdfHashU(uvec3 v)`, `float procSdfHash3Seeded(vec3 cell, uvec3 seedVec)`, `float procSdfHash3(vec3 cell, float seed)`, `vec3 procSdfGradientFromHash(uint h)`, `vec3 procSdfGradient3(vec3 cell, float seed)`, `float procSdfGradientCornerDot(uvec3 cellBits, uvec3 seedVec, vec3 off)`, `vec3 procSdfFade(vec3 t)`. The gradient decode is branchless scalar `OpSelect`s matching the historical 12 axis-plane gradient order: rows 0..3 are XY diagonals, 4..7 XZ, 8..11 YZ. `procSdfGradientCornerDot` hashes one prebiased corner cell with a precomputed seed vector and returns the scalar gradient dot product directly.
- `float procTilePerlin3(vec3 p, vec3 period, float seed)` — periodic 3D gradient noise. Precomputes the wrapped lattice cells/seed vector once, evaluates the eight corners as unrolled scalar `procSdfGradientCornerDot` calls with immediate `mix` combinations, and contains no lane-divergent branches; output matches the original gradient-noise order and values.
- `float procTileFbm3(vec3 p, vec3 period, int octaves, float persistence, float lacunarity, float seed)` — periodic 3D fBm.
- `float procNoiseOctaveBudget(float frequency, float qPixel)` — per-sample distance LOD octave budget: returns `1e6` when `qPixel <= 1e-7` (full detail for generator/preview/geometry), otherwise `max(log2(1/(frequency*qPixel)) + 0.5, 0)` so higher octaves fade linearly across the half-octave Nyquist band. `float procOctaveWeight(int octave, float octaveBudget)` returns `clamp(octaveBudget - octave, 0, 1)`.
- `float procTileFbm3Lod(vec3 p, vec3 period, int octaves, float persistence, float lacunarity, float seed, float octaveBudget)`, `procTileRidged3Lod(...)`, `procTileTurbulence3Lod(...)` — distance-filtered octave variants; identical to the full functions at `octaveBudget >= octaves`, never shift octave positions/frequencies.
- `ProcVoronoi3 procTileVoronoi3(vec3 p, vec3 period, float jitter, float seed)`.
- `float procSdRoundBox(vec3 p, vec3 b, float r)`, `procSdSphere(vec3 p, float r)`, `procSdEllipsoid(vec3 p, vec3 r)`, `procSdCapsule(vec3 p, vec3 a, vec3 b, float r)`, `procSdVerticalCapsule(vec3 p, float h, float r)`, `procSdCylinder(vec3 p, float h, float r)`, `procSdTorus(vec3 p, vec2 t)`, `procSdHexPrism(vec3 p, vec2 h)`, `float procSdHexagon2(vec2 p, float r)`.
- `float procOpSmoothUnion(float a, float b, float k)`, `procOpSmoothSubtraction(float a, float b, float k)`, `procOpSmoothIntersection(float a, float b, float k)` — smooth CSG kernels (convex weights => Lipschitz bound max of inputs).
- Extended conservative primitives: `procSdBox`, `procSdRoundedBox`, `procSdTaperedCapsule`, `procSdTruncatedCone`, `procSdCone`, `procSdRegularPolygon2` (folded convex half-plane field, 1-Lipschitz), `procSdRegularPolygonPrism`, `procSdRoundedPebble`, `procSdCrystal`, `procSdCurvedBlade`, `procSdFracturedSolid`, `procSdOrganicShell`. `procSdEllipsoid` is the conservative 1-Lipschitz field `(length(p/r)-1)*min(r)` (same zero set/sign as the IQ form, continuous at the centre). Layer helpers: `procSdLayerShell`, `procSdLayerUnion`, `procSdLayerSmoothUnion`, `procSdLayerIntersection`, `procSdLayerSubtract`, `procSdLayerSmoothSubtract`, `ProcSdfLayer`/`procSdfMakeLayer`/`procSdfLayerWeight`/`procSdfBlendLayers`.
- Extended noise/repetition: `procTileRidged3`, `procTileTurbulence3`, `procTileWorley3`, `procTileDirectional3`, `procAnisoFbm3`, `procAnalyticRipple`, `proc3WaveStatic`; `ProcRepeat`/`procRepeat3` (bond 0/1/2/3), `procRepeatAniso`, `ProcHexRepeat`/`procRepeatHex2`, `ProcRadial`/`procRepeatRadial2`, `procRepeatHash`, `ProcPebbleField`/`procRepeatedPebble3` (bounded neighbour search with conservative radius promotion) and `procPebbleCellSdf`.
- Conservative Lipschitz helper arithmetic (reference/validation): `procLipSmoothstep(e0,e1)` (`1.5/|e1-e0|`), `procLipWavePartial(freq)`/`procLipWaveScaled`/`procLipWave3`/`procLipWave1`/`procLipWaveStatic`, `procLipWarpJacobian(amount)` (`1+4*pi*amount`), `procLipschitzByWarp`, `procLipTileFbm3`, `procLipFbm3`, `procLipTileRidged3`, `procLipTileTurbulence3`, `PROC_LIP_PERLIN_TILE=17.0`, `PROC_LIP_PERLIN_3D=21.25`, `PROC_LIP_WORLEY3`, `PROC_LIP_VORONOI_EDGE`, `procLipDirectional3`, `procLipAnisoFbm3`, `procLipAnalyticRipple`, `procLipTaperedCapsule`, `procLipCurvedBlade`, `procLipRoundedPebble`, `procLipCrystal`, `procLipFracturedSolid`, `procConservativeStep`. The packed per-profile bound itself is computed by `src/geometry/procedural/ProceduralSdfBounds` and stored in `ProceduralTextureParamsGpu.lipParams`; the shader reads `p.lipParams.x/y`.
- Analytic top-surface helpers (`procRoundBoxTop`, `procSphereTop`, `procEllipsoidTop`, `procDomeTop`, `procBarrelTop`, `procHexTop`) and cavity helpers (`procJointAO`, `procGapAO`, `procSdfOcclusion`).

## True 3D evaluator (`ProceduralMaterial3D.glsl` dispatcher, `common/Proc3*.glsl`, `materials/<category>/*.glsl`)

| Type | Fields |
|---|---|
| `Proc3Cell` | `vec3 local`, `vec3 cell`, `float hash`, `float hash2`, `float edge` |
| `Proc3Fields` | `float sdSolid`, `float sdAccent`, `float sdWater`, `float accentMask`, `float gapEstimate`, `float bump`, `float cellHash`, `float macro`, `float accentBias`, `float secondaryMix`, `float jointMask`, `float strata`, `float motif`, `float waterMask`, `float wetMask`, `vec4 materialStyle` = roughness/AO/emissive/contrast biases (geometry-only variants keep the reduced subset `sdSolid`/`sdAccent`/`macro`/`accentBias`) |
| `Proc3Sample` | `float height`, `float relief`, `vec3 albedo`, `float roughness`, `float metallic`, `float ao`, `float primaryWeight`, `float secondaryWeight`, `float jointWeight`, `float accentWeight`, `float water`, `float wet`, `vec3 emissive` |

- `vec4 proc3NormalizedPct(const ProceduralTextureParamsGpu p)` — normalized `componentA` percentages with a safe fallback.
- `const int PROC3_TECH_UNION / PROC3_TECH_INTERSECTION / PROC3_TECH_SURFACE_SHIFT` — composition technique ids packed in `componentB.z`: `0` union of distinct SDF solids/components, `1` intersection with cutter/motif fields, `2` scalar surface shift.
- `int proc3Technique(const ProceduralTextureParamsGpu p)` / `bool proc3SurfaceShift(const ProceduralTextureParamsGpu p)` — decode the per-material composition technique.
- `float proc3Wave(vec3 q, vec3 freq, float seed)`, `proc3Wave1(vec3 q, float freq, float seed)` — cheap analytic periodic 3D wave field (integer frequencies, three cross-coupled integer-harmonic sine terms). Constant seed phases and each sine argument are reduced modulo `2*pi` before evaluation to avoid float32 phase-quantization noise. `proc3Warp(q, amount, seed)` uses the same phase reduction.
- `float proc3Fbm(vec3 q, float freq, int octaves, float seed)` — periodic 3D fBm reserved for shading detail/colour/roughness breakup; compiled out under `OCTREE_PROCEDURAL_GEOMETRY_ONLY`.
- `float proc3FbmLod(vec3 q, float freq, int octaves, float seed, float qPixel)` — distance-filtered fBm twin; `qPixel <= 0` keeps full detail.
- `float proc3DetailLod01(const ProceduralTextureParamsGpu p, float worldScale, float pixelWorld)` — normalized 0..1 detail-LOD payload used by debug view 109.
- `vec3 proc3Warp(vec3 q, float amount, float seed)` — periodic 3D domain warp using the analytic waves.
- `Proc3Cell proc3Cell(vec3 q, vec3 counts, int bond, float seed)` — integer-periodic 3D cell lattice (`bond`: 0 regular, 1 3D interleaved running bond with alternating Y layers shifted by half a brick in both X and Z so all faces stagger, 2 third-row stagger), wrapped cell hashes and local coordinates in `[-0.5,0.5]^3`.
- `Proc3Accent proc3BuildAccent(const ProceduralTextureParamsGpu p, vec3 q, float sdSolid, float seed, float bias)` — accent blob mask/SDF from percentage-calibrated 3D wave threshold biased by a wide `smoothstep(-0.12,0.23,sdSolid)` crevice mask (bound slope 4.286; keeps the accent geometry Lipschitz).
- `Proc3Water proc3BuildWater(const ProceduralTextureParamsGpu p, vec3 q, float sdSolid, float gapMask, float seed)` — per-profile water film/puddle response from `surfaceA.w` (wetness): `sd` is the signed water fill SDF (negative in water), `mask` the standing puddle coverage and `film` the thin wet sheen (shading-only fields). Fills recessed joints/cracks and shallow basins; puddle/pourous families get standing water, glazed/metal/organic surfaces a thin sheen.
- `float proc3ImperfectBlock(vec3 local, vec3 halfExtent, float bevelR, float hash1, float hash2, float jointWidth, float erosion, out vec3 outLocal)` — per-cell masonry-brick/tile-slab helper: shrinks half extents, shifts the unit inside the existing mortar allowance, varies bevel per cell and carves one/two conservative sphere corner chips with true SDF `max()` cuts; 2-Lipschitz in cell-local coordinates so the existing `2*C` recipe bound holds. Returns shifted local coordinates for motif alignment.
- `Proc3Fields proc3FamilyFields(const ProceduralTextureParamsGpu p, const vec3 q)` — dispatches all 13 families through `proc3Evaluate<Category>Category()` / category `Recipe.glsl` builders and the selected per-material `recipeA..D` profile file with explicit per-material SDF composition: union of distinct component SDFs (dual pebble lattices, bricks+rivets+plates, soil+leaf cards+stones, soil+blade capsules, plates+chunks, terrazzo chips, etc.), intersection of slabs with cutters/pattern SDFs (barrel/hex/octagon tiles, crystal facet planes) and scalar surface shifts (plasters, sand ripples, linoleum, raw wood grain, linoleum checker motif). Masonry bricks use square X/Z cell counts and block half-extents (square footprint in plan; Y keeps the stacked brick height); `src/geometry/procedural/ProceduralSdfBounds::cellLattice` mirrors the same lattice. Returns structural SDFs, accent/water SDFs and masks, geometric secondary/joint/strata/motif masks and optional bump feature. Under `OCTREE_PROCEDURAL_GEOMETRY_ONLY` the geometry solid/accent SDF and macro values are produced while shading-only fields, water SDF, bump and mask writes are compiled out.
- Structural/role notes: gravel uses a constant per-profile pebble flatten vector (`0.86,0.68,0.82`; subtype 1 `0.78,0.55,0.82`) so pebble radii are constant within each repeated candidate; azulejo/patchwork geometric motif uses four petal-lobe circles (no singular `atan`/`cos(4*atan)` near the tile centre) plus ring/diamond/corner smoothstep relief.
- `float proc3ReliefOfFields(const ProceduralTextureParamsGpu p, const Proc3Fields f)` — shared signed normalized relief helper in `[-1,1]`, positive outward (geometry-only variant ignores shading bump; full variant adds bump).
- `float proc3ReliefField(const ProceduralTextureParamsGpu p, const Proc3Fields f)` — shading-variant wrapper returning `proc3ReliefOfFields` (compiled out under `OCTREE_PROCEDURAL_GEOMETRY_ONLY`).
- `vec4 proc3ComponentWeights(const ProceduralTextureParamsGpu p, const Proc3Fields f)` — resolved `(primary, secondary, joint, accent)` weights from the component percentages, geometric `secondaryMix` mask, resolved `jointMask` and organic mixing (full/shading variants only).
- `bool proc3CellLattice(const ProceduralTextureParamsGpu p, out vec3 counts, out int bond, out vec3 offset, out bool useWarp)` — decode the precomputed geometry cell lattice from `cellParams` (false for continuous recipes); `offset` is returned as zero and `cellParams.w` bit 4 marks the legacy constant gravel lattice offset observed by `proc3CellBoundaryDistanceFields()` (the `offset` argument is ignored there as well; `cellOffset` is the material-local coordinate origin/yaw).
- `float proc3CellBoundaryDistanceFields(vec3 counts, int flags, vec3 offset, float warpShape, uint headerSeed, const vec3 q, const vec3 dq)` — scalar-field form of the cell-face clamp that avoids copying the 288-byte profile record when the caller already reads the packed table fields. Computes the warped cell coordinate `c=(w(q)+offset)*counts`, per-axis velocity bounds `counts_i*(|dq_i| + 2*pi*amount*(|dq_j|+|dq_k|))`, and the time to the next integer face in the direction of travel when the axial term dominates the off-diagonal warp derivative; otherwise it conservatively uses the nearer face in either direction. Returns 0 on a face; the march nudges across and compares signs. Forward-face distance and per-axis velocity prevent a ray parallel or just-behind a cell plane from crawling through tiny clamped steps.
- `float proc3CellBoundaryDistance(const ProceduralTextureParamsGpu p, const vec3 q, const vec3 dq)` — profile wrapper that extracts `cellParams`/`cellOffset`/`shapeB.y`/`header.w` and calls `proc3CellBoundaryDistanceFields()`.
- `float proc3LipschitzBound(const ProceduralTextureParamsGpu p)` — returns the packed `max(lipParams.x, 1e-4)` bound (computed analytically by `src/geometry/procedural/ProceduralSdfBounds`).
- `float proc3FamilySd(const ProceduralTextureParamsGpu p, vec3 q)` — shared structural family SDF `min(sdSolid, sdAccent)` used by both `procMaterial3DSolidWorld` and the graph/legacy geometry bridge (one static evaluator call site).
- `float procMaterial3DSolidWorld(const ProceduralTextureParamsGpu p, const vec3 q, const float tileWorld)` — world-metre signed field normalized to be conservatively 1-Lipschitz: `min(sdSolid,sdAccent) * tileWorld / L_q` (`L_q = lipParams.x`). Negative = solid component volume, positive = joint/gap void; used by the raymarcher's CSG shell composition.
- `float procMaterial3DSolidLipschitzWorld(const ProceduralTextureParamsGpu p, const float tileWorld)` — returns 1.0 (the normalized solid field bound).
- `float procMaterial3DShiftWorld(const ProceduralTextureParamsGpu p, const vec3 q, const float tileWorld, const float reliefM)` — world-metre scalar surface-shift displacement `clamp(-min(sdSolid,sdAccent)*1.65,-1,1)*reliefM` for `SurfaceShift` materials (`componentB.z == 2`).
- `float procMaterial3DShiftLipschitzWorld(const ProceduralTextureParamsGpu p, const float tileWorld, const float reliefM)` — its world-space Lipschitz bound `1.65*|reliefM|*L_q/tileWorld`.
- `float procMaterial3DShiftField(const ProceduralTextureParamsGpu p, const vec3 q)` — normalized scalar relief helper available in both variants.
- `float procMaterial3DField(const ProceduralTextureParamsGpu p, const vec3 q)` — scalar normalized relief field used only by slice/preview and raster fallback helpers; compiled out under `OCTREE_PROCEDURAL_GEOMETRY_ONLY`.
- `float procMaterial3DHeight(const ProceduralTextureParamsGpu p, const vec3 q)` — normalized `0.5 + 0.5 * relief` height (full/shading variants only).
- `Proc3Sample proc3EvaluateFieldsLod(const ProceduralTextureParamsGpu p, const Proc3Fields f, const vec3 q, float qPixel)` — shading-only body shared by legacy/Lab samples: derives component weights/relief from the single `Proc3Fields` evaluation, applies fBm/wave detail-LOD noise, composes albedo, height, roughness, metallic, AO, water/wet response and component weights, applies `f.materialStyle` modulation and `Proc3Sample.emissive`, and finishes with `proc3ApplyProfileAppearance(p, s, q, qPixel)`. `Proc3Sample procEvaluateMaterial3DLod(const ProceduralTextureParamsGpu p, const vec3 q, float qPixel)` wraps it with `proc3FamilyFields`; `Proc3Sample procEvaluateMaterial3D(p,q)` is the full-detail wrapper (`qPixel = 0`). Compiled out under `OCTREE_PROCEDURAL_GEOMETRY_ONLY`.

## GPU SDF graph (`ProceduralSdfGraph.glsl` + `graph/` + `effects/`)

Per-effect files: 15 realism bodies in `effects/ProcGraphEffect*.glsl`
(Weathering, Moss, Cracks, Puddles, WetFilm, Rust, Corrosion, Inclusions,
Sediment, DirectionalWear, EdgeWear, ManufacturingDefects, CavityDirt, Lava,
Mineral) are included in operator branch scope; 5 structural displacement
effects (`ProcGraphEffectDisplace/Strata/Terrace/Fracture/Erosion.glsl`) are
callable through `procGraphDisplacementDelta()` in `effects/ProcGraphDisplacement.glsl`.

- Constants: `PROC_GRAPH_MAX_NODES = 24`, `PROC_GRAPH_NO_INPUT = 0xFFFFFFFFu`, op ids `PROC_GRAPH_OP_*` 0..56 matching `src/geometry/procedural/ProceduralSdfNodeOp.hpp`.
- `struct ProcGraphDomain { vec3 offset; vec3 rotation; vec3 repeat; float scale; float warp; float jitter; float mode; float phase; float seed; }`; `ProcGraphDomain procGraphResetDomain()`, `vec3 procGraphRotateEuler(vec3 p, vec3 r)`, `vec3 procGraphLocalPoint(const ProcGraphDomain d, vec3 q, out float cellHash)` — periodic cell wrapping, staggered/hex/radial modes, per-cell hash/jitter, warp, Euler rotation and scale.
- `float procGraphPrimitive(uint op, vec3 p, vec4 a, vec4 b, float seed)` — SDF dispatch for Sphere/RoundBox/Box/Ellipsoid/Capsule/Cylinder/Cone/Torus/HexPrism/Pebble/Crystal/Brick/Plank/Blade/Leaf/FracturedSolid.
- `float procGraphTileNoise(uint op, vec3 q, vec3 freq, float octaves, float jitter, float seed)` — periodic Perlin/fBm/Ridged/Turbulence/Worley/Voronoi/Directional/Anisotropic/Wave noise in [-1,1]. Perlin/fBm/Anisotropic/Ridged/Turbulence (and the unknown-op Perlin fallback) share one bounded octave loop with a single `procTilePerlin3` call site; Worley and Voronoi share one `procTileVoronoi3` call site (whose hash seed vectors are precomputed once outside the 3×3×3 neighbour loops).
- `float procGraphTileNoiseLod(uint op, vec3 q, vec3 freq, float octaves, float jitter, float seed, float qPixel)` — distance-filtered graph noise: fBm/anisotropic/ridged/turbulence use the octave-budget variants and single-octave operators fade their amplitude across the Nyquist band; geometry-only builds and `qPixel <= 0` keep the full function.
- Geometry-only build (`OCTREE_PROCEDURAL_GEOMETRY_ONLY`): `struct ProcGraphValue { float sd; float mask; }` and the full value interpreter (`procGraphEvaluateValue*`/`procGraphEvaluateStudio*`) is compiled out; `procGraphEvaluateGeometrySdf()` remains. Full build: `ProcGraphValue` adds `height`, `albedo`, `roughness`, `metallic`, `wetness`, `ao`, `water`, `wet`, `weights` and `ProcGraphSample` carries the public sample fields (`sd`, `validity`, albedo/PBR, water/wet, height, primary/secondary/joint/accent weights).
- `OCTREE_NO_PROCEDURAL_SDF` does **not** remove this file from flat modules: `shaders/includes/surface/SurfaceRuntime.glsl` includes it, so flat/geometry-only octree modules compile the Graph runtime; only legacy `Proc3` is excluded (`OCTREE_NO_LEGACY_PROCEDURAL` in base procedural variants and `OCTREE_NO_PROCEDURAL_SDF` in flat variants).
- All graph evaluators index `proceduralLab.entryGraphs[graphIndex]` or `proceduralLab.definitionGraphs[graphIndex]` (binding 46) using `(bool useEntryGraphs, int graphIndex, uint paramsSeed, ...)` instead of taking a 1,760-byte `ProceduralSdfGraphGpu` and a 288-byte `ProceduralTextureParamsGpu` by value. The geometry evaluator loads individual node fields on demand; the shading value interpreter loads one 64-byte node record per loop iteration, while material-slot reads and all legacy profile fallbacks read the tables in place. This removes giant per-sample struct copies in the unoptimized GLSL path; `paramsSeed` is the profile `header.w` used for per-instance node seeds. Callers must have `SceneBindings.glsl` (`proceduralLab`) in scope; `ProceduralSdfGraph.glsl` is included by `ProceduralMaterialScene.glsl` and `shaders/includes/surface/SurfaceRuntime.glsl`.
- `ProcGraphValue procGraphEvaluateValue(bool useEntryGraphs, int graphIndex, uint paramsSeed, vec3 q)` / `ProcGraphValue procGraphEvaluateValueLod(useEntryGraphs, graphIndex, paramsSeed, q, float qPixel)` (full-build variants only; compiled out under `OCTREE_PROCEDURAL_GEOMETRY_ONLY`) — sequential 24-node interpreter: domain state, primitive material values, noise/displacement, CSG union/smooth/intersection/subtraction/material-aware blending, realism operators (weathering/moss/cracks/puddles/wet film/rust/corrosion/inclusions/sediment/directional/edge wear/manufacturing defects/cavity dirt/lava/mineral) and MaterialTint; returns output node value (empty graph returns neutral outside). The Lod twin filters noise octaves by `qPixel`; the plain wrapper passes `qPixel = 0` (geometry/trace/GPU validation path unchanged).
- `float procGraphEvaluateSdf(useEntryGraphs, graphIndex, paramsSeed, q)` — structural signed distance (tile units, negative inside) used by geometry displacement/normals in both variants; returns `1.0` for an empty graph and otherwise delegates to `procGraphEvaluateGeometrySdf()`, so trace and shading geometry share one implementation.
- `float procGraphEvaluateGeometrySdf(useEntryGraphs, graphIndex, paramsSeed, q)` — structural SD result for geometry queries in all variants without inlining the shading/realism interpreter. It evaluates the 24-node loop directly: disabled/domain nodes write `1.0`, consecutive primitive nodes reuse one cached `procGraphLocalPoint` result (the same domain until a domain node resets it), node fields are loaded on demand instead of copying the 64-byte node record, and all noise/displacement requests share one `procGraphTileNoise` call site so the NIR inliner sees one noise body.
- `ProcGraphValue procGraphMaterialValue(useEntryGraphs, graphIndex, uint mat, float sd)` / `void procGraphBlendMaterial(inout ProcGraphValue v, useEntryGraphs, graphIndex, uint mat, float t)` — full-build material-slot initialization and blending reading the six graph material slots from the table.
- `ProcGraphSample procGraphEvaluateStudio(useEntryGraphs, graphIndex, paramsSeed, q)` / `procGraphEvaluateStudioLod(useEntryGraphs, graphIndex, paramsSeed, q, qPixel)` — full shading sample (Lod twin applies per-sample octave filtering); invalid/empty graph returns `validity = 0` with neutral fallback metadata (full variant only; callers perform the legacy-profile fallback themselves).

## Shared material-category call contract (`materials/<category>/Category.glsl`)

`Proc3Fields proc3FamilyFields(const ProceduralTextureParamsGpu p, const vec3 q)`
calls `proc3Evaluate<Category>Category(p, q, wq, seed, rows, aspect, jw, bevel,
erosion, erg, f)` from the matching family branch. Each category header selects
one material file by expanded subtype or base index into scope, assigning
`vec4 recipeA..recipeD`, then `Recipe.glsl` builds the category geometry/masks
and mutates `Proc3Fields f`. Categories: `ground`, `snow_ice` (delegated from
ground), `grass`, `rock`, `sand`, `mud`, `gravel`, `masonry`, `tile`, `wood`,
`bark`, `metal`, `coating`, `organic`.

## Scene bridge (`ProceduralMaterialScene.glsl`)

Requires `SceneBindings.glsl` (`proceduralMaterialParams[]` at set 0 binding 45, `ubo`, `BrushIndex.glsl`).

- `ProceduralTextureParamsGpu proc3BrushParams(int brush)` — profile lookup by `brushBaseIndex(brush)` (lab returns `proceduralLab.entries[0].params`).
- `bool proc3BrushEnabled(int brush)` — true for a procedural brush whose profile has `componentB.w > 0.5`; reads the packed table field directly for ordinary brushes and `procLabActiveCount() > 0` for lab.
- `float proc3WorldScale(vec2 uvScale, float contributionScale)`, `vec3 proc3TileCoord(vec3 worldPos, vec2 uvScale, float contributionScale)` — base world-anchored isotropic 3D tile coordinate (`worldPos * worldScale`) before profile coordinate controls; profile-aware `proc3ProfileWorldScale(p, uvScale, contributionScale)` and `proc3ProfileTileCoord(p, worldPos, uvScale, contributionScale)` apply `lipParams.z` signed frequency and local frame; all scene geometry/shading/Lab/graph paths use the profile transform.
- `proc3ProfileSurfaceShiftMaxAbs(p, reliefMeters)`, `proc3ProfileCsgDetailMaxAbs(p, reliefMeters)`, `proc3BrushDisplacementMaxAbs(brush, uvScale, contributionScale)`, `proc3BrushDetailLipschitzWorld(brush, uvScale, contributionScale)` — effective conservative displacement maxima/Lipschitz term for asymmetric gain/strength/multi-scale detail and coordinate frequency (used by `RmDisplacement` bounds, `rmDisplacementBoundForMaterial`, `rmFieldExLip`).
- `float proc3ReliefMeters(const ProceduralTextureParamsGpu p)` — `componentB.y * shapeD.w * shapeB.w` physical amplitude (metres).
- `float proc3TableReliefMeters(int base)` — same relief expression read directly from `proceduralMaterialParams[base]` without copying the 288-byte profile.
- `float proc3DisplacementMeters(int brush, vec3 worldPos, vec2 uvScale, float contributionScale)` — signed world-space 3D SDF displacement (full/shading variants only; compiled out under `OCTREE_PROCEDURAL_GEOMETRY_ONLY`); lab sums weighted per-entry shifts, ordinary brushes use the definition graph when present and fall back to `procMaterial3DShiftWorld`, all through the shared `procProceduralBrushGeometry()` helper without building profile/displacement structs for the Lab path.
- `float procGraphShiftWorld(bool useEntryGraphs, int graphIndex, uint paramsSeed, vec3 q, float reliefMeters)` / `float procGraphShiftLipschitzWorld(bool hasGraph, float Lq, float tileWorld, float reliefMeters)` — graph relief conversion and conservative 2× legacy Lipschitz allowance; missing graphs fall back to the legacy shift/bound.
- `float procEntryGeometrySd(bool allowGraph, bool useEntryGraphs, int graphIndex, uint paramsSeed, vec3 q)` — one tile-space structural field call site: table graph `procGraphEvaluateGeometrySdf(useEntryGraphs, graphIndex, paramsSeed, q)` when a graph is present and allowed, else legacy `proc3FamilySd()` loaded from the table entry/profile only on that fallback.
- `void procProceduralBrushGeometry(int material, uint ppSeed, vec3 p, vec2 uvS, float contributionScale, float matBand, bool shift, bool allowNonLabGraph, out float shiftWorld, out float rawSd)` — unified per-entry geometry evaluator used by Lab relief, non-Lab SurfaceShift/CSG fields and `proc3DisplacementMeters`; Lab reads entry fields/weights directly from `proceduralLab.entries[i]` (no 336-byte entry copy), skips zero-weight/zero-relief entries, passes per-entry `params.header.w` seeds, and computes `shiftWorld`/`rawSd` from one shared graph/legacy call site. Non-Lab callers likewise read `componentB`/`lipParams`/`header` fields directly from `proceduralMaterialParams[base]` instead of copying the 288-byte profile struct.
- `float proc3BrushReliefMeters(int brush)`, `float proc3BrushShiftLipschitzWorld(int brush, vec2 uvScale, float contributionScale)`, `bool proc3BrushIsSurfaceShift(int brush)`, `float proc3BrushCellBoundaryDistance(int brush, vec3 worldPos, vec3 worldDir, vec2 uvScale)` — unified per-brush geometry metadata helpers (lab composition or direct table reads for ordinary profile/graph dispatch).
- `Proc3Sample proc3EvaluateBrushSampleAndHeightLod(int brush, vec3 worldPos, vec2 uvScale, float contributionScale, float pixelWorld, out float geoHeight)` — full shading sample plus normalized 0..1 geometry height from one procedural evaluation (graph or legacy fields); Lab composes all active entries with weights, ordinary brushes pass through the single entry. `Proc3Sample proc3EvaluateBrushSample(int brush, vec3 worldPos, vec2 uvScale, float contributionScale)` is the full-detail wrapper (`pixelWorld = 0`).

## Continuous coordinates, displacement and appearance helpers (`common/Proc3Displacement.glsl`, `Proc3SubtypeDetail.glsl`, `Proc3Appearance.glsl`)

- `proc3CoordinateTransform`, `proc3CoordinateTransformFields`, `proc3CoordinateDirection`, `proc3CoordinateWorldScaleField`, `proc3CoordinateFrequency`: World (`lipParams.z > 0`) is `q = p * worldScale * freq`; Local (`lipParams.z < 0`) is `q = R_y(cellOffset.w) * (p - cellOffset.xyz) * worldScale * freq` (orthogonal rotation, uniform metric).
- `proc3DecodeDisplacement`, `proc3AsymmetricGain`, `proc3DisplacementInfluence`, `proc3DetailHeight`, `proc3DetailDisplacementMeters`, `proc3DetailLipschitzWorld`, `proc3ShiftFromSignedRelief`, `proc3ShiftLipschitzWorld`, `proc3ShiftMaxAbs`, `proc3DetailMaxAbs`: 24-bit word in `lipParams.w` (gains 0..2 in 4 bits each, strength 0..1.5, detail scale pow2 0.25..3.36, noise 0..1, scales 1..4, influence 0..1; zero word = legacy defaults); structural shift `clamp(-sd*1.65,-1,1)` uses independent positive/negative gains plus up to 4 integer-periodic detail layers (`PROC3_DETAIL_AMPLITUDE = 0.24`) and subtype anisotropic detail; all max/Lipschitz bounds are conservative and include coordinate frequency.
- `proc3SubtypeFeatureParams`, `proc3SubtypeDetailHeight`, `proc3SubtypeDetailLipschitzQ`: per-family/subtype integer-periodic anisotropic detail waves and conservative q-space bound.
- `Proc3Sample proc3ApplyProfileAppearance(ProceduralTextureParamsGpu p, Proc3Sample s, vec3 q, float qPixel)` (full build only): profile-role albedo/contrast, spatially varying roughness, metallic/glaze, cavity AO, wet film/puddles and lava/crystal emission; shared by legacy `proc3EvaluateFieldsLod()` and Graph sample conversions in `ProceduralMaterialScene.glsl`.
- `Proc3Fields.materialStyle` (full build): `(roughnessBias, aoBias, emissiveBias, contrastBias)` authored by category builders; `Proc3Sample.emissive` carries linear emission into `MaterialMixSample` `CornerMix.emissive`.

## Preview lighting (`ProceduralPreview.glsl`)

- `const float kProceduralPreviewNormalScale = 0.016` — shared height-gradient slope factor for the generator normal stage and thumbnail normal derivation.
- `vec3 procPreviewLighting(vec3 albedo, vec3 normalEncoded, float roughness, float ao)` — fixed studio light (normalized encoded normal, diffuse + roughness-dependent specular + AO ambient) with display gamma; shared by `ProceduralTexturePreview.comp` and `ProceduralTextureThumbnail.comp` so the full preview and 64x64 material-picker sample match.

## Generator adapter (`ProceduralTextureFields.glsl`)

- `struct ProcTexSample { float height; vec3 albedo; float roughness; float ao; }`
- `ProcTexSample procEvaluateTexture(const ProceduralTextureParamsGpu p, vec2 uv)` — binding-free helper evaluating `procEvaluateMaterial3D(p, vec3(uv, 0.5))` and clamping to the generator's channel ranges (water shows up as darkened, low-roughness, AO-open reflective puddles in the baked maps/preview). The surface/normal/preview compute stages bind `procTex` via `../../ssbo/ProceduralTextureParams.glsl`; the thumbnail pass binds the full 253-record profile array and evaluates every base in one dispatch.

## Contracts

- `q` is the continuous 3D material coordinate: World `worldPos * worldScale * |frequency|` or Local `R_y(yaw) * (worldPos - origin) * worldScale * |frequency|` (signed `lipParams.z`, local frame `cellOffset`, profile `coordinateFrequency`); every family cell lattice and noise uses integer periods so the 3D material tiles seamlessly in all three axes.
- Percentages in `componentA` are normalized by `proc3NormalizedPct`; primary/secondary split the solid area, joint owns recessed gaps (geometric `jointMask`), accent scales its 3D blob coverage, and `componentB.x` (`organicBlend`) widens/noise-perturbs boundaries. `componentB.z` selects the composition technique (`0` union, `1` intersection, `2` surface shift).
- Geometry CSG evaluated by `procMaterial3DSolidWorld` and shading sampled by `procEvaluateMaterial3D` use the same `Proc3Fields` composition; `componentB.y` is the physical shell/relief depth in metres scaled by `relief * bumpAmplitude`. Union/Intersection materials are unioned/carved by the raymarcher with the base terrain inside `|d_base| <= R`, producing true silhouette/overhang geometry; SurfaceShift materials use `procMaterial3DShiftWorld` as a bounded scalar offset of the base field.
- **Conservative Lipschitz contract:** every recipe contribution is covered by `src/geometry/procedural/ProceduralSdfBounds::lipschitzBoundQ()` (domain-warp Jacobian, periodic wave partials, noise/Worley/fBm bounds, cell scaling, smoothstep weak slopes, primitive bounds, smooth-CSG max-preservation and accent transition). The 1-Lipschitz normalized solid field and the shift bound are consumed by `rmFieldExLip()`; material cell faces (discontinuities of `proc3Cell` local/hash) are clamped by `proc3CellBoundaryDistanceFields()`/`proc3CellBoundaryDistance()` with per-axis warp-speed bounds and forward-face distance. Numerical validation: `tests/sdf_lipschitz_gpu_test.cpp` + `ProceduralSdfValidation.comp`.
- **Per-sample distance LOD:** only the shading sample (`proc3EvaluateBrushSampleAndHeightLod` → `procEntrySampleLod`/`procEntrySampleAndGeoRelief` → `procEvaluateMaterial3DLod`/graph/Lab Lod) fades noise octaves by the world pixel footprint from `rmPixelWorldSize`; lattice counts, repetition positions, seeds and the marched geometry/bounds are untouched so geometry never swims with distance. `qPixel <= 0` is the full-detail path used by generator/preview/debug and all geometry-only trace variants.
- Water is not a separate texture channel: `surfaceA.w` (wetness) drives `proc3BuildWater`. Mud, wet ground, wet pebbles/rocks, slurry/clay, wet sand, flesh and other wet profiles get standing puddle basins filling recessed joints/cracks plus a thin wet film. Shading darkens the substrate, drops roughness toward ~0.04, lifts AO in puddles and returns `Proc3Sample.water`/`wet`; `MaterialMixSample` boosts procedural reflection strength and flattens the shading normal in puddles so the existing Fresnel/sky reflection and specular response read as water.
- `ProceduralMaterial3D.glsl` (with `common/Proc3*.glsl` and `materials/*.glsl`), `ProceduralTextureFields.glsl` and `ProceduralPreview.glsl` must stay free of descriptor bindings; generator single-profile binding 0 lives in `shaders/ssbo/ProceduralTextureParams.glsl` (`ProceduralTextureThumbnail.comp` declares its own 253-record array binding), scene binding 45 in `shaders/ssbo/ProceduralMaterialTable.glsl` via `SceneBindings.glsl`.
- Variant macros: base procedural octree variants define `OCTREE_NO_LEGACY_PROCEDURAL=1` (exclude legacy `Proc3`/`ProceduralMaterial3D` while keeping `ProceduralSdfGraph.glsl`, `common/Proc3Types/Math/Lattice` and the Graph runtime); flat octree variants define `OCTREE_NO_PROCEDURAL_SDF=1` (exclude `ProceduralMaterialScene.glsl`/legacy procedural branches but still include the Graph runtime through `SurfaceRuntime.glsl`); geometry-only trace variants define `OCTREE_PROCEDURAL_GEOMETRY_ONLY` (compile out Graph value interpreter and shading-only legacy helpers, keep structural Graph geometry and legacy solid/gap/shift geometry).
- Family ids/subtype counts mirror `src/geometry/procedural/ProceduralTextureFamily.hpp`; catalogue/defaults live in `services/ProceduralTextureCatalog.*` / `ProceduralTextureSettings.*`.
- See [`../../../docs/specs/procedural_materials.md`](../../../docs/specs/procedural_materials.md).


## Procedural Texture Lab (`ProceduralTextureLab.glsl` + updated `ProceduralMaterialScene.glsl`)

`ProceduralMaterialScene.glsl` includes `ProceduralSdfGraph.glsl` and requires `SceneBindings.glsl` (binding 45 profile table, binding 46 `proceduralLab` studio table with `definitionGraphs[113]` and `entryGraphs[8]`). Lab routing is keyed by `brushIsLab(brush)`; ordinary procedural brushes route through `definitionGraphs[base]` when present, falling back to the legacy profile evaluator on empty/invalid graphs. Graph helpers: `float procGraphShiftWorld(useEntryGraphs, graphIndex, paramsSeed, q, reliefMeters)`, `float procGraphShiftLipschitzWorld(hasGraph, Lq, tileWorld, reliefMeters)` (conservative 2× legacy bound), `Proc3Sample procGraphSampleToProc3(useEntryGraphs, graphIndex, paramsSeed, q)` (full shading only).

- `bool proc3IsLabBrush(int brush)` — true for the reserved lab brush.
- `bool proc3BrushEnabled(int brush)` — lab: true when `procLabActiveCount() > 0`; ordinary procedural: profile `componentB.w > 0.5`.
- `float proc3BrushReliefMeters(int brush)` — lab: composed relief bound `procLabGeometryReliefMeters()` (material coverage times max active entry relief); ordinary: `proc3TableReliefMeters()` read directly from the packed profile table.
- `float proc3BrushShiftLipschitzWorld(int brush, vec2 uvScale, float contributionScale)` — lab: `procLabGeometryLipschitzWorld(uvScale, contributionScale)` composed bound over active entries; ordinary: per-profile shift Lipschitz bound.
- `bool proc3BrushIsSurfaceShift(int brush)` — lab: true (the composed relief field uses the existing scalar displacement trace path).
- `float proc3BrushCellBoundaryDistance(int brush, vec3 worldPos, vec3 worldDir, vec2 uvScale)` — lab: `procLabGeometryCellBoundaryDistance(worldPos, worldDir, uvScale, 1.0)` (legacy lattice only for graph-disabled fallback entries; graph-backed entries evaluate the graph SDF and skip the unrelated legacy cell lattice); ordinary: `proc3CellBoundaryDistanceFields()` read directly from the profile table.
- `Proc3Sample proc3EvaluateBrushSampleAndHeightLod(int brush, vec3 worldPos, vec2 uvScale, float contributionScale, float pixelWorld, out float geoHeight)` — fused shading sample + geometry height helper (one evaluator call per contribution; `MaterialMixSample` passes `rmPixelWorldSize(distance(pos, camera))` and uses `geoHeight` for bump-driven mixers instead of re-evaluating a separate height helper).
- `Proc3Sample procEntrySampleLod(bool allowGraph, bool useEntryGraphs, int graphIndex, uint paramsSeed, vec3 q, float qPixel)` — one-entry shading sample (`procGraphEvaluateStudioLod` when a graph is present/valid, else `procEvaluateMaterial3DLod` on the table-loaded legacy profile), with `procEntrySampleAndGeoRelief(... out float geoRelief)` returning the sample and raw normalized geometry relief from the same evaluation. `void procEntryRaw(bool allowGraph, bool useEntryGraphs, int graphIndex, uint paramsSeed, vec3 q, float qPixel, out float sd, out float height)` is the graph/legacy raw geometry/height query.
- `Proc3Sample procGraphSampleToProc3Convert(const ProcGraphSample s)` — converts a valid studio graph sample into `Proc3Sample` without duplicating the fallback evaluator; `procGraphSampleToProc3Lod(useEntryGraphs, graphIndex, paramsSeed, q, qPixel)` wraps it with `procEvaluateMaterial3DLod` fallback.
- `Proc3Sample procGraphSampleToProc3(useEntryGraphs, graphIndex, paramsSeed, q)` / `procGraphSampleToProc3Lod(...)` — graph sample adapter with optional per-sample detail LOD.
- `float procLabGeometryDisplacementMeters(vec3 worldPos, vec2 uvScale, float contributionScale)` — weighted sum of each active entry's graph/legacy shift field over active entries using `procLabComputeWeights()` weights and each entry's mapping coordinate/scale; zero when coverage/relief is zero. The shared `procProceduralBrushGeometry()` loop is the equivalent one-call-site path used by the raymarch field and `proc3DisplacementMeters()`; this helper is defined in `ProceduralMaterialScene.glsl` after `procProceduralBrushGeometry()` and delegates to that shared loop; `procLabDebugSample()` uses it for the relief preview.
- `float procLabEntryReliefMeters(int entryIndex)` / `float procLabDistributionNoise(vec3 coord, int entryIndex)` — table-indexed helpers reading `proceduralLab.entries[entryIndex]` fields directly (no 336-byte entry copies).
- `float procLabGeometryLipschitzWorld(vec2 uvScale, float contributionScale)` — composed conservative Lipschitz bound read directly from the entry/graph records (per-entry bound uses `entryGraphs[i].header.x` and `params.lipParams.x`, plus the spatial weight derivative allowance).
- `float procLabGeometryCellBoundaryDistance(vec3 worldPos, vec3 worldDir, vec2 uvScale, float contributionScale)` — minimum legacy cell-boundary distance over graph-disabled fallback entries; graph-backed entries are skipped because their geometry is the graph SDF, not the legacy profile cell lattice.
- `float proc3BrushParams(int brush)` — returns `proceduralLab.entries[0].params` for scalar lab metadata (e.g. wavelength); ordinary brushes return their binding-45 base profile.
- `vec3 procLabFlowOffset()` — deterministic flow translation `biome.z == 0 ? 0 : vec3(t*0.9, t*0.55, t*0.40)` (base-coordinate metres) added to the evaluation coordinate in `procLabComputeWeights` / shading samples so biomes and surface detail evolve while the biomed X band coordinate remains anchored to the unshifted base position.
- `ProcLabWeights procLabComputeWeights(vec3 worldPos)` — struct `{ float w[8]; float background; float materialCoverage; vec3 coord; }`; deterministic spatial weights for smooth/organic/sharp/noise-driven styles using Perlin fBm (`procTileFbm3`), Voronoi (`procTileVoronoi3`) or periodic wave (`proc3Wave`), per-entry intensity/softness/variation and an independent instance+material seed (not dependent on active-entry order), global mapping scale/contrast/warp/jitter, the explicit background share, and left-to-right test-plane biome masks: the unshifted mapped X coordinate (`procLabBaseCoord(worldPos).x`) is normalized by `proceduralLab.biome.x`, while `r.coord = baseCoord + procLabFlowOffset()` feeds the macro/distribution noise and shading material coordinate; a shared entry-independent `procLabMacroNoise` field (lower frequency, 3-octave fBm, stronger warp) bends the bands into broad organic lobes while each entry's distribution noise adds independent peninsulas, with combined warp amplitude from `proceduralLab.biome.y` (clamped 0..0.75), feathered against `entries[i].region` (start/end/intensity/edge softness, edge width mix 0.03..0.42) and multiplied by region intensity before normalization. Raw weights are accumulated in place in `w[i]` (the separate `raw[8]` local buffer was removed); only `[0, activeCount)` is written.
- `Proc3Sample procEvaluateLabSample(int brush, vec3 worldPos, vec2 uvScale, float contributionScale)` / `procEvaluateLabSampleLod(brush,worldPos,uvScale,contributionScale,float pixelWorld)` — full property blend including `Proc3Sample.metallic`; the Lod twin converts the world pixel footprint to each entry's mapping-space `qPixel` before filtering noise octaves. Component weights weighted by coverage; background record contributes albedo/roughness/metallic/AO/height.
- `struct ProcLabDebug { vec3 distributionColor; float noise; float relief; float contour; float dominantCellHash; }` and `ProcLabDebug procLabDebugSample(int brush, vec3 worldPos, vec2 uvScale, float contributionScale)` — feeds debug modes 130–133.
- `Proc3Sample` now includes `float metallic`; `CornerMix` carries `metallic` and `procHeight` (weighted `Proc3Sample.height`) blended across contributions, consumed by `SolidSurface` final lighting, the octree shade body's screen-space bump and debug mode `DEBUG_MODE_LAB_METALLIC = 129`. New debug ids: 129 Lab Metallic, 130 Lab Material Distribution, 131 Lab SDF Geometry, 132 Lab Noise Visualization, 133 Lab Height / Relief.

## Football Stadium helpers (`common/Proc3Stadium.glsl`)

```glsl
bool proc3StadiumSlot(const ProceduralTextureParamsGpu p);
int  proc3StadiumId(const ProceduralTextureParamsGpu p);
float proc3StadiumMicroHeight(const ProceduralTextureParamsGpu p, int id,
                              vec3 q, float qPixel);
void proc3StadiumApplyWeathering(const ProceduralTextureParamsGpu p, int id,
                                 vec3 q, vec3 worldPos, vec3 worldNormal,
                                 bool hasWorld, Proc3WeatherControls wc,
                                 float qPixel, inout Proc3Sample s);
vec3 proc3StadiumLedEmission(const ProceduralTextureParamsGpu p, int id,
                             vec3 q, float qPixel);
Proc3Sample proc3ApplyProfileAppearanceScene(const ProceduralTextureParamsGpu p,
    Proc3Sample s, vec3 q, float qPixel, vec3 worldPos, vec3 worldNormal,
    uvec4 surfaceRuntime);
Proc3Sample proc3EvaluateFieldsLodScene(const ProceduralTextureParamsGpu p,
    const Proc3Fields f, const vec3 q, float qPixel, vec3 worldPos,
    vec3 worldNormal, uvec4 surfaceRuntime);
```

Under `OCTREE_STADIUM_COMPACT_SHADE` `Proc3Math.glsl` includes
`common/Proc3StadiumCompact.glsl` instead of `common/Proc3Stadium.glsl`; it
keeps the same constants/functions and adds `proc3StadiumDetailFade`
(full <=0.20 cycles/pixel, zero at 0.50), `proc3StadiumCompactAcrylicOptical`
(profile 127 translucent roof diffuse/opacity/reflection response) and
`proc3StadiumCompactMetallic` (live profile metallic for metal ids). Full and
flat modules still include the original `Proc3Stadium.glsl`; shared
STADIUM-MAT-03 energy-conserving specular (`EnergySpecular.glsl`) and
pre-light albedo HSV pigment changes alter full/flat SPIR-V hashes, which are
documented and reproducibly gated by the pipeline test.
`Proc3WeatherControls` decodes `surfaceRuntime.y/z/w` as packed eight-bit
intensity controls (dust/dirt/moisture/rain, sun/oxidation/scratches/wear,
intensity/variation/enabled); zero words select subtle defaults and bit 1 of
`surfaceRuntime.x` disables weathering for preview/bake. All functions are
compiled only outside `OCTREE_NO_PROCEDURAL_SDF` and
`OCTREE_PROCEDURAL_GEOMETRY_ONLY`.

### Stadium material-base mapping (`common/Proc3Math.glsl`)

`PROC3_STADIUM_MATERIAL_BASE = 199`, `PROC3_STADIUM_MATERIAL_LAST = 252`,
`PROC3_STADIUM_PROFILE_BASE = 113`, `PROC3_STADIUM_PROFILE_LAST = 166`;
`bool proc3StadiumMaterialSlot(ProceduralTextureParamsGpu)` and
`int proc3StadiumProfileId(ProceduralTextureParamsGpu)` map a dedicated
material base (`header.x`) to the canonical profile ID used by `Proc3Stadium`.
These helpers are available in full, geometry-only and generator builds.
`Proc3Appearance.glsl` calls the stadium hook only when the record is a
stadium material base. Category headers use `proc3StadiumProfileId(p)` for
explicit stadium dispatch: masonry profiles 113--116 use the refined
architectural `Rough_Concrete`/`Cracked_Concrete` recipe and 117 ->
`Pavement_006`; metal 123/124/156 -> `Stadium_Brushed_Metal`, 127 ->
`Stadium_Acrylic_Roof`, 133/162--166 -> `Stadium_LED_Module`; coating
125/126/128/134/145 -> `Stadium_Smooth_Coating`, 129--132/152 ->
`Stadium_Paint_Render`, 153 -> `Stadium_Ceiling_Panel`, 151 ->
`Stadium_Floor_Terrazzo`, 148/158--161 -> `Stadium_Fabric_Weave`, 155 ->
`Stadium_Net_Fibre`; tile 150 -> refined `Worn_Ceramic`; source `p.header.x
== 92u` `Plaster_002` dispatch is preserved.
`ProcGraphCommon.glsl` exposes `PROC_GRAPH_DEFINITION_COUNT = 113`,
`PROC_GRAPH_ENTRY_COUNT = 8` and `procGraphIndexValid(useEntryGraphs, index)`;
`ProceduralMaterialScene.glsl` bounds-checks every definition/entry graph
lookup and exposes `proc3BrushHasGraph()`/`proc3BrushLiveSampleEnabled()` so
graph-less stadium brushes use the generated cache layer under
`OCTREE_NO_LEGACY_PROCEDURAL` instead of returning a neutral sample.
