# `shaders/includes/` API

Shared GLSL binding declarations and helper library used by the renderer and compute entry-point families.

## Entry points / bindings

None of these files is a stage entry point; they are included by entry-point shaders. Bindings declared here:

| File | Binding | Declaration |
|------|---------|-------------|
| `SceneBindings.glsl` | set 0 binding 0 | `layout(std140) uniform SolidParamsBlock { UniformObject ubo; }` |
| `SceneBindings.glsl` | set 0 binding 5 | `layout(std430) readonly buffer Materials { Material materials[]; }` |
| `SceneBindings.glsl` | set 0 binding 6 | `layout(std140) uniform SkyUBOBlock { SkyUniform sky; }` |
| `SceneBindings.glsl` | set 0 binding 7 | `layout(std430) readonly buffer WaterParamsBlock { WaterParams waterParams[]; }` |
| `BrushMap.glsl` (via `SceneBindings.glsl`) | set 0 binding 28 | `layout(std430) readonly buffer BrushMapBuffer { uvec2 brushMap[]; }` (low range = image/mixer/video sources; `brushMap[4096 + base]` = procedural cache layer) |
| `ProceduralMaterialTable.glsl` (via `SceneBindings.glsl`) | set 0 binding 45 | `layout(std430) readonly buffer ProceduralMaterialParamsTable { ProceduralTextureParamsGpu proceduralMaterialParams[]; }` (113 profiles for live 3D SDF procedural materials) |
| `ProceduralLabTable.glsl` (via `SceneBindings.glsl`) | set 0 binding 46 | `layout(std430) readonly buffer ProceduralLabTable { ProceduralLabGpuTable proceduralLab; }` (fixed 215776 B Procedural SDF Texture Studio table: 2816 B composition base + 113 definition graphs + 8 live entry graphs; includes `ProceduralSdfGraphGpu.glsl`) |
| `Textures.glsl` | set 0 bindings 1, 2, 3, 12, 13 | `sampler2DArray albedoArray`, `normalArray`, `heightArray`, `roughnessArray`, `aoArray` |
| `noise/MixNoise.glsl` | set 0 binding 14 | `layout(set = 0, binding = 14) uniform sampler2DArray mixNoiseArray;` (R8, precomputed, seamless) |
| `solid/MaterialMixCore.glsl` | set 0 binding 15 | `layout(std430) readonly buffer MaterialGroups { MaterialGroupGpu materialGroups[]; }` |
| `solid/MaterialMixCore.glsl` | set 0 binding 16 | `layout(std430) readonly buffer TerrainMixers { TerrainMixerGpu terrainMixers[]; }` |
| `solid/MaterialMixCore.glsl` | set 0 binding 17 | `layout(std430) readonly buffer MaterialMixRefs { MaterialMixRefGpu materialMixRefs[]; }` |
| `RayVisibility.glsl` | set 3 binding 3 | `layout(std430) buffer RayVisibilityBuffer { uvec2 rvmPixels[]; }` (8 B/px: depth/opacity/state/class mask) |
| `RayVisibility.glsl` | set 3 binding 4 | `layout(std430) buffer RayVisibilityStatsBuffer { uint rvmStats[]; }` (128 counters: per-class 0..63, globals 64..67, transport 68..72, traversal attribution 80..100, opt-in atomics) |

Leaf helpers (`BlendModes.glsl`, `DebugModes.glsl`, `Hsv.glsl`, `TextureMapping.glsl`, `Common.glsl`) declare no bindings.
`lighting/SceneLighting.glsl` declares no bindings; it only provides `float sceneLightAttenuation(vec3 coefficients, float distanceToLight)`.

## Functions

### Scene bindings

- `MaterialMappingNamed materialMappingNamed(Material m)` / `MaterialSurfaceNamed materialSurfaceNamed(Material m)` / `MaterialDisplacementNamed materialDisplacementNamed(Material m)` / `MaterialPatternNamed materialPatternNamed(Material m)` / `MaterialVideoBumpNamed materialVideoBumpNamed(Material m)` — decode the packed `Material` into its five focused named views. Each decoder lives in its own `../types/Material*Named.glsl` header; `SceneBindings.glsl` includes all five for scene-bound consumers.
- `WaterParamsNamed waterParamsNamed(WaterParams p)` — decodes the packed `WaterParams` into the named view; declared in [`../types/WaterParamsNamed.glsl`](../types/WaterParamsNamed.glsl), not in `SceneBindings.glsl`.

### Brush index / brush map (`BrushIndex.glsl`, `BrushMap.glsl`)

- Constants (`BrushIndex.glsl`): `BRUSH_PROCEDURAL_BIT = 0x80000000u`, `BRUSH_BASE_MASK = 0x7fffffffu`, `BRUSH_INDEX_DISCARD = -1`, `BRUSH_MAP_PROCEDURAL_OFFSET = 4096u`, `BRUSH_LAB_BASE = 253` (reserved Procedural Texture Lab base; 254/255 remain Normal/Land sentinels).
- `bool brushIsLab(int brush)` — procedural brush whose base is `BRUSH_LAB_BASE`.
- `bool brushIsProcedural(int brush)` — true when bit 31 is set and `brush != BRUSH_INDEX_DISCARD`.
- `int brushBaseIndex(int brush)` — clears the MSB to recover the base material/brush index.
- `int brushMakeProcedural(int base)` — sets the MSB on a base index (negative `int`; e.g. base 255 → -2147483393).
- `bool brushIsValid(int brush)` — true for painted non-negative brushes and negative procedural brushes, false for `DISCARD_BRUSH_INDEX` (-1).
- `int brushLayer(in int brush)` — texture-array layer for a brush. MSB-set brushes resolve through `brushMap[BRUSH_MAP_PROCEDURAL_OFFSET + baseMaterial]` to the generator's cache layer, falling back to the loaded source layer if no slot is mapped; a Video brush falls back to layer 0.
- `bool brushIsVideo(in int brush)` — true when the brush samples a decoded video clip (false for procedural brushes).
- `int brushVideoSlot(in int brush)` — video slot for a Video brush (0 otherwise/procedural).

### Height / surface helpers (`Common.glsl`)

- `float sampleHeight(vec2 texCoords, int brushIndex)` — height sample with the material's invert flags applied, clamped to [0,1].
- `float sampleHeightLod(vec2 texCoords, int brushIndex, float lod)` — explicit-LOD twin for divergent loops.
- `vec3 computeTriplanarWeights(vec3 normal)` — threshold/exponent blend weights from the global `ubo` settings.
- `float sampleHeightTriplanarW(vec3 worldPos, vec3 normal, vec3 w, int brushIndex, vec2 scale)` — triplanar height blend with precomputed weights.
- `float sampleHeightTriplanar(vec3 worldPos, vec3 normal, int brushIndex, vec2 scale)` — convenience wrapper that computes the weights.
- `float sampleHeightTriplanarWLod(vec3 worldPos, vec3 normal, vec3 w, int brushIndex, vec2 scale, float lod)` — explicit-LOD twin of `sampleHeightTriplanarW`.
- `vec3 proceduralSkyGradient(vec3 dir, vec3 horizon, vec3 zenith, float exponent)` — horizon/zenith gradient used as the reflection/refraction fallback.

### Procedural materials (`procedural/`, `noise/ProceduralNoise.glsl`)

See [`procedural/API.md`](procedural/API.md) and [`noise/API.md`](noise/API.md). Summary:

- `float procMaterial3DField(const ProceduralTextureParamsGpu p, const vec3 q)` / `Proc3Sample procEvaluateMaterial3D(...)` (and `proc3EvaluateFieldsLod`) — true 3D SDF structural field and full world-space material sample for all 13 families/subtypes (periodic analytic 3D waves + SDF primitives; 3D fBm for shading detail), resolved into primary/secondary/joint/accent components by `componentA` percentages and `componentB.x` organic blend. The shading path uses `procEvaluateMaterial3DLod(..., qPixel)` (graph/Lab Lod twins) for per-sample distance octave fading; geometry paths keep full detail.
- `ProceduralTextureParamsGpu proc3BrushParams(int brush)`, `proc3BrushEnabled()`, `proc3DisplacementMeters()`, `procProceduralBrushGeometry()`, `procEntryGeometrySd()`, `proc3EvaluateBrushSampleAndHeightLod()` — scene bridge over the binding-45 profile table (see `procedural/API.md`).
- `ProcTexSample procEvaluateTexture(const ProceduralTextureParamsGpu p, vec2 uv)` — generator adapter evaluating the same 3D evaluator at the canonical slice `q = vec3(uv, 0.5)`.
- `ProcTexSample procGround` / `procGrass` / `procRock` / `procSand` / `procMud` / `procGravel` / `procMasonry` / `procTile` / `procWood` / `procBark` / `procMetal` / `procCoating` / `procOrganic` — per-family evaluators; shared `procEvaluateFace()` and `ProcGrid` layout helpers.
- `ProcVoronoi procTileVoronoi(vec2 uv, float cells, float jitter, float seed)` — periodic jittered F1/F2/cell-hash/edge Voronoi; `procTileVoronoiAniso()` adds per-axis cell counts.
- `float procTileFbm(vec2 uv, float baseFrequency, int octaves, float persistence, float lacunarity, float seed)` / `float procTilePerlin(vec2 p, float period, float seed)` — seamless periodic noise with integer-rounded periods.
- Consumes `ProceduralTextureParamsGpu` from [`../ssbo/ProceduralTextureParams.glsl`](../ssbo/ProceduralTextureParams.glsl) (generator compute binding 0, not a scene binding).

### Surface mapping (`SurfaceMapping.glsl`)

Requires `ubo` and the octree raymarch table declarations (`rmRoots`, `rmNode*`, `pc.rootCount`) when the SDF sampler is used; declares set 0 bindings 42 (`vec4 mappingWords[]`), 43 (`uint mappingGrid[]`) and 44 (`uint mappingStats[]`).

- `struct SurfaceMappingResult { vec2 uv; vec3 tangent; vec3 bitangent; vec3 normal; vec3 seedPos; vec3 chartOrigin; float valid; float fallback; float invalid; float mode; float seedId; float chartId; float steps; float curvature; float chartBoundary; float overlapWeight; float distortion; }` — one coherent world-metre coordinate and right-handed frame plus diagnostics; valid/fallback/invalid reflect the material's selected mode (mode 0 returns valid Triplanar).
- `uint surfaceMappingModeForMaterial(int brush)` — returns the material's selector (0 Triplanar, 1 SDF Surface-Following, 2 Smoothed Geodesic Splines) from `Material::normalParams.w` at the base material index via `brushBaseIndex`.
- `void surfaceMappingPrepare(vec3 pos, vec3 geomN, uint modeMask)` — starts the per-hit cache from the canonical undisplaced hit and evaluates only the requested non-triplanar mode bits (`1u << mode`); each mode result is reused by all contributions selecting it.
- `SurfaceMappingResult surfaceMappingGetForMode(uint mode)` / `SurfaceMappingResult surfaceMappingGetForMaterial(int brush)` — cached per-hit result for explicit mode / resolved material mode (mode 0 returns the Triplanar valid result; unprepared modes return the invalid/fallback result).
- `bool surfaceMappingSelectedForMode(uint mode)` / `bool surfaceMappingSelectedForMaterial(int brush)` / `bool surfaceMappingActiveForMode(uint mode)` / `bool surfaceMappingActiveForMaterial(int brush)` — mode selected and valid-patch state.
- `SurfaceMappingResult surfaceMappingEvaluateRaw(vec3 pos, vec3 geomN, uint mode)` / `SurfaceMappingResult surfaceMappingEvaluatePoint(vec3 pos, vec3 geomN, uint mode)` — uncached point evaluation for displacement/shadow field sampling with an explicit mode.
- `void surfaceMappingCountFetch(uint n)` — increments the optional mapping texture-fetch diagnostic counter.
- `vec3 surfaceMappingProjectTangent(vec3 v, vec3 n)` — orthogonalizes a tangent vector against the hit normal.
- `vec3 surfaceMappingHashColor(float id)` — stable chart/seed debug color.
- `float surfaceMappingCurvatureEstimate(vec3 pos, vec3 tangent)` — SDF directional curvature estimate for debug view 93.
- Helpers: `smEmptyResult()`, `smStatsOn()`, `smStatAdd(uint,uint)`, `smMinimalRotation(vec3,vec3)`, `smNodeGradient(...)`, `smSdfValueGradient(vec3,out vec3)`, `smProjectOntoSurface(...)`, `smComputeLogMap(...)`, `smEvalChartSpline(...)`, `smInvertChart(...)`.
- `SURFACE_MAPPING_RAW_ONLY` compiles only the raw evaluator plus tiny cached/debug stubs (octree traversal/telemetry use `SURFACE_MAPPING_DISABLED` instead, which also disables the raw evaluator).

### Texture mapping (`TextureMapping.glsl`)

- `bool mappingUsesTriplanar(in int mode)` — true for the triplanar mapping id.
- `bool mappingUsesAngular(in int mode)` — true for the legacy Angular mapping id.
- `vec2 textureMappingUV(in int axis, in vec3 pos, in vec3 geomN, in vec2 scale)` — world-space projection UV for X/Y/Z.
- `vec2 textureMappingAngularUVTiled(in MaterialMappingNamed m, in vec3 pos, in float tiling)` — spherical UV around `m.mappingOrigin` with an explicit wrap count (used by the world-unit video bump path).
- `vec2 textureMappingAngularUV(in MaterialMappingNamed m, in vec3 pos)` — spherical UV around `m.mappingOrigin` with the legacy material tiling.
- `TEXTURE_ANGULAR_POLE_S0 = 0.04`, `TEXTURE_ANGULAR_POLE_S1 = 0.18` — sine-latitude pole-cap bounds for angular height displacement.
- `void textureMappingAngularDerivatives(in MaterialMappingNamed m, in vec3 pos, out float poleWeight, out float uvGrad, out float poleW)` — pole fade weight, finite world-space spherical UV gradient bound (longitude denominator floored at the cap start) and conservative pole-weight gradient bound; used by `rmDisplacementHeightLipschitz`.
- `float textureMappingAngularBranchCutDistance(in MaterialMappingNamed m, in vec3 pos, in vec3 dir)` — world-ray distance to the angular `atan(d.z,d.x)` branch-cut half-plane; `rmClampToMaterialCell` clamps angular-displaced legacy marches to it.
- `vec3 computeMappingTriplanarWeights(in vec3 geomN, in float threshold, in float exponent)` — parameterized weights (no UBO dependency).
- `vec2 dominantMappingUV(in vec3 weights, in vec2 uvX, in vec2 uvY, in vec2 uvZ)` — UV of the largest-weight projection.
- `void computeMaterialUVs(in int mode, in int brushIndex, in vec3 pos, in vec3 geomN, in vec2 fragUV, in float threshold, in float exponent, out vec2 uvX, out vec2 uvY, out vec2 uvZ, out vec3 weights)` — raw per-vertex texture-coordinate technique projection (Triplanar, X/Y/Z projection, Angular, Custom). Per-material surface mapping is applied by material-aware callers through the prepared `SurfaceMapping` cache.
- `vec2 mappingHeightUV(in vec2 uv, in int brushIndex)` — applies the material's `invertHeight`/`invertWidth` flags to a mapped height lookup.

### Video bump / carver (`VideoBump.glsl`)

Requires `SceneBindings.glsl` and `TextureMapping.glsl`, and the caller must declare its own `videoArray` sampler at the shader's set/binding before including the file (the video SDF shape shaders declare set 1 bindings 0 and 1 themselves).

- `struct VideoBumpParams { bool enabled; int extraction; int transform; float power; float edge0; float edge1; float threshold; float levelsMin; float levelsMax; float contrast; float heightOffset; float strength; float worldHeightScale; float spatialScale; float invSpatialScale; }` — the packed material bump controls clamped once per fragment (the SDF march passes it to every sample instead of re-clamping `MaterialVideoBumpNamed` per step).
- `VideoBumpParams videoBumpParams(MaterialVideoBumpNamed mat)` — decode/clamp the material once and derive the enable gate (`videoBumpEnabled && strength > 0 && |worldHeightScale| > 1e-6`).
- `float videoBumpExtract(vec3 albedo, int mode)` — luminance, R/G/B, max/min RGB or HSV saturation.
- `float videoBumpTransformValue(float v, in VideoBumpParams params)` / `float videoBumpContrastValue(float v, in VideoBumpParams params)` — selected transformation and the independent contrast stage.
- `float videoBumpHeightFromAlbedo(vec3 albedo, in VideoBumpParams params)` — final height in metres from one Albedo sample.
- `vec2 videoBumpProjectedUV(int axis, vec3 p, vec3 geomN, float invSpatialScale)` — world-unit projection UV with the precomputed inverse Spatial Scale.
- `int videoBumpDominantAxis(vec3 geomN)` — dominant projection axis taken directly from `abs(geomN)` (ties: X, then Y); the triplanar weight pipeline preserves that ordering, so the march never needs `computeMappingTriplanarWeights`.
- `float videoBumpSampleProjectedLod(sampler2DArray albedoArray, int slot, int axis, vec3 p, vec3 geomN, in VideoBumpParams params, float albedoLod)` — one-fetch projected height sample with an explicit albedo LOD, used by the displaced-SDF raymarches and their tangent normals.

### Ray visibility / opacity (`RayVisibility.glsl`)

- Constants — `RV_EXEC_FLAG_VISIBILITY` (bit 3 of `pc.visibilityFlags`), `RV_EXEC_FLAG_STATS` (bit 4), states `RV_STATE_UNRESOLVED/OPAQUE/TRANSPARENT/TERMINATED`, ray classes `RV_CLASS_PRIMARY/REFLECTION/REFRACTION/SHADOW/GI/WATER_SHADOW/SECONDARY` (8 independent mask bits), statistics layout offsets (`RV_STAT_*`: 8 counters per class at 0..63, globals at 64–67, unified-transport counters at 68–72, `RV_STAT_BUFFER_UINTS = 128`; traversal attribution words 80–100 are defined in `RaymarchPrelude.glsl` and written only under `OCTREE_TRAVERSAL_STATS` in the telemetry module).
- `bool rvmEnabled()` / `bool rvmStatsEnabled()` — visibility feature and opt-in counter gates.
- `uint rvmPixelIndex()` — packed pixel index from `gl_FragCoord` and `pc.viewport.xy`.
- `void rvmInitPixel(uint idx)` — initialise a pixel to depth +inf, opacity 0, UNRESOLVED, empty class mask.
- `void rvmSetPrimaryDepth(uint idx, float t)` — atomicMin of the nearest accepted primary hit distance.
- `void rvmMarkClassResolved(uint idx, uint cls)` / `void rvmMarkTerminated(uint idx)` / `void rvmMarkPrimaryMiss(uint idx)` — resolve a ray class / pixel contribution atomically.
- `float rvmAccumulatePrimaryOpacity(uint idx, float alpha)` — compare-and-swap fixed-point Q16 front-to-back `A += (1-A)*alpha`, resolving to OPAQUE for `alpha >= 0.9999` and TERMINATED at `pc.opacityThreshold`.
- `bool rvmTestRay(uint idx, uint cls, float weight, bool primarySpace, float tStart)` — mandatory pre-march predicate: rejects (zero steps) when the class bit is resolved, when `rmTransportRejectWeight(weight)` holds (visibility epsilon or, with unified-transport bit 3, the lifted contribution epsilon; NaN fails safe), or for primary rays when the state is OPAQUE/TERMINATED. Secondary classes never compare against camera depth.
- `void rvmStatStep()` / `rvmStatGenerated/Rejected/Entered/Terminated(uint cls)` / `rvmStatAdd(uint index, uint value)` — optional GPU atomics instrumentation (no-ops unless `RV_EXEC_FLAG_STATS` and visibility are enabled).
- `bool rvHelperInvocation` — set true by split-shade helper lanes that execute the full shading call graph with a cloned neighbouring hit record; every visibility-map/stats mutator no-ops for helper lanes and `rvmAccumulatePrimaryOpacity()` returns 1.0, so helper lanes keep quad derivatives/implicit LODs defined without changing the owning pixel's visibility state.

### Blend modes (`BlendModes.glsl`)

`vec3 blendNormal`, `blendDarken`, `blendMultiply`, `blendColorBurn`, `blendLinearBurn`, `blendDarkerColor`, `blendLighten`, `blendScreen`, `blendColorDodge`, `blendLighterColor`, `blendOverlay`, `blendDifference`, `blendExclusion`, `blendSubtract`, `blendDivide`, `blendHue`, `blendSaturation`, `blendColor`, `blendLuminosity` — all `(vec3 base, vec3 blend)`, returning a non-premultiplied colour in [0,1].

HSL helpers:

- `float lum(vec3 c)` — relative luminance with weights `(0.3, 0.59, 0.11)`.
- `vec3 clipColor(vec3 c)` — clamp to [0,1] preserving luminance.
- `vec3 setLum(vec3 c, float l)` — replace luminance, keep hue/saturation.
- `float sat(vec3 c)` — HSL saturation.
- `vec3 setSat(vec3 c, float s)` — replace HSL saturation.
- `vec3 blendModeColor(int mode, vec3 base, vec3 blend)` — dispatcher over ids 0..18; default is Normal.

### HSV (`Hsv.glsl`)

- `vec3 hsvToRgb(vec3 hsv)` — H in [0,360], S/V in [0,1].
- `vec3 rgbToHsv(vec3 rgb)` — inverse; H in [0,360], S/V in [0,1].
- `bool hsvPigmentNeutral(vec3 hsv)` — true for the neutral `(0, 0.5, 0.5)` sentinel.
- `vec3 applyHsvPigment(vec3 albedo, vec3 hsv)` — pre-light pigment transform on material albedo (hue rotation, `2*s`/`2*v` multipliers around the neutral sentinel; reserved negative-hue river markers pass through).

### Hierarchical material mixing (`noise/MixNoise.glsl`, `solid/MaterialMixCore.glsl`, `solid/MaterialMixSample.glsl`)

See [`noise/API.md`](noise/API.md) and [`solid/API.md`](solid/API.md) for the full lists. Summary:

- `vec2 mixNoiseProject(vec3 worldPos, vec3 geomN)` — projection matching the surface orientation (`xz` floors, `zy`/`xy` walls) so cliffs do not stretch the mask.
- `float mixNoiseShaped(vec3 worldPos, vec3 geomN, vec4 noise, vec4 blend, vec4 height, float coordIndex)` — one shaped, contrasting, smoothstepped fBm mask from the precomputed array; `coordIndex` decorrelates the second partition coordinate of >2-way mixes.
- `MaterialMixResult mixEvaluateBrush(int brush, vec3 worldPos, vec3 geomN, float worldY)` — resolves a brush to at most four normalized contributions (level 2 → level 1, or explicit texture mix). `brushBaseIndex()` selects the table record; `brushIsProcedural()` propagates the MSB through direct, group and terrain mixes, and explicit texture-mixer entries may carry per-entry MSB themselves (a procedural brush also propagates it to entries without one).
- `CornerMix evaluateCornerMix(int brush, vec2 uvX, vec2 uvY, vec2 uvZ, vec3 mw, bool triplanar, vec3 pos, vec3 hitPos, vec3 geomN, vec3 surfaceN, bool sampleNormal, vec2 uvScale, vec3 hsvPigment)` — per-corner albedo/normal/parameter blend plus Surface Effects composed `emissive`/`height`; material properties use `materials[brushBaseIndex()]`. Procedural contributions evaluate the live 3D SDF material from the profile table (binding 45); loaded contributions sample `albedoArray`/`normalArray`/`heightArray` via `brushLayer()` and surface mapping. `hsvPigment` is applied to the material albedo (`applyHsvPigment`) before Surface Effects, weather overlays and lighting (neutral `(0,0.5,0.5)` and river marker skipped). Stadium procedural cache sampling multiplies by the profile coordinate frequency (`coordinateFrequency`) so the generated cache base shares the live physical feature scale. Each contribution applies its own `SurfaceEffectStack` after the base sample.
- `int mixPrimaryGroup(int brush)`, `uvec2 mixDebugIds(int brush)`, `vec4 mixTerrainGroupWeights(...)`, `vec4 mixGroupVariationWeights(...)`, `vec4 mixVegetationDensity(...)` — consumer and debug helpers; all index tables with the base brush index.

### Foliage helpers (`foliage/`)

See [`foliage/API.md`](foliage/API.md) for the full list.

- `foliageClampCell(int cell)` / `foliageCardUV(vec2 uv)` / `foliageLayerUV(vec2 cardUV, int cell)` / `foliagePackedAtlasUV(vec2 cardUV, int cell)` — atlas cell clamping, 1.5-texel card inset and array-layer or packed-2D UVs.
- `foliageSafeNormalize(vec3 value, vec3 fallback)` / `foliageWindDirection(float x, float z)` — finite normalize and XZ wind direction.
- `foliageSwayOffset(...)` / `foliageFlutterOffset(...)` — whole-card and per-corner card wind.
- `FoliageParams.glsl` declares the shared `FoliagePushConstants` block (`wind`, `flutter`, `render`; 48 B) used by both foliage stages.

### Water realism helpers (`weather/WaterFoam.glsl`, summary)

Full signatures are in [`src/world/weather/API.md`](src/world/weather/API.md). Pure helpers consuming existing `WaterParamsNamed` foam/volumetric fields:

- `float waterFoamNoise(vec3 p, float time, WaterParamsNamed wp)` — advected two-octave breakup noise.
- `float waterCrestFoam(float crest, float slope, vec3 p, float time, float depth, WaterParamsNamed wp)` — breaking-crest whitewater from the already-evaluated Gerstner swell profile/slope.
- `float waterContactFoam(float depth, float crest, vec3 p, float time, WaterParamsNamed wp)` — shoreline contact foam from refracted water-column depth; returns 0 when depth < 0.
- `vec3 waterFoamRadiance(...)`, `float waterVolumetricPhase(...)`, `vec3 waterVolumetricInscatter(...)` — foam radiance and single-scattering water-column in-scatter.

### Surface runtime (`surface/SurfaceRuntime.glsl`)

See [`surface/API.md`](surface/API.md). Summary:

- Constants `SURF_PROP_*` (albedo/normal/roughness/metallic/AO/height/emissive/wetness, `SURF_PROP_ALL=0xFF`), `SURF_GEO_*` (base/displacement/pattern_csg/procedural/graph/effects/snow), `SURF_FIELD_EXACT_TRILINEAR/DISTANCE_ESTIMATOR/INVALID` and `SURF_EVAL_*` (geometry/mapping/material/shadow/geometry_only; declared but currently unused).
- Types `SurfaceGeometryResult`, `SurfaceMappingContext` (coord/worldPos/localPos/normal/tangent/bitangent/triW/pixelWorld/`space` SE_SPACE_*/mapped/fieldSafe/valid) and `SurfaceEvaluationContext` (unused).
- `surfBuildFrame`, `surfTriplanarWeights`, `surfTriplanarCoord`, `surfObjectCoord`, `surfBuildMappingContext(worldPos, geomN, space, pixelWorld)`, `surfBuildEvaluationContext(...)`, `surfLayerPatternCoord(li, mappingContext, extraScale, out pixelQ)`, `surfGraphPresent(useEntryGraphs, graphIndex)`.
- Includes `surfaceeffects/SurfaceEffectCommon.glsl` and `procedural/ProceduralSdfGraph.glsl`; requires `SceneBindings.glsl`. Used by `octree/SurfaceEffectField.glsl` and `surfaceeffects/SurfaceEffectShading.glsl`; flat/geometry-only modules therefore compile the Graph runtime (only legacy `Proc3` is excluded from flat).

### Surface effects (`surfaceeffects/`, `octree/SurfaceEffectField.glsl`)

See [`surfaceeffects/API.md`](surfaceeffects/API.md) and [`octree/API.md`](octree/API.md). Summary:

- `SurfaceEffectStackGpu` / `SurfaceEffectLayerGpu` (bindings 47/48, 32 B / 352 B) with `seStackHeader`, `seStackGeometryBounds`, `seMaterialStackActive`, `seMaterialGeometryActive/Bound/Lipschitz/Wavelength` (`seMaterialGeometryActive` gated by `ubo.surfaceRuntime.x`), layer/flag/source/channel accessors (`seLayerType/Mode/MaskType/BlendMode/GeoOperation/Space/...`, `seChannelEnabled/Blend/Intensity/Coverage/Scale/Material`). `SE_SPACE_WORLD 0`, `SE_SPACE_SURFACE 1`, `SE_SPACE_OBJECT 2`, `SE_SPACE_TRIPLANAR 3`.
- `SurfaceEffectMaskSample seMaskEvaluate(maskType, q, worldPos, normal, shape, mparams, mdirection, morientation, mextra, seed, pixelQ)` — compact primitive/noise SDF masks with signed distance/coverage/feature scale; `sePatternCoverage(li, q, geomNormal, pixelQ, featureScale)` — unified appearance/geometric pattern coverage seeded by effect type; `seScratchCoverage` cell-hashed scratch lines; local `seFbm3`/`seRidged3`/`seVoronoi3`/`seDomainWarp`/`sePrimitiveDistance` helpers. Graph masks/geometry are evaluated by the field/shading Graph runtime, not this core.
- `void seApplySurfaceEffects(material, ctx, allowNormal, applyDominant, inout albedo, normal, roughness, metallic, ao, wetness, water, reflectionStrength, emissive, height)` — per-contribution layer composition (albedo/normal/roughness/metallic/AO/height/emissive/wetness channels, blend modes, Graph mask/effect, Graph/MaterialLayer sources via the unified request queue with a single `procGraphEvaluateStudioLod()` call site, live Graph additional sources via `seSourceGraphRequest()`, `SURF_PROP_*` masks for additional-source sampling only, RNM normals, combined-height derivative bump, wetness/reflection, mask-only preview, debug counters). Texture/cache fallback samples existing texture arrays through `brushLayer()`. Under `OCTREE_WATER_ONLY_SHADE` the Graph appearance loop is skipped (Graph-backed appearance fail-safe on water secondary hits; non-Graph effects still apply).
- `float seApplyGeometryLayers(int material, uint node, vec3 p, float F)` — geometric Displace/SmoothCarve/SmoothProtrude/SmoothUnion/SmoothIntersection/SmoothSubtraction layers with primitive or Graph masks plus Graph-driven geometric layers (bounded signed displacement), using field-safe `SurfaceMappingContext` spaces and one static Graph geometry evaluator call site (`procGraphEvaluateGeometrySdf`); absent/invalid/non-finite Graph results fail safe.

### Vegetation clump (`vegetation/VegetationClump.glsl`)

- `float vegetationClumpAt(vec3 p)` — deterministic world-space clump density in [0.55, 1] matching `utils::vegetation::clumpAt` on the CPU; consumed by grass acceptance thinning and the `VEGETATION_CLUMP` debug view.

## Types

### Constants (`Locations.glsl`)

| Group | Names |
|-------|-------|
| Vertex attributes | `ATTR_POS 0`, `ATTR_COLOR 1`, `ATTR_UV 2`, `ATTR_NORMAL 3`, `ATTR_BRUSH_INDEX 4`, `ATTR_INSTANCE 5`, `ATTR_HSV 6`, `ATTR_VEG_AUX 7`, `ATTR_VEG_NORMAL 8`, `ATTR_TEXTURE_TYPE 9` |
| Fragment outputs | `FRAG_OUT_COLOR 0`, `FRAG_OUT_NORMAL 1`, `FRAG_OUT_DEPTH 2`, `FRAG_OUT_WATER_BODY 1`, `FRAG_OUT_WATER_COLUMN 2` |
| Varyings | `VARY_SHARPNORMAL 6`, `VARY_UV 7`, `VARY_NORMAL 8`, `VARY_POSWORLD 9`, `VARY_BRUSHPATCH 10`, `VARY_POSLIGHT 11`, `VARY_PLANE_NORMAL 12`, `VARY_WATERDEPTH 12`, `VARY_SHOREDIR 13`, `VARY_FACE_NORMAL 13`, `VARY_ROTFRAC 14`, `VARY_LOCALNORMAL 15`, `VARY_TEXWEIGHTS 16`, `VARY_POSCLIP 17`, `VARY_DEBUG 18`, `VARY_TANGENTWS 19`, `VARY_LOCALPOS 20`, `VARY_SDF 21`, `VARY_BASEPOS 21`, `VARY_COLOR 22`, `VARY_HSV 23`, `VARY_TEXTURETYPE 24`, `VARY_WAVEDIR 25`, `VARY_WINDWAVE 26`, `VARY_VEG_MATERIAL 27` (vegetation: flat terrain material for the texture-driven blade tint) |

### Material-mixing records (`solid/MaterialMixCore.glsl`)

| Type | Fields | Size |
|------|--------|------|
| `MaterialVariationGpu` | `uint materialIndex`, `float weight`, `float bias`, `uint flags` | 16 B |
| `GroupMixerGpu` | `vec4 noise`, `vec4 blend`, `vec4 height`, `uvec4 flags` | 64 B |
| `MaterialGroupGpu` | `GroupMixerGpu mixer`, `MaterialVariationGpu variations[4]`, `uvec4 counts`, `vec4 params`, `vec4 vegetation`, `vec4 vegetationTint` | 192 B |
| `TerrainGroupEntryGpu` | `uint group`, `uint primaryMaterial`, `float weight`, `uint flags` | 16 B |
| `TerrainMixerGpu` | `GroupMixerGpu mixer`, `TerrainGroupEntryGpu groups[4]`, `uvec4 counts` | 144 B |
| `MaterialMixRefGpu` | `uint mode` (0 direct, 1 group, 2 terrain mix, 3 explicit texture mix), `uint index`, `uint primary`, `uint flags` | 16 B |
| `TextureMixerEntryGpu` | `uint material`, `float weight`, `uint group`, `uint flags`, `vec4 vegetation`, `vec4 tintCanopy` | 48 B; `material` may carry the procedural MSB per entry |
| `TextureMixerGpu` | `TextureMixerEntryGpu entries[4]`, `uvec4 counts` (x count) | 208 B; binding 18 |
| `MixContribution` / `MaterialMixResult` | resolved contribution (`material`, `group`, `weight`, `scale`) and the four-entry result; `material` keeps the MSB for procedural lookups | — |
| `CornerMix` | per-corner albedo/normal/roughness/AO, weighted material parameters, `water`/`wet` procedural masks, dominant material/group, group weights/ids, vegetation and canopy | — |

### Debug view ids (`DebugModes.glsl`)

`const int` values, mirroring `src/render/gpu/includes/debug/DebugMode.hpp`:

- 0..9: `DEBUG_MODE_NONE`, `SHADING_NORMAL`, `GEOMETRIC_NORMAL`, `FACE_NORMAL`, `ALBEDO`, `NORMAL_MAP`, `HEIGHT_MAP`, `ROUGHNESS`, `AMBIENT_OCCLUSION`, `TRIPLANAR_WEIGHTS`
- 10..19: `MATERIAL_INDEX`, `UV`, `N_DOT_L`, `LIGHT_VECTOR`, `SHADOW`, `REFLECTION_COLOR`, `REFLECTION_VECTOR`, `FRESNEL`, `TESS_HEAT`, `SKY_REFLECTION`
- 20..29: `REFRACTION_COLOR`, `WATER_NOISE`, `DISPLACEMENT`, `THICKNESS`, `ABSORPTION`, `CAUSTICS`, `DEPTH_SOURCE`, `WATER_COMPOSE`, `WATER_COLOR`, `WATER_DEPTH_SOURCES`
- 30..39: `SCENE_DEPTH`, `REFLECTION_SOURCE`, `WATER_SLOPE`, `WATER_CONTACT`, `WATER_SWELL`, `WATER_FOAM_MASK`, `WATER_SPECULAR_NOISE`, `SHORE_DIRECTION`, `WATER_GERSTNER`, `VEGETATION_LOD`
- 40..49: `CLOUD_SDF`, `CLOUD_BASE_DENSITY`, `CLOUD_COVERAGE`, `CLOUD_WARP`, `CLOUD_EROSION`, `CLOUD_FINAL_DENSITY`, `CLOUD_LIGHTING`, `CLOUD_SHADOWS`, `CLOUD_STEPS`, `CLOUD_SKIP`
- 134..137: `TRANSPORT_LAYERS`, `TRANSPORT_CONTRIBUTION`, `TRANSPORT_MEDIUM`, `TRANSPORT_TRAVERSAL` (unified ray transport diagnostics; 134/135/137 in the octree shade modules, 136 in the post composite)
- 148..167: `SURFACE_EFFECT_STACK`, `SURFACE_EFFECT_LAYER_MASK`, `SURFACE_EFFECT_MASK_DISTANCE`, `SURFACE_EFFECT_COVERAGE`, `SURFACE_EFFECT_SCRATCH`, `SURFACE_EFFECT_EROSION`, `SURFACE_EFFECT_CRACKS`, `SURFACE_EFFECT_POLISH`, `SURFACE_EFFECT_ADDITIONAL_MATERIAL`, `SURFACE_EFFECT_ALBEDO`, `SURFACE_EFFECT_NORMAL`, `SURFACE_EFFECT_ROUGHNESS`, `SURFACE_EFFECT_HEIGHT`, `SURFACE_EFFECT_AO`, `SURFACE_EFFECT_LOD`, `SURFACE_EFFECT_GEOMETRIC_DISPLACEMENT`, `SURFACE_EFFECT_COMBINED_FIELD`, `SURFACE_EFFECT_LIPSCHITZ`, `SURFACE_EFFECT_CLEARANCE`, `SURFACE_EFFECT_RAY_CONSISTENCY` (surface-effect stack/mask/channel/geometry/ray diagnostics; next id 168 is the C++ `Count` sentinel)
- 50..58: `OCTREE_SDF_RAYMARCH`, `ORIGINAL_SDF_SURFACE`, `DISPLACEMENT_MAGNITUDE`, `DISPLACEMENT_BOUNDS`, `DISPLACED_NORMALS`, `DISPLACEMENT_ITERATIONS`, `DISPLACEMENT_STEP`, `DISPLACEMENT_RESIDUAL`, `DISPLACEMENT_SHADOW`
- 59..64: `PRIMARY_LOD`, `SHADOW_LOD`, `SHADOW_VISIBILITY`, `SHADOW_DISTANCE`, `SHADOW_LOD_MISSING`, `PRIMARY_MARCH_ITERATIONS` (split-record primary march-step heat, 0..1024)
- 65..69: `MATERIAL_GROUP` (dominant group hue), `GROUP_MIXER_MASK` (level-1 variation weights in RGB), `TERRAIN_MIXER_MASK` (level-2 group partition in RGB), `FINAL_BLEND_WEIGHTS` (final contribution shares in RGB), `MATERIAL_VARIATION` (dominant texture variation hue)
- 70..75: `VEGETATION_GRASS_DENSITY`, `VEGETATION_BUSH_DENSITY`, `VEGETATION_GROUND_DENSITY`, `VEGETATION_TREE_DENSITY`, `VEGETATION_CANOPY`, `VEGETATION_TYPE` (material-driven vegetation diagnostics; the density views show exactly the values placement consumes, so a mismatch against the visible tufts separates a mixing bug from a placement bug)
- 76..77: `FOREST`, `HIT_LOD` (forest-group coverage and accepted raymarch hit-cell level)
- 78..79: `VISIBILITY_STATE`, `VISIBILITY_OPACITY` (per-pixel visibility-map state and accumulated Q16 opacity; both run on the split solid and water shading pipelines)
- 80..94: `SURFACE_MAPPING_CHECKERBOARD`, `SURFACE_MAPPING_UV_DENSITY`, `SURFACE_MAPPING_TANGENT`, `SURFACE_MAPPING_BITANGENT`, `SURFACE_MAPPING_NORMAL`, `SURFACE_MAPPING_SEEDS`, `SURFACE_MAPPING_CHART_ORIGINS`, `SURFACE_MAPPING_CHART_BOUNDARIES`, `SURFACE_MAPPING_CHART_OVERLAP`, `SURFACE_MAPPING_CHART_IDS`, `SURFACE_MAPPING_INVALID`, `SURFACE_MAPPING_FALLBACK`, `SURFACE_MAPPING_STEPS`, `SURFACE_MAPPING_CURVATURE`, `SURFACE_MAPPING_DISTORTION` (per-material surface texture mapping diagnostics in the solid shading path; the dominant corner's effective material mode is displayed)
- 95..112: `SDF_COMBINED`, `SDF_LAYERS`, `SDF_COMPONENTS`, `SDF_REPETITION_CELLS`, `SDF_CELL_IDS`, `SDF_DISTANCE`, `SDF_NORMAL`, `SDF_MATERIAL_WEIGHTS`, `SDF_LAYER_THICKNESS`, `SDF_GEOMETRIC_RELIEF`, `SDF_LIPSCHITZ`, `SDF_ITERATIONS`, `SDF_EVALUATION_COUNT`, `SDF_EMPTY_SKIP`, `SDF_DETAIL_LOD`, `SDF_SHADOW_CONSISTENCY`, `SDF_WIREFRAME`, `SDF_SEAM` (SDF field/material diagnostics)
- 113..115: `SNOW_WETNESS`, `SURFACE_WETNESS`, `VEGETATION_CLUMP` (shading-only snow melt-crust mask, combined snow/procedural-wet/puddle mask, and the world-space vegetation clump field mirrored from `src/world/vegetation/VegetationClump.hpp`)
- 116..128: `MOON_PHYSICAL_DIAMETER`, `MOON_APPARENT_DIAMETER`, `MOON_MAGNIFICATION`, `MOON_ELEVATION`, `MOON_REFRACTION`, `MOON_COMPRESSION`, `MOON_TRANSMITTANCE`, `MOON_ILLUMINATION`, `MOONLIGHT_INTENSITY`, `MOONLIGHT_DIRECTION`, `MOON_SHADOW_CONTRIBUTION`, `MOON_HALO_CONTRIBUTION`, `MOON_BOUNDARY` (derived Moon appearance/atmosphere/illumination/Moonlight/geometry diagnostics)
- 129..133: `DEBUG_MODE_LAB_METALLIC`, `DEBUG_MODE_LAB_MATERIAL_DISTRIBUTION`, `DEBUG_MODE_LAB_SDF_GEOMETRY`, `DEBUG_MODE_LAB_NOISE_VISUALIZATION`, `DEBUG_MODE_LAB_HEIGHT_RELIEF` (Procedural Texture Lab shader-evaluated preview modes; next id 134 is the C++ `Count` sentinel)

### Blend / mapping / image ids

| Type | Values | Contract |
|------|--------|----------|
| `MaterialBlendMode` indices | 0 Normal, 1 Darken, 2 Multiply, 3 ColorBurn, 4 LinearBurn, 5 DarkerColor, 6 Lighten, 7 Screen, 8 ColorDodge, 9 LighterColor, 10 Overlay, 11 Difference, 12 Exclusion, 13 Subtract, 14 Divide, 15 Hue, 16 Saturation, 17 Color, 18 Luminosity | Mirrors `src/core/types/MaterialProperties.hpp`. |
| `IMAGE_TYPE_*` | `IMAGE_TYPE_IMAGE 0u`, `IMAGE_TYPE_TEXTURE_MIXER 1u`, `IMAGE_TYPE_VIDEO 2u` | `brushMap[].x`; `src/core/types/ImageType.hpp`. |
| `TEXTURE_MAPPING_*` | `TRIPLANAR 0`, `PROJECTION_X 1`, `PROJECTION_Y 2`, `PROJECTION_Z 3`, `ANGULAR 4`, `CUSTOM 5` | Per-vertex `Vertex::textureType`; `src/core/math/TextureType.hpp`. |
| `TEXTURE_AXIS_*` | `X 0`, `Y 1`, `Z 2` | Argument to `textureMappingUV()`. |

## Contracts

- `MoonAtmosphere.glsl` has its own include guard and reads only `sky`; `CelestialSphere.glsl` and `Atmosphere.glsl` both include it, so keep the guard.
- `SceneBindings.glsl` and `Common.glsl` have **no include guard**: include each exactly once per module. `Textures.glsl`, `DebugModes.glsl` and `Hsv.glsl` are likewise unguarded declaration-only headers. `SceneBindings.glsl` pulls the canonical UBO/SSBO types and the named-view decoders; include it before any file that reads `materials[]`, `waterParams[]`, `ubo` or `sky`.
- `Locations.glsl` must precede stage interface declarations; its values mirror the C++ pipeline layouts and attachment order. Geometry-stage varyings must stay at locations ≤ 15.
- `TextureMapping.glsl` requires `materials[]` / `materialMappingNamed()` in scope. `Common.glsl` requires `ubo`, `materials[]`, `materialMappingNamed()`, `heightArray` and `brushLayer()`.
- The decoders read the packed bytes only in the five `Material*Named` builders / `waterParamsNamed()`; do not add a second spelling of the component letters elsewhere. Each `Material*Named` builder lives with its own struct; `waterParamsNamed()` lives with `WaterParamsNamed` so non-scene-bound stages can use it.
- `DebugModes.glsl`, `Locations.glsl`, the blend-mode indices and the mapping ids are GLSL halves of C++ enums. Keep both sides identical.
- Bindings 14–18 must always be written, even before `MaterialMixManager` is ready: `SceneRenderer` binds valid fallbacks (the texture arrays and the materials buffer) at init and replaces them on the texture-refresh path. Bindings 10 (retired water render UBO), 11 (retired 360° cubemap) and 19/20 (removed SSR sources) stay deliberate holes; appending above them keeps every existing index stable.
- Mixing is two levels only and generates no combined texture: level 1 blends one Material Group's variations, level 2 blends the group results (plus the explicit texture-mix mode). Albedo blends all resolved contributions, normals only meaningful shares, roughness/AO only the dominant one. The octree keeps one `int` brush index per vertex; its MSB marks a procedural lookup and is preserved/propagated by the mixing helpers while material-table lookups mask it with `brushBaseIndex()`. The CPU mirror is `src/geometry/materials/MaterialMixEvaluator`.
- Related API: [`../types/API.md`](../types/API.md), [`../ubo/API.md`](../ubo/API.md), [`../ssbo/API.md`](../ssbo/API.md), [`brush/API.md`](brush/API.md), [`foliage/API.md`](foliage/API.md), [`noise/API.md`](noise/API.md), [`octree/API.md`](octree/API.md), [`physics/API.md`](physics/API.md), [`surface/API.md`](surface/API.md), [`src/geometry/sdf/API.md`](src/geometry/sdf/API.md), [`solid/API.md`](solid/API.md), [`src/world/vegetation/API.md`](src/world/vegetation/API.md), [`src/world/weather/API.md`](src/world/weather/API.md), [`wind/API.md`](wind/API.md).

## Procedural shader modularization

`procedural/` is split into `common/` (shared `ProceduralSdf*.glsl` and
`Proc3*.glsl` helpers), `materials/` (13 `Proc3Material<Family>.glsl` family
dispatchers plus one `Proc3Material<Family>_<Subtype>.glsl` recipe file per
material subtype — 108 files — scope-included into `proc3FamilyFields()`),
`graph/` (shared
graph op/domain/primitive/noise/value/material-tint modules) and `effects/`
(one `ProcGraphEffect<Name>.glsl` per realism/displacement effect). See
[`procedural/README.md`](procedural/README.md) and
[`procedural/API.md`](procedural/API.md).
