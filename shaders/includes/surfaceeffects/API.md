# `shaders/includes/surfaceeffects/` API

Requires `SceneBindings.glsl` (including `ssbo/SurfaceEffectStack.glsl`) and
`ubo` before use; `SurfaceEffectShading.glsl` also requires
`../surface/SurfaceRuntime.glsl` (which includes `ProceduralSdfGraph.glsl`).
Included by `SolidSurface`/`MaterialMixSample` and `RaymarchField` paths.

## Bindings

- `layout(std430, set = 0, binding = 47) readonly buffer SurfaceEffectStacks { SurfaceEffectStackGpu surfaceEffectStacks[]; };`
- `layout(std430, set = 0, binding = 48) readonly buffer SurfaceEffectLayers { SurfaceEffectLayerGpu surfaceEffectLayers[]; };`

## Constants (`SurfaceEffectCommon.glsl`)

`SE_TYPE_NONE 0`, `SE_TYPE_SCRATCHES 1` … `SE_TYPE_MINERAL 16`, `SE_TYPE_GRAPH 17`, `SE_TYPE_MATERIAL_LAYER 18`, `SE_TYPE_SMOOTH_SDF 19`; `SE_MODE_VISUAL 0`, `SE_MODE_GEOMETRIC 1`; `SE_MASK_NONE 0` … `SE_MASK_GRAPH 18`; `SE_BLEND_NORMAL 0` … `SE_BLEND_MASKED_MATERIAL 6`; `SE_GEO_DISPLACE 0`, `SMOOTH_CARVE 1`, `SMOOTH_PROTRUDE 2`, `SMOOTH_UNION 3`, `SMOOTH_INTERSECTION 4`, `SMOOTH_SUBTRACTION 5`; `SE_SPACE_WORLD 0`, `SE_SPACE_SURFACE 1`, `SE_SPACE_OBJECT 2`, `SE_SPACE_TRIPLANAR 3`; stack flags `SE_STACK_ACTIVE_BIT 1u`, `SE_STACK_MASK_ONLY_BIT 2u`, `SE_STACK_PREVIEW_BYPASS_BIT 4u`.

## Accessors (`SurfaceEffectCommon.glsl`)

```glsl
bool seStackIndexValid(int material);
uvec4 seStackHeader(int material);
vec4 seStackGeometryBounds(int material);
bool seMaterialStackActive(int material);
bool seMaterialGeometryActive(int material);
float seMaterialGeometryBound(int material);
float seMaterialGeometryLipschitz(int material);
float seMaterialGeometryWavelength(int material);
uint seLayerFlags(int li); uint seLayerType(int li); uint seLayerMode(int li);
int seLayerMaskType(int li); int seLayerBlendMode(int li); int seLayerGeoOperation(int li);
int seLayerSpace(int li); bool seLayerGraphEntry(int li);
int seLayerMaterial(int li); int seLayerGraph(int li); int seLayerMaskGraph(int li);
bool seChannelEnabled(int li, int ch); int seChannelBlend(int li, int ch);
float seChannelIntensity(int li, int ch); float seChannelCoverage(int li, int ch);
float seChannelScale(int li, int ch); int seChannelMaterial(int li, int ch);
```

Channels are `0 albedo, 1 normal, 2 roughness, 3 metallic, 4 ao, 5 height, 6 emissive, 7 wetness`. Material indices are `-1` when absent (`sources` float `-1`, `channelMat*` `0xFFFFFFFF`).

## Mask/pattern core (`SurfaceEffectMaskCore.glsl`)

```glsl
struct SurfaceEffectMaskSample { float distance; float coverage; float gradient; float featureScale; };
struct SurfaceEffectVoronoi { float f1; float edge; float hash; };

vec3 seSafeNormalize(vec3 v, vec3 fallback);
float seCoverageFromDistance(float d, float edge, float pixelQ);
float seLodFade(float pixelQ, float featureQ, float lodScale, float lodBias);
float seSmoothMin(float a, float b, float k);
float seSmoothMax(float a, float b, float k);
float seHash13(vec3 p);
float seCellHash01(vec3 cell, float seed, float channel);
float seValueNoise3(vec3 p, float seed);
float seOctaveBudget(float qPixel);
float seFbm3(vec3 q, float seed, float budget);
float seRidged3(vec3 q, float seed, float budget);
SurfaceEffectVoronoi seVoronoi3(vec3 q, float seed, float jitter);
vec3 seDomainWarp(vec3 q, float warp, float seed);
float sePointSegmentDistance(vec3 p, vec3 a, vec3 b);
float seSdBox(vec3 p, vec3 b);
float seSdTruncatedCone(vec3 p, float h, float r1, float r2);
float sePrimitiveDistance(int maskType, vec3 p, vec4 shape);
SurfaceEffectMaskSample seMaskEvaluate(int maskType, vec3 q, vec3 worldPos, vec3 normal,
    vec4 shape, vec4 mparams, vec4 mdirection, vec4 morientation, vec4 mextra,
    uint seed, float pixelQ);
float seScratchCoverage(vec3 q, vec3 normal, vec3 dirW, vec4 params,
    vec4 maskParams, vec4 maskExtra, uint seed, float pixelQ, out float featureScale);
float sePatternCoverage(int li, vec3 q, vec3 geomNormal, float pixelQ, out float featureScale);
```

`seMaskEvaluate` handles primitive SDF masks with cell repetition/jitter/
variation and pixel-footprint edge coverage, Voronoi/Worley/Fracture cell
fields, Perlin/fBm/Ridged/anisotropic noise fields and lod options. Graph
masks (`SE_MASK_GRAPH`) are evaluated outside this core by the geometry field
(`SurfaceEffectField.glsl` via `procGraphEvaluateGeometrySdf`) and the shading
layer (request queue via `procGraphEvaluateStudioLod`). `sePatternCoverage`
maps all `SurfaceEffectType` operators to shared fBm/ridged/Voronoi/scratch
fields with type-specific thresholding, normal bias and feature scale;
Polish/Graph/MaterialLayer/SmoothSdf pass through at coverage 1.

## Shading (`SurfaceEffectMask.glsl`, `SurfaceEffectShading.glsl`)

```glsl
float seLayerPatternCoverage(int li, vec3 q, vec3 worldPos, vec3 geomNormal,
                             float pixelQ, out float featureScale);
```

`SurfaceEffectShading.glsl` exposes:

```glsl
struct SurfaceEffectContext { vec3 basePos, hitPos, geomN, surfaceN, triW;
    vec2 uvX, uvY, uvZ, uvScale; float contributionScale, pixelWorld;
    bool triplanar, surfaceMapped; vec2 mappedTextureUV, mappedCoord;
    vec3 T, B; };
struct SurfaceEffectMaterialSample { vec3 albedo; vec3 normal;
    float roughness, metallic, ao, height, wetness, water, opacity;
    vec3 emissive; bool valid; };
struct SurfaceEffectLayerCoord { vec3 q; float pixelQ, scaleMin, freq;
    vec3 T, B; };
struct SeGraphSample { vec3 albedo; float roughness, metallic, ao, height,
    water, wet, sd, validity; };

void seBuildFrame(vec3 n, out vec3 T, out vec3 B);
vec3 seBlendAlbedoValue(vec3 base, vec3 detail, int mode, float amount);
float seBlendScalarValue(float base, float detail, int mode, float amount);
vec3 seBlendNormalsRNM(vec3 baseN, vec3 detailN, vec3 geomN, float amount);
SurfaceEffectLayerCoord seLayerCoord(int li, SurfaceEffectContext ctx, float channelScale);

SeGraphSample seEmptyGraphSample();
SeGraphSample seEvaluateGraphRequest(int graphIndex, bool useEntry, uint seed,
                                     vec3 q, float qPixel);
bool seGraphSampleValid(SeGraphSample g);
bool seSourceGraphRequest(int src, float scale, SurfaceEffectContext ctx,
                          out int graphIndex, out uint seed,
                          out vec3 q, out float qPixel);
SurfaceEffectMaterialSample seGraphSampleToSourceMaterial(
    SeGraphSample g, SurfaceEffectContext ctx, uint props);
SurfaceEffectMaterialSample seSampleSourceMaterial(
    int src, float scale, SurfaceEffectContext ctx, uint props);
bool seBuildLayerGraphRequest(int li, int type, int maskType,
    int effectGraph, int maskGraph, int layerMat, SurfaceEffectContext ctx,
    vec3 coordQ, float coordPixelQ, uint layerSeed, int r,
    out int outGraph, out uint outSeed, out bool outUseEntry,
    out vec3 outQ, out float outPixelQ);
SurfaceEffectMaterialSample seBuiltinSample(int li, int type,
    SurfaceEffectContext ctx, vec3 baseAlbedo);
void seApplySurfaceEffects(int material, SurfaceEffectContext ctx,
    bool allowNormal, bool applyDominant,
    inout vec3 albedo, inout vec3 normal, inout float roughness,
    inout float metallic, inout float ao, inout float wetness,
    inout float water, inout float reflectionStrength,
    inout vec3 emissive, inout float height);
```

`seLayerCoord()` builds a field-safe `SurfaceMappingContext` via
`surfBuildMappingContext()` using the layer's `SE_SPACE_*` space; for visual
`SE_SPACE_SURFACE` layers it overrides with prepared cached chart coordinates
and tangent frame when available. `seSourceGraphRequest()` recognises a live
Graph-backed additional source (procedural non-Lab brush with
`componentB.w > 0.5` and a present definition graph); request slots `0..10` in
`seBuildLayerGraphRequest()` cover the layer Graph, mask Graph, layer material
source and eight per-channel overrides/scales. `seApplySurfaceEffects()` runs
the per-layer queue once per layer and a single
`procGraphEvaluateStudioLod()` call site. `SURF_PROP_*` masks select requested
additional-source properties in `seSampleSourceMaterial()` /
`seGraphSampleToSourceMaterial()`. Under `OCTREE_WATER_ONLY_SHADE` the Graph
queue loop is compiled out: Graph-backed appearance layers/masks/sources fail
safe (empty sample) on water secondary hits while non-Graph Surface Effects
still apply. `seSampleSourceMaterial()` samples texture arrays (including the
generated procedural cache layer through `brushLayer()`) and never recursively
applies the source stack.

Global debug/diagnostic state (read by `SolidSurface.glsl`): `gSeLastCoverage`,
`gSeLastMaskDistance`, `gSeScratchField`, `gSeErosionField`, `gSeCrackField`,
`gSePolishMask`, `gSeActiveLayerCount`, `gSeEvaluatedLayerCount`,
`gSeGraphEvaluations`, `gSeMaskEvaluations`, `gSeTextureSamples`,
`gSeGeometricFieldEvaluations`, `gSeAdditionalAlbedo`,
`gSeAdditionalWeight`, `gSeComposedHeight`.

Contracts: appearance layers are applied only after base PBR sampling in
`evaluateCornerMix()`; Graph evaluation uses one call site around
`procGraphEvaluateStudioLod()` inside the request queue. The Graph runtime is
available in flat modules through `SurfaceRuntime.glsl`; only legacy `Proc3` is
excluded by `OCTREE_NO_PROCEDURAL_SDF`/`OCTREE_NO_LEGACY_PROCEDURAL`, and
`OCTREE_PROCEDURAL_GEOMETRY_ONLY` compiles out the value interpreter while
keeping the structural geometry evaluator. Additional material samples read
only base texture/PBR records (or live Graph materials) and never recursively
apply the sampled material's stack; RNM normals and combined-height derivatives
are normalized and finite; height channel changes never feed the geometric SDF
field.

## Geometry field (`octree/SurfaceEffectField.glsl`)

`seApplyGeometryLayers(int material, uint node, vec3 p, float F)` (documented
in [`../octree/API.md`](../octree/API.md)) uses
`surfBuildMappingContext()`/`surfLayerPatternCoord()`, supports primitive and
Graph masks plus Graph-driven geometric layers as bounded signed displacements
(clamped to `maxBound`), and fails safe on absent/invalid/non-finite Graph
results. Geometry activation requires `ubo.surfaceRuntime.x != 0` and
`SE_STACK_ACTIVE_BIT` with a geometric layer; it no longer depends on the
legacy displacement master.
