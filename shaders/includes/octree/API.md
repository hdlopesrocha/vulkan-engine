# `shaders/includes/octree/` API

Octree raymarch infrastructure: the node table, table traversal, bit-exact cell solving (shared with the raster mesher), terrain material classification, the true-displacement field, the primary/shadow marches and the shared shading body. The raymarch hit position and normal are the direct ray hit and field gradient; no cell vertex is solved in the march.

## Entry points / bindings

No stage entry point. The consumer entry points are [`../../renderer/octree/`](../../renderer/octree/) (`OctreeRaymarchTelemetry.frag`, `OctreeRaymarchTrace.frag`, `OctreeRaymarchShade.frag`, `OctreeRaymarchWaterShade.frag`) and the octree compute passes. The dormant `OctreeRaymarch.frag` is neither built nor loaded.

Bindings declared here:

| File | Binding | Declaration |
|------|---------|-------------|
| `RaymarchTable.glsl` | set 2 binding 0 | `readonly buffer RaymarchNodes { RaymarchNode rmNodes[]; }` |
| `RaymarchTable.glsl` | set 2 binding 1 | `readonly buffer RaymarchRoots { RaymarchRoot rmRoots[]; }` |
| `../procedural/ProceduralMaterialScene.glsl` (via `SceneBindings.glsl`) | set 0 binding 45 | `readonly buffer ProceduralMaterialParamsTable { ProceduralTextureParamsGpu proceduralMaterialParams[]; }` |
| `RaymarchPrelude.glsl` | set 0 binding 19 | `sampler2D ssrColorTex` |
| `RaymarchPrelude.glsl` | set 0 binding 20 | `sampler2D ssrDepthTex` |
| `RaymarchPrelude.glsl` | set 1 binding 0 | brush block, via [`../brush/BrushSdf.glsl`](../brush/BrushSdf.glsl) |
| `RaymarchPrelude.glsl` | push constant `OctreeRaymarchPush` | `vec4 viewport` (xy target extent), `uint rootCount`, `uint tableVersion`, `uint nodeCount`, `uint flags` (bit 1 = cheap child-exit test, bit 2 = opt-in water distance caps), `uint hiddenRootMask`, `uint primarySteps` (primary camera-march budget, default 1024), `float opacityThreshold`, `uint visibilityFlags` (bit 3 visibility map/opacity, bit 4 GPU stats), `uint opacityLayers`, `float visibilityWeightEpsilon` |
| `../RayVisibility.glsl` (included by `RaymarchPrelude.glsl`) | set 3 bindings 3/4 | `RayVisibilityBuffer` (`uvec2 rvmPixels[]`, 8 B/px) and `RayVisibilityStatsBuffer` (`uint rvmStats[]`, 80 words) |

Include order: `RaymarchTable.glsl` first; `RaymarchPrelude.glsl` then pulls `Locations.glsl`, `SceneBindings.glsl`, `weather/Gerstner.glsl`, `DebugModes.glsl`, `Textures.glsl`, `brush/BrushSdf.glsl`, `Common.glsl`, the solid helpers, `DisplacementField.glsl`, `weather/Snow.glsl`, `Hsv.glsl`, `Perlin.glsl` and `weather/WindField.glsl`. `RaymarchShadeBody.glsl` must come after the prelude (it declares `outColor` and includes `SolidSurface.glsl`).

## Functions

### Node table (`RaymarchTable.glsl`)

- `int rmNodeChild(uint id, int slot)` — child node index from `childBase` + presence-mask popcount; -1 when absent.
- `bool rmNodeIsLeaf(uint id)` — `RM_FLAG_LEAF` test.
- `bool rmNodeChildPruned(uint id, int slot)` — node-cap-pruned surface child.
- `int rmNodeChildType(uint id, int slot)` — two-bit `SpaceType` of an absent child slot.
- `vec3 rmNodeMin(uint id)` / `float rmNodeSize(uint id)` — node cube.
- `float rmNodeSdf(uint id, int idx)` — corner `idx` (0..7).
- `bool rmIsFinite(float v)` — rejects NaN/Inf.
- `float rmTrilinearSdf(float sdf[8], vec3 mn, float sz, vec3 p)` — trilinear field over the finite corners, renormalized; all-unknown cells return `RM_INF`.
- `float rmTrilinear(uint id, vec3 p)` — `rmTrilinearSdf()` over a node's stored corners.
- `float rmInvComp(float v)` — guarded reciprocal for ray/AABB slabs.
- `bool rmRayBoxInv(vec3 boxMin, vec3 boxSize, vec3 ro, vec3 inv, out float t0, out float t1)` — ray/AABB entry/exit; `boxSize` is a `vec3` extent.
- `bool rmRayBoxInv(vec3 boxMin, float boxSize, vec3 ro, vec3 inv, out float t0, out float t1)` — cube overload.

### Cell solver (`SdfCell.glsl`)

- `bool sdfIsFinite(float v)` — sentinel-safe finite test.
- `vec3 sdfCellCorner(vec3 mn, float sz, int idx)` — corner position; bit2 = x, bit1 = y, bit0 = z.
- `int sdfEvalType(float sdf[8])` — `SDF_TYPE_EMPTY` / `SURFACE` / `SOLID`.
- `vec3 sdfCellNormal(float sdf[8], vec3 mn, float sz, vec3 position)` — analytic trilinear gradient normal.
- `vec3 sdfCellPosition(float sdf[8], vec3 mn, float sz)` — Surface-Nets mass-point vertex for the raster mesher; the raymarch does not call it.

### Material classification (`LandBrush.glsl`, `RaymarchMaterial.glsl`)

- `LAND_SOURCE_COUNT` / `LAND_MIXER_FIRST` — source-pack count and first generated mixer layer; `LAND_SOURCE_COUNT` must equal `sceneTextureTriples().size()`.
- `float landBiomeShape(vec2 p, vec2 warpP)` — biome field shape in [0,1].
- `int landGroundBase(int band)` / `int landGroundSeam(int band)` / `float landBiomeField(vec2 xz)` / `int landBiomeMaterial(vec2 xz)` — 15-entry **dry highland** palette (grass 001/003/004/005, ground grass, forest ground 002/003, forest floor, leaves, dirt 007/008, dirt 006, pebbles 005/006, canyon rock) used above the sand band, with seams between consecutive entries. Stone paths are not classified. The field runs at a ~600 m dominant wavelength.
- `int landShoreBase(int band)` / `int landShoreSeam(int band)` / `int landShoreMaterial(vec2 xz)` — 8-entry **shore** palette (mud 001, wet ground 002/003, mud rocks, wet pebbles, pebbles 005, sand 007/002) selected only at `pos.y <= LAND_WET_MAX_LEVEL` (6 m above the water line). `landRockMaterial(xz, height)` likewise resolves the wet-rock band and its seams to dry rock above that level.
- `int landRockBase(int band)` / `int landRockSeam(int band)` / `float landRockField(vec2 xz)` / `int landRockMaterial(vec2 xz)` — seven-entry steep-face palette (Rough_rock_021/006/018/001, rock moss, wet rocks, canyon rock) with seams; the field runs at ~830 m.
- `int landMaterialIndex(in vec3 pos, in vec3 normal)` — full height/slope/biome classifier (returns a base material index/sentinel).
- `int resolveLandBrush(in int brush, in vec3 pos, in vec3 normal)` — resolves the `LAND_BRUSH_INDEX` base sentinel; preserves the procedural MSB on the classified material via `brushMakeProcedural()`.
- `int rmResolveMaterialAtCorners(int raw, vec3 pos, vec3 n)` — cached-payload material resolution at a surface sample; checks `brushBaseIndex()` for the LAND/NORMAL sentinels and preserves the procedural MSB on the resolved material (including the NORMAL +Y base-0 result).
- `float rmLipBound(float sdf[8], float sz)` — conservative Lipschitz bound; 2.0 for non-finite corners.

### Displacement field (`DisplacementField.glsl`)

- `bool rmIsSolidPattern(int type)` / `bool rmIsPrimitivePattern(int type)` — pattern class tests.
- `RmDisplacement rmDisplacementParams(int material)` — resolve a material's displacement configuration. A procedural brush whose profile has `componentB.w > 0.5` resolves as `procedural = true` with `amplitude/maxAbs = proc3ReliefMeters(profile)` (shell depth R in metres). `rmBaseFieldEx()` composes the world-metre solid/gap field `procMaterial3DSolidWorld()` with the base terrain as true CSG inside the shell `|d_base| <= R` (union of clipped solid components, subtraction of clipped void components), flags it as a CSG field, and `rmHitAllowed()`/`rmResolveHitShading()` use `rmCsgNormal()` for the true geometry normal. `rmDisplacementWavelength()` returns the feature wavelength from world tile/cell size and relief depth. `rmDisplacementValue()` keeps the scalar slice helper for fallback only.
- `bool rmDisplacementActive(int material)` / `bool rmSecondaryCsgActive(int material)` / `bool rmProceduralCsgActive(int material)` / `bool rmCsgConfinedToBase(int material)` — feature gates (`rmProceduralCsgActive` selects the live 3D SDF CSG path).
- `float rmDisplacementBound(int material)` — conservative `|h|` bound.
- `bool rmCanSkipDisplacedChild(uint node, int childType, vec3 childMin, float childSize, float dispBound)` — conservative empty/solid child skip under displacement: samples the parent trilinear field at the eight child corners; because a multilinear field on a subcube is the multilinear interpolation of those corners, their min/max bound the base field over the whole child. An Empty child is skipped when `min > dispBound` and a Solid child when `max < -dispBound`. Restores empty-space skipping for procedural/displaced materials away from the surface.
- `float rmHeightSampleLod(vec2 uv, int layer, bool invertHeight, bool invertWidth, float lod)` — explicit-LOD height fetch.
- `float rmSampleDisplacementHeight(RmDisplacement d, MaterialNamed m, int texType, vec2 uvScale, vec3 p, vec3 n, float lod)` — one material's height sample.
- `float rmDisplacementValue(RmDisplacement d, MaterialNamed m, int material, int texType, vec2 uvScale, vec3 p, vec3 n, float lod)` — signed world-space `h(p)`.
- `float rmPatternShape(RmDisplacement d, vec3 p)` / `float rmPatternDisplacement(RmDisplacement d, vec3 p)` — secondary pattern shape/displacement.
- `float rmSecondarySdf(RmDisplacement d, vec3 p)` — secondary CSG field (union/intersection/subtract).
- `float rmShapeWavelength(RmShape s, RmDisplacement d, vec3 axis, float repeat)`.
- `float rmDisplacementWavelength(RmDisplacement d, vec2 uvScale, float nodeSize, float legacyTessLevels)`.
- `float rmSecondaryStepScale(RmDisplacement d)` — conservative CSG step scale for the spatial blend ramp and the ridged-noise mask (whose crest gradient exceeds the half-distance bound); returns `1.0` when neither applies.

Internal pattern helpers (not consumer-facing): `rmSdHexagon2`, `rmTriangleScale`, `rmHexagonScale`, `rmStarIcosahedronSdf`, `rmSolidReferenceRadius`, `rmPlatonicSdf`, `rmSolidLocalSdf`, `rmPrimitiveWorldExtent`, `rmPrimitiveFitScale`, `rmSourceShape`, `rmTargetShape`, `rmBlendActive`, `rmShapeLocalExtent`, `rmPatternHash01`, `rmPatternHash3`, `rmPatternFrame`, `rmSolidPatternShape`, `rmShapeMaskEdge`, `rmSdSegment2`, `rmSdFrustumLocal`, `rmPrimitiveLocalSdf`, `rmShapeLocalSdf`, `rmShapeWorldSdf`, `rmPrimitivePatternShape`, `rmBlendAmount`, `rmBlendPatternShape`, `rmBlendPatternDisplacement`, `rmSolidPatternDisplacement`, `rmVoronoi2D`, `rmRidgedNoise`, `rmNoisePatternShape`, `rmNoisePatternDisplacement`, `rmScalePatternHeight`, `rmScalePatternShape`, `rmGeometricVoronoiSdf`.

### Snow field (`RaymarchPrelude.glsl` + `../weather/Snow.glsl`)

- `float rmBaseFieldEx(uint id, vec3 p, int material, bool waterRoot, out float base, out float maxDisp, out bool csgField)` — the material displacement/CSG field only.
- `float rmFieldEx(uint id, vec3 p, int material, bool waterRoot, out float base, out float maxDisp, out bool csgField)` — `rmBaseFieldEx` minus the dynamic snow height; widens `maxDisp` by the snow bound.
- `float rmField(...)` / `bool rmFieldDisplacementActive(int material)` — shadow/AO field access and the conservative offset gate.
- `rmRootTestBox` also expands the stored surface AABB by the snow bound when snow is active (and by `ubo.displacementMaxBound` for displaced solid roots).

### Primary march and helpers (`RaymarchPrelude.glsl`)

- `bool rmRootVisible(uint root)` — `hiddenRootMask` gate for the impostor hand-off.
- `float rmPixelWorldSize(float t)` — world size of one pixel at ray distance `t`.
- `float rmHitEpsilon(float nodeSize, float t)` — distance-adaptive hit tolerance.
- `float rmLodCellSize(float t)` — screen-space LOD target cell size.
- `float rmField(uint id, vec3 p, int material, bool waterRoot, out float base, out float maxDisp)` — bumped field plus base/bound.
- `float rmFieldEx(uint id, vec3 p, int material, bool waterRoot, out float base, out float maxDisp, out bool csgField)` — `rmField()` plus CSG flag.
- `float rmRefineHit(uint node, vec3 ro, vec3 rd, int material, bool waterRoot, float tPrev, float dPrev, float t, float d, float eps)` — bracketed crossing refinement.
- `vec3 rmDisplacedNormal(uint id, int material, vec3 p, vec3 baseNormal, float eps, out float dispAtHit)` — displaced-surface normal.
- `RmSurfaceBlend rmBlendAtHit(uint root, uint hitId, vec3 baseHit, vec3 displacedHit, bool applyDisplacement)` — three-brush barycentric blend.
- `bool rmMarchRoot(uint root, vec3 ro, vec3 rd, vec3 invRd, float tMax, bool haveRootInterval, float rootT0, float rootT1, float tStart, out uint hitNode, out float hitT, out int hitBrush, out vec3 hitNormal, bool waterRoot, int stepBudget)` — march one layer root from `max(t0, tStart)`; the absolute field traverses a solid interior until the next front crossing or root exit (used by transparent continuation). Front crossings are also accepted at node boundaries from a prior inside/outside sample or after skipping an all-outside (`RM_TYPE_EMPTY`) child; the same-material gate applies to displaced/CSG fields.
- `bool rmMarchSolidRoots(vec3 ro, vec3 rd, int stepBudget, uint rayClass, float visibilityWeight, float tStart, out uint hitRoot, out uint hitNode, out float hitT, out int hitBrush, out vec3 hitNormal)` — compact solid-root march for water reflection/refraction with mandatory `rvmTestRay()` (zero steps on rejection); `stepBudget` clamped to `[1, RM_SECONDARY_STEPS]`. It samples `rmFieldEx` via `rmFindNodeAtImpl` starting at `max(t0,tStart)`, refines a positive-to-zero crossing with `rmRefineCrossing`, validates with `rmHitAllowed`, and keeps the closest accepted hit. The water lobe loop uses it for front-to-back multi-layer opacity accumulation (continuation advances `tStart` behind a transparent hit), and it replaces `rmMarchRoot` in the water shader so the heavy full traversal is not compiled into both shading pipelines (RADV cold-compile memory fix).
- `bool rmTraversePrimary(vec3 ro, vec3 rd, out float nearestT, out uint nearestNode, out uint nearestRoot, out int nearestBrush, out vec3 nearestNormal)` — wrapper for `rmTraversePrimaryFrom(..., 0.0, ...)`; full primary traversal; the primary step budget is `clamp(pc.primarySteps, RM_PRIMARY_MIN_STEPS, RM_MAX_STEPS)`, reduced per root by `rmPrimaryStepBudget()`.
- `bool rmTraversePrimaryFrom(vec3 ro, vec3 rd, float tStart, out float nearestT, ...)` — shared primary/continuation traversal; initialises the visibility record when `tStart <= 0`, runs the mandatory primary visibility test, marks miss/termination, and records the accepted primary depth.
- `int rmPrimaryStepBudget(int budget, float t0)` — distance-adaptive primary budget for one root interval: `budget` at an entry distance `<= RM_PRIMARY_LOD_FULL_DIST`, ramping (ceil) to `max(budget / 2, RM_PRIMARY_LOD_MIN_STEPS)` at `>= RM_PRIMARY_LOD_FAR_DIST`; never above `budget`.
- `bool rmPrimaryRayEscapesUpward(vec3 ro, vec3 rd)` — conservative sky/horizon early-out: `rd.y > 0`, `rootCount <= RM_MAX_ROOTS`, and `ro.y` strictly above every visible root rejection box.
- `bool rmMarchIndirectRay(vec3 ro, vec3 rd, float maxDistance, int steps, float visibilityWeight, uint rayClass, float tStart, bool acceptStartHits, bool includeWaterRoots, out vec3 hitPos, out uint hitNode, out uint hitRoot, out vec3 hitNormal)` — compact trilinear layer-root trace with mandatory visibility test and `rmRootVisible()` gating (primary continuation passes `RV_CLASS_PRIMARY`, `includeWaterRoots=true`, `tStart` behind the transparent hit, `acceptStartHits=false` so it traverses the interior before accepting the next front crossing and can return a later solid or water root; GI passes `RV_CLASS_GI`, `includeWaterRoots=false`, `tStart=0`, `acceptStartHits=true`). Water roots use the same `|n.y| > 1e-3` side-face rejection as `rmHitAllowed()`, preserve `hitRoot` kind and return the analytic node normal; primary-space depth handling stays in `rvmTestRay()` via `rayClass == RV_CLASS_PRIMARY` and `tStart`.
- `vec3 solidIndirectDiffuse(vec3 p, vec3 n, vec3 albedo, float ao)` — diffuse bounce term; skips the loop for sub-epsilon `rmLayerRemainingT * rmShadeOpacity` weight or a resolved GI class.
- `bool rmShadowMarchRoot(uint root, vec3 ro, vec3 rd, vec3 invRd, float tMax, float lodCell, float biasDist, int stepBudget, out float occlT, inout float visibility)` — LOD-locked shadow march.
- `float solidShadowTrace(vec3 p, vec3 n, vec3 l, uint rayClass, float visibilityWeight, out int shadowHint)` — terrain sun visibility, bounded by `ubo.shadowMaxDistance`/far plane; mandatory visibility test before marching (returns unshadowed 0.0 on rejection).
- `float solidShadowTraceRange(vec3 p, vec3 n, vec3 l, float maxT, uint rayClass, float visibilityWeight, out int shadowHint)` — finite-length variant used by point lights, with mandatory visibility test and zero steps on rejection.
- Globals `rmLayerRemainingT` (remaining primary transmittance of the solid layer being shaded) and `rmShadeOpacity` (sampled material opacity published by `shadeSolidSurface`) size shadow/GI visibility weights.
- `float rmSdfAO(uint rootNode, uint hitNode, vec3 p, vec3 n, int material, float radius)` — SDF ambient occlusion of the displaced surface.
- `RmHitShading rmResolveHitShading(uint rootNode, uint node, int material, vec3 hitPos, vec3 rd, vec3 acceptedNormal)` — reconstruct base point/material blend/normal for a hit.
- `void rmWriteFragGlobals(vec3 hitPos, RmHitShading h)` — fill the shared fragment globals consumed by `shadeSolidSurface()`.
- `RmWaterSurface rmWaterSurface(WaterParamsNamed wp, vec3 p, vec3 N, float detail, vec2 dPosdx, vec2 dPosdy)` — wind-wave normal/height for an SDF water hit.
- `void rmInsertRootInterval(inout RmRootInterval iv[RM_MAX_ROOTS], inout int count, uint root, float t0, float t1)` — stable front-to-back insertion.
- `bool rmRootBoxIsCube()` / `void rmRootTestBox(uint root, out vec3 mn, out vec3 mx)` — root rejection box.

Internal march helpers: `rmCellCenter`, `rmResolveMaterialAt`, `rmResolvedBrush`, `rmRingMaterial`, `rmNodeNormal`, `rmCachedBrush`, `rmDisplacementN`, `rmDisplacement` (two overloads), `rmDisplacementWavelengthForNode`, `rmRejectStep`, `rmCsgNormal`, `rmTessLevel`, `rmDescendFrom`, `rmNodeContains`, `rmNodeContainsInterior`, `rmFindNodeAtImpl`, `rmFindNodeFromStack`, `rmBlendCellValid`, `rmOwnerLess`, `rmEdgeAxes`, `rmQuadrantSigns`, `rmBary`, `rmDefaultBlend`, `rmLayerDebugColor`, `rmLodHeat`, `rmHash01`, `rmCellLocal`, `rmCellEdge`, `rmCellDepth`, `rmRefineCrossing`, `rmHitAllowed`, `rmIndirectDistance`, `rmIndirectAlbedo`.

### Shading body (`RaymarchShadeBody.glsl`)

- `vec4 rmShadeSolidHit(uint root, uint node, int brush, vec3 pos, vec3 rd, vec3 acceptedNormal)` — reconstruct a solid hit, run `shadeSolidSurface()` and return `(rgb, sampled opacity)` in the solid-only variant; the water-only compact variant reconstructs the hierarchical material mix, snow, direct lights/shadows, specular, procedural-sky environment reflection (`proceduralSkyGradient`, no cloud add) and debug invalid-normal red guard without calling `shadeSolidSurface()` or compiling full debug-view dispatch.
- `vec3 rmWaterLobeBackground(bool isReflection, vec3 dir, vec3 toSun, WaterParamsNamed wp)` — shared water background radiance: deep-water/procedural-sky mix for the refraction side and procedural sky + optional `cloudApproxForReflection()` for the reflection side; available in both the solid-only and water-only shading pipelines for miss paths and the compact continuation water response.
- `vec3 shadeRaymarchWaterSDF(WaterParamsNamed wp, vec3 hitPos, vec3 shadePos, vec3 N, vec3 Nw, vec3 V, float nearestT, float remainingTransmittance)` — SDF water refraction/reflection composition; both lobes perform visibility-tested layered solid accumulation using `rmMarchSolidRoots`/`rmShadeSolidHit` and share one call site.
- `vec3 rmShadeCompactWaterHit(vec3 rd, vec3 acceptedNormal)` — compact opaque water response for a water root reached behind a transparent solid layer: Fresnel/strength mirror mix over `rmWaterLobeBackground()` deep-water/sky/cloud backgrounds gated by `wp.enableReflection`/`ubo.reflectionsEnabled`, plus the sun specular highlight; uses the flat analytic SDF normal and does not trace refraction/reflection lobes, wind swell/ripples or a surface SDF shadow.
- `vec4 rmShadeLayeredSolid(vec3 ro, vec3 rd, float firstT, uint firstNode, uint firstRoot, int firstBrush, vec3 firstNormal, RmHitShading firstShading)` — primary solid opacity accumulation loop: front-to-back `C += T*alpha*C_sample`, `A += T*alpha`, continuation via the compact all-root `rmMarchIndirectRay(..., includeWaterRoots=true)` (visibility-tested, primary-space, `tStart`-continued), returns straight colour + coverage alpha. A next water hit is shaded by `rmShadeCompactWaterHit()` with alpha 1 and terminates the layer chain after accumulation; opaque solid behavior is unchanged.
- `void rmShadeResolvedHit(vec3 ro, vec3 rd, vec3 hitPos, float nearestT, uint nearestNode, uint nearestRoot, int nearestBrush, vec3 nearestNormal)` — full post-hit half of the march, including `outColor` and depth.
- Water distance caps (`RaymarchShadeBody.glsl`): `RM_WATER_REFLECTION_MAX_DIST 900.0`, `RM_WATER_SHADOW_FADE_START 1000.0`, `RM_WATER_SHADOW_MAX_DIST 1400.0` (metres, camera to water hit). The fade start must stay below the shadow cap. They are opt-in: `pc.flags` bit 2 (`VULKAN_WATER_DISTANCE_CAPS=1`); the default frame keeps the pre-T2 water image because the A/B showed the caps flatten the far water.
- Reflection march step LOD (`RaymarchShadeBody.glsl`, always active, independent of the caps): `float rmWaterReflectionBudget(float cameraToHit)` returns `RM_SECONDARY_STEPS` up to `RM_WATER_REFLECTION_LOD_FULL_DIST` (400 m), ramps (ceil) down to `RM_WATER_REFLECTION_LOD_MIN_STEPS` (256) at `RM_WATER_REFLECTION_LOD_FAR_DIST` (2000 m). The lobe loop passes it to `rmMarchSolidRoots` for the reflection lobe only; the refraction lobe keeps `RM_SECONDARY_STEPS` and the surface shadow keeps `solidShadowTrace()`'s own budget.

## Types

| Type | Fields | Layout / contract |
|------|--------|-------------------|
| `RaymarchRoot` | `uint node`, `int layerId`, `uint kind`, `uint pad`, `vec4 surfaceMin`, `vec4 surfaceMax` | std430, 48 B; `kind` 0 solid, 1 water. CPU twin `OctreeRaymarchRoot` (`utils/OctreeRaymarchTable.hpp`). |
| `RaymarchNode` | `vec4 sdf0`, `vec4 sdf1`, `vec4 cubeMinSize` (xyz min, w edge), `ivec4 meta` (x lod/material, y childBase, z brush, w flags), `vec4 hsv0` (hsv.xyz, textureType), `vec4 hsv1` (data.xy, 1/Lipschitz, w child mask) | std430, 96 B. CPU twin `OctreeRaymarchNode`. |
| `RmDisplacement` | `bool enabled`, `bool legacy`, `bool procedural`, `int material`, `int textureIndex`, `float amplitude`, `frequency`, `offset`, `strength`, `bounds`, `maxAbs`, `int pattern`, `bool voronoiCells`, `int operation`, `float patternDisplacement`, `patternRepeat`, `patternTime`, `vec3 patternVelocity`, `float patternIntensity`, `patternRadius`, `patternHeight`, `patternTopRadius`, `patternVariation`, `vec3 patternAxis`, `int patternAxisMode`, `bool patternCaps`, `int patternTarget`, `float patternBlend`, `patternBlendEasing`, `patternBlendRamp`, `patternBlendRampOffset`, `patternBlendRampLength`, `patternTargetRadius`, `patternTargetHeight`, `patternTargetTopRadius` | Resolved material displacement config; local value. |
| `RmShape` | `int type`, `float radius`, `height`, `topRadius`, `size`, `bool openShell` | Pattern shape description. |
| `RmPatternFrame` | `vec3 axis`, `bitangent`, `normal`, `cell`, `local`; `float repeat`, `age`, `intensity` | Per-cell pattern frame. |
| `RmSurfaceBlend` | `ivec3 indices`, `ivec3 types`; `vec3 weights`, `vec2 uv`, `vec2 uvScales[3]`, `vec3 hsv`, `vec3 normal` | Reconstructed three-brush hit blend. `uv` is the legacy averaged scale; `uvScales[3]` keeps each corner's own scale so projection happens before the barycentric colour blend. |
| `RmHitShading` | `vec3 basePos`, `vec3 baseNormal`, `vec3 normal`, `RmSurfaceBlend blend`, `uint blendCell`, `float ao`, `dispBound`, `shadowBias`, `float snowCoverage` | Resolved hit shading payload. `snowCoverage = -1` defers the slope/coverage evaluation to `shadeSolidSurface()`, which uses the smooth screen-space geometric normal; the per-cell hit normal would jump at octree seams. |
| `RmRootInterval` | `uint root`, `float t0`, `float t1` | Root sort entry. |
| `RmWaterSurface` | `vec3 normal`, `float height` | SDF water interface sample. |

Constants: `RM_FLAG_LEAF 1u`, `RM_FLAG_PAYLOAD 2u`; `RM_TYPE_EMPTY 0`, `RM_TYPE_SURFACE 1`, `RM_TYPE_SOLID 2`; `RM_SECONDARY_DISPLACE 0`, `UNION 1`, `INTERSECTION 2`, `SUBTRACT 3`; `RM_PATTERN_TEXTURE 0` through `RM_PATTERN_RIDGED_NOISE 14` (15 patterns); `RM_INF` (positive-infinity sentinel); `RM_INVALID_NODE 0xFFFFFFFFu`; `RM_MATERIAL_DISCARD -1`.

Budget constants: `RM_MAX_STEPS 1024` (default `pc.primarySteps`), `RM_PRIMARY_MIN_STEPS 64`, `RM_PRIMARY_LOD_FULL_DIST 300.0`, `RM_PRIMARY_LOD_FAR_DIST 3000.0`, `RM_PRIMARY_LOD_MIN_STEPS 512`, `RM_DISPLACEMENT_STEPS 512`, `RM_SECONDARY_STEPS 512`, `RM_SHADOW_STEPS 256`, `RM_MAX_STACK 24` (all raymarch LOD knobs are UBO values at runtime: `ubo.raymarchLodPixels` is the screen-space cell target used by `rmLodCellSize`, `ubo.raymarchLodFullDist`/`raymarchLodFarDist` drive `rmPrimaryStepBudget`; the `RM_LOD_CELL_PIXELS`/`RM_PRIMARY_LOD_*` constants are the defaults when the UBO values are unset; `RM_WATER_LOD_SCALE` (0.25) multiplies the LOD cell target for water roots, because their prisms are only a few metres thick and a solid-rate cell samples over them and breaks rivers into dots), `RM_MAX_ROOTS 32`; water reflection LOD `RM_WATER_REFLECTION_LOD_FULL_DIST 400.0`, `RM_WATER_REFLECTION_LOD_FAR_DIST 2000.0`, `RM_WATER_REFLECTION_LOD_MIN_STEPS 256`. The full/near distance must stay below the corresponding far distance in both ramps.

## Contracts

- The node table stores surface cells only, flattened breadth-first per layer; absent non-surface children are encoded in the parent (`meta.w` bits 16..31) and are skipped. Pruned surface children fall back to the parent trilinear field.
- `meta.w` packing is shared with `utils/OctreeRaymarchTable.hpp`: bit 0 leaf, bit 1 derived payload (material + Lipschitz), bits 8..15 pruned mask, bits 16..31 two-bit child SpaceType. Do not reuse bits.
- `meta.z`/`meta.x` brush indices may carry the procedural MSB (`BrushIndex.glsl`): sentinel checks use `brushBaseIndex()`, `rmResolveMaterialAtCorners()` re-applies the MSB, and `OctreeDerive.comp` caches that resolved value in `meta.x`. March/shading paths accept negative procedural brushes through `brushIsValid()` and sample through `brushLayer()` while masking material records with `brushBaseIndex()`.
- `SdfCell.glsl` is the runtime's only Cartesian cell solver; sensitive expressions are marked `precise` and spelled out to stay bit-identical to the CPU walker.
- The displaced surface is `F(p) = d_original(p) - h(p)`, the zero level set. Camera and shadow rays include the same `DisplacementField.glsl`, so they cannot drift; both also use `rmCanSkipDisplacedChild()` to keep skipping non-surface children that the global displacement bound cannot reach. Procedural brushes evaluate their live 3D SDF solid/gap composition as true union/carve CSG with the base terrain inside a shell of depth R (scene profile table at set 0 binding 45), changing silhouettes/overhangs and normals; shading uses the same 3D components at the CSG hit point, and the baked texture-array layer is only fallback/preview when the 3D path or global displacement is disabled. Surface mapping remains active for loaded height maps and snow; the 3D procedural coordinate is a world-anchored tile coordinate independent of UV charts. Dynamic snow adds `- snowHeight(p, baseNormal)` on top of that field. Shadow rays set `rmShadowFieldPass`, which skips the snow offset and traces the base terrain; near the origin a negative sample skips the owning cell (`max(biasDist*2, nodeSize)`) and the shadow bias floor is `lodCell*0.05` to remove cell-shaped self-shadow blocks at coarse inherited LODs.
- Every shadow ray inherits the hit's `rmInheritedLodSize`; the primary and shadow LOD must match for every shaded pixel (`DEBUG_MODE_PRIMARY_LOD`/`SHADOW_LOD`).
- `DEBUG_MODE_HIT_LOD` (77) colours the accepted hit by its stored-cell level (`log2(rootSize / hitSize)`, one hue per level, darkening with depth, hatched for the non-leaf fallback), so the distance LOD gate and `RM_WATER_LOD_SCALE` read as flat bands. `DEBUG_MODE_FOREST` (76) is the solid-path forest coverage view: green where the shaded material is one of the Forest Floor Material Group packs (67/68/69) that the OSM woodland brushes paint.
- Water secondary lobes are distance bounded when `pc.flags` bit 2 is set (T2, `VULKAN_WATER_DISTANCE_CAPS=1`): inside `RM_WATER_REFLECTION_MAX_DIST` the reflection march runs unchanged; past it the lobe takes its miss-path procedural-sky fallback (the R4 skip path, never black/NaN). The surface SDF shadow traces only inside `RM_WATER_SHADOW_MAX_DIST` and fades its occlusion out over `[RM_WATER_SHADOW_FADE_START, RM_WATER_SHADOW_MAX_DIST]`; past the cap it keeps 0.0, this convention's unshadowed value (`solidShadowTrace` returns 1.0 when blocked). The refracted bed keeps its own unbounded shading.
- `RaymarchShadeBody.glsl` additionally applies the reflection step LOD on the default path: the mirror march's iteration budget is `rmWaterReflectionBudget(nearestT)` (full to 400 m, half from 2000 m), so the default frame scales the reflection cost with the visible water without removing the lobe. Refraction and the surface shadow have separate budgets; `RM_WATER_REFLECTION_LOD_FULL_DIST` must stay below `RM_WATER_REFLECTION_LOD_FAR_DIST`.
- `RaymarchPrelude.glsl` defines the fragment globals `fragUV`, `fragNormal`, `fragPosWorld`, `fragTexIndices`, `fragTextureTypes`, `fragPosWorldNotDisplaced`, `fragTexWeights`, `fragHSV`, `fragSharpNormal`, `fragTessLevel`, `fragSdfAO`, `fragDisplacementBound`, `fragShadowBias`, `fragSnowCoverage`; `RaymarchShadeBody.glsl` declares `outColor` and must be included after them.
- `rmRootVisible()` must gate every root loop (camera, continuation, shadow, water bed); hidden roots contribute no hit and no occlusion.
- Primary continuation is a bounded trilinear all-root trace (`rmMarchIndirectRay` with `includeWaterRoots=true`): it returns the nearest accepted solid or water root hit with `hitRoot`, hit node, normal and `tStart` continuation semantics, keeps the mandatory `rvmTestRay()` primary-space test, and never clones `rmMarchRoot()`/displacement. A water layer behind a transparent solid is accumulated as `rmShadeCompactWaterHit()` (alpha 1) using the shared `rmWaterLobeBackground()` response; full `shadeRaymarchWaterSDF()` remains the primary water path. The compact secondary solid shading in the water-only pipeline adds the procedural-sky environment-reflection term and invalid-normal debug red return, but cannot cheaply duplicate the full solid debug dispatcher or cloud-reflection add without growing cold compile memory; those remain deliberate bounded gaps.
- `pc.primarySteps` is the only primary-march budget. `RM_MAX_STEPS` (1024) is its default and `RM_PRIMARY_MIN_STEPS` (64) its floor; the renderer clamps `VULKAN_PRIMARY_STEPS` into that range, so no shader edit is needed for the 1024/512/256/128 A/B. The floor is the A/B lower bound, not a fidelity guarantee (the prelude notes that a 320-step budget already left holes on grazing leaf-lattice rays); do not apply the knob to `RM_SHADOW_STEPS` / `RM_SECONDARY_STEPS`.
- Primary distance LOD (T1): `rmTraversePrimary` reduces the budget only for roots entered beyond `RM_PRIMARY_LOD_FULL_DIST` (300 m), reaching `RM_PRIMARY_LOD_MIN_STEPS` (512) at `RM_PRIMARY_LOD_FAR_DIST` (3000 m); the near tier is exactly `pc.primarySteps`, and an A/B at or below 512 is unchanged. The reduction is an iteration ceiling only: `rmMarchRoot` still writes the full hit record for any accepted distance. The sky/horizon early-out (`rmPrimaryRayEscapesUpward`) and the empty-interval early-out return the cleared record, i.e. they behave exactly like a march that found nothing.
- `RM_MAX_ROOTS` is 32 (T7; the renderer's `SHADER_MAX_ROOTS` must match). It sizes `RmRootInterval iv[RM_MAX_ROOTS]` in the primary, shadow and water-bed root lists and is exactly the width of `hiddenRootMask`; roots past it use the unsorted fallback loop and disable the sky/horizon early-out (which needs to scan every root).
- `rmDebugIterations` is per-invocation telemetry. The split trace is the only path that persists it (record `meta.w`); the shading pass restores it for `DEBUG_MODE_PRIMARY_MARCH_ITERATIONS`, while the telemetry-only entry point reads its own global directly (that is what `needsMarchTelemetry()` guards).
- Related API: [`../brush/API.md`](../brush/API.md), [`../solid/API.md`](../solid/API.md), [`../weather/API.md`](../weather/API.md), [`../physics/API.md`](../physics/API.md), [`../../types/API.md`](../../types/API.md), [`../../../docs/raymarch-octree.tex`](../../../docs/raymarch-octree.tex), [`../../../docs/raymarch-displacement.md`](../../../docs/raymarch-displacement.md).
