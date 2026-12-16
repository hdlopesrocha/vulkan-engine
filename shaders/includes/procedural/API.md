# `shaders/includes/procedural/` API

Shared true-3D procedural material evaluator. `ProceduralMaterial3D.glsl` is
binding-free and takes `ProceduralTextureParamsGpu` from
[`../../types/ProceduralTextureParamsGpu.glsl`](../../types/ProceduralTextureParamsGpu.glsl).

## 3D SDF primitive/noise library (`ProceduralSdf.glsl`)

- `uint procSdfHashU(uvec3 v)`, `float procSdfHash3(vec3 cell, float seed)`, `vec3 procSdfGradient3(vec3 cell, float seed)`, `vec3 procSdfFade(vec3 t)`.
- `float procTilePerlin3(vec3 p, vec3 period, float seed)` — periodic 3D gradient noise.
- `float procTileFbm3(vec3 p, vec3 period, int octaves, float persistence, float lacunarity, float seed)` — periodic 3D fBm.
- `ProcVoronoi3 procTileVoronoi3(vec3 p, vec3 period, float jitter, float seed)`.
- `float procSdRoundBox(vec3 p, vec3 b, float r)`, `procSdSphere(vec3 p, float r)`, `procSdEllipsoid(vec3 p, vec3 r)`, `procSdCapsule(vec3 p, vec3 a, vec3 b, float r)`, `procSdVerticalCapsule(vec3 p, float h, float r)`, `procSdCylinder(vec3 p, float h, float r)`, `procSdTorus(vec3 p, vec2 t)`, `procSdHexPrism(vec3 p, vec2 h)`, `float procSdHexagon2(vec2 p, float r)`.
- `float procOpSmoothUnion(float a, float b, float k)`, `procOpSmoothSubtraction(float a, float b, float k)`, `procOpSmoothIntersection(float a, float b, float k)`.
- Analytic top-surface helpers (`procRoundBoxTop`, `procSphereTop`, `procEllipsoidTop`, `procDomeTop`, `procBarrelTop`, `procHexTop`) and cavity helpers (`procJointAO`, `procGapAO`, `procSdfOcclusion`).

## True 3D evaluator (`ProceduralMaterial3D.glsl`)

| Type | Fields |
|---|---|
| `Proc3Cell` | `vec3 local`, `vec3 cell`, `float hash`, `float hash2`, `float edge` |
| `Proc3Fields` | `float sdSolid`, `float sdAccent`, `float accentMask`, `float gapEstimate`, `float bump`, `float cellHash`, `float macro`, `float accentBias` |
| `Proc3Sample` | `float height`, `float relief`, `vec3 albedo`, `float roughness`, `float ao`, `float primaryWeight`, `float secondaryWeight`, `float jointWeight`, `float accentWeight` |

- `vec4 proc3NormalizedPct(const ProceduralTextureParamsGpu p)` — normalized `componentA` percentages with a safe fallback.
- `float proc3Wave(vec3 q, vec3 freq, float seed)`, `proc3Wave1(vec3 q, float freq, float seed)` — cheap analytic periodic 3D wave field (integer frequencies, three cross-coupled integer-harmonic sine terms) used by the structural geometry evaluator so ray-march field samples need no hash noise.
- `float proc3Fbm(vec3 q, float freq, int octaves, float seed)` — periodic 3D fBm reserved for shading detail/colour/roughness breakup; compiled out under `OCTREE_PROCEDURAL_GEOMETRY_ONLY`.
- `vec3 proc3Warp(vec3 q, float amount, float seed)` — periodic 3D domain warp using the analytic waves.
- `Proc3Cell proc3Cell(vec3 q, vec3 counts, int bond, float seed)` — integer-periodic 3D cell lattice (`bond`: 0 regular, 1 3D interleaved running bond with alternating Y layers shifted by half a brick in both X and Z so all faces stagger, 2 third-row stagger), wrapped cell hashes and local coordinates in `[-0.5,0.5]^3`.
- `Proc3Accent proc3BuildAccent(const ProceduralTextureParamsGpu p, vec3 q, float gapMask, float seed, float bias)` — accent blob mask/SDF from percentage-calibrated 3D fBm biased into crevices.
- `Proc3Fields proc3FamilyFields(const ProceduralTextureParamsGpu p, const vec3 q)` — dispatches all 13 families/subtypes and returns structural SDF, accent SDF/mask, gap estimate, cell hash, macro noise and optional bump feature. Under `OCTREE_PROCEDURAL_GEOMETRY_ONLY` the geometry solid/accent SDF and macro values are produced but bump-only and accent-mask/shading writes are compiled out.
- `float proc3ReliefField(const ProceduralTextureParamsGpu p, const Proc3Fields f)` — signed normalized relief in `[-1,1]`, positive outward (full/shading variants only; compiled out under `OCTREE_PROCEDURAL_GEOMETRY_ONLY`).
- `vec4 proc3ComponentWeights(const ProceduralTextureParamsGpu p, const Proc3Fields f)` — resolved `(primary, secondary, joint, accent)` weights from the component percentages and organic mixing (full/shading variants only).
- `float procMaterial3DSolidWorld(const ProceduralTextureParamsGpu p, const vec3 q, const float tileWorld)` — world-metre signed distance of the true 3D solid/gap material components (`negative = solid component volume`, `positive = joint/gap void`), used by the raymarcher's CSG shell composition.
- `float procMaterial3DField(const ProceduralTextureParamsGpu p, const vec3 q)` — scalar normalized relief field used only by slice/preview and raster fallback helpers; the ray-marched solid path uses `procMaterial3DSolidWorld()` with true CSG. Compiled out under `OCTREE_PROCEDURAL_GEOMETRY_ONLY`.
- `float procMaterial3DHeight(const ProceduralTextureParamsGpu p, const vec3 q)` — normalized `0.5 + 0.5 * relief` height (full/shading variants only).
- `Proc3Sample procEvaluateMaterial3D(const ProceduralTextureParamsGpu p, const vec3 q)` — full world-space material sample: geometry relief, height, linear albedo, roughness, AO and resolved component weights; evaluates `proc3FamilyFields` once and uses `proc3Wave1` for grain with `proc3Fbm` for detail. Compiled out under `OCTREE_PROCEDURAL_GEOMETRY_ONLY`.

## Scene bridge (`ProceduralMaterialScene.glsl`)

Requires `SceneBindings.glsl` (`proceduralMaterialParams[]` at set 0 binding 45, `ubo`, `BrushIndex.glsl`).

- `ProceduralTextureParamsGpu proc3BrushParams(int brush)` — profile lookup by `brushBaseIndex(brush)`.
- `bool proc3BrushEnabled(int brush)` — true for a procedural brush whose profile has `componentB.w > 0.5`.
- `float proc3WorldScale(vec2 uvScale, float contributionScale)`, `vec3 proc3TileCoord(vec3 worldPos, vec2 uvScale, float contributionScale)` — world-anchored isotropic 3D tile coordinate.
- `float proc3ReliefMeters(const ProceduralTextureParamsGpu p)` — `componentB.y * shapeD.w * shapeB.w` physical amplitude (metres).
- `float proc3DisplacementMeters(int brush, vec3 worldPos, vec2 uvScale, float contributionScale)` — signed world-space 3D SDF displacement (full/shading variants only; compiled out under `OCTREE_PROCEDURAL_GEOMETRY_ONLY`).
- `float proc3NormalizedHeight(int brush, vec3 worldPos, vec2 uvScale, float contributionScale)` — normalized height for bump-mix/debug (full/shading variants only).

## Preview lighting (`ProceduralPreview.glsl`)

- `const float kProceduralPreviewNormalScale = 0.016` — shared height-gradient slope factor for the generator normal stage and thumbnail normal derivation.
- `vec3 procPreviewLighting(vec3 albedo, vec3 normalEncoded, float roughness, float ao)` — fixed studio light (normalized encoded normal, diffuse + roughness-dependent specular + AO ambient) with display gamma; shared by `ProceduralTexturePreview.comp` and `ProceduralTextureThumbnail.comp` so the full preview and 64x64 material-picker sample match.

## Generator adapter (`ProceduralTextureFields.glsl`)

- `struct ProcTexSample { float height; vec3 albedo; float roughness; float ao; }`
- `ProcTexSample procEvaluateTexture(const ProceduralTextureParamsGpu p, vec2 uv)` — binding-free helper evaluating `procEvaluateMaterial3D(p, vec3(uv, 0.5))` and clamping to the generator's channel ranges. The surface/normal/preview compute stages bind `procTex` via `../../ssbo/ProceduralTextureParams.glsl`; the thumbnail pass binds the full 113-record profile array and evaluates every base in one dispatch.

## Contracts

- `q` is the world tile coordinate `worldPos * worldUVScale`; every family cell lattice and noise uses integer periods so the 3D material tiles seamlessly in all three axes.
- Percentages in `componentA` are normalized by `proc3NormalizedPct`; primary/secondary split the solid area, joint owns recessed gaps, accent scales its 3D blob coverage, and `componentB.x` (`organicBlend`) widens/noise-perturbs boundaries.
- Geometry CSG evaluated by `procMaterial3DSolidWorld` and shading sampled by `procEvaluateMaterial3D` use the same `Proc3Fields` composition; `componentB.y` is the physical shell/relief depth in metres scaled by `relief * bumpAmplitude`. The raymarcher unions/carves this 3D solid field with the base terrain inside `|d_base| <= R`, producing true silhouette/overhang geometry rather than a normal-offset height map.
- `ProceduralMaterial3D.glsl`, `ProceduralTextureFields.glsl` and `ProceduralPreview.glsl` must stay free of descriptor bindings; generator single-profile binding 0 lives in `shaders/ssbo/ProceduralTextureParams.glsl` (`ProceduralTextureThumbnail.comp` declares its own 113-record array binding), scene binding 45 in `shaders/ssbo/ProceduralMaterialTable.glsl` via `SceneBindings.glsl`.
- Family ids/subtype counts mirror `services/ProceduralTextureFamily.hpp`; catalogue/defaults live in `services/ProceduralTextureCatalog.*` / `ProceduralTextureSettings.*`.
- See [`../../../docs/procedural_materials.md`](../../../docs/procedural_materials.md).
