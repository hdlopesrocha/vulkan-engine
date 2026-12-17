# `shaders/includes/solid/` API

Terrain-pipeline stage bodies and shading helpers shared by the tessellated solid path and the octree raymarch shading body, including the two-level hierarchical material mixing core.

## Entry points / bindings

- `SolidTesc.glsl` defines the tessellation control stage `void main()` and its `layout(vertices = 3) out`. It is included by [`../../renderer/solid/SolidRenderer.tesc`](../../renderer/solid/SolidRenderer.tesc).
- `SolidTese.glsl` defines the tessellation evaluation stage `void main()` and its `layout(triangles, equal_spacing, cw) in`. It is included by [`../../renderer/solid/SolidRenderer.tese`](../../renderer/solid/SolidRenderer.tese).
- `SolidSurface.glsl` defines `void shadeSolidSurface(vec3 geomNormalOverride)`, which writes the global `outColor`; it is not an entry point by itself.
- `MaterialMixCore.glsl` declares the mixing tables and is a pure helper library; it also declares the noise binding transitively through `MixNoise.glsl`. `MaterialMixSample.glsl` adds `evaluateCornerMix()`.

Bindings declared by the mixing core:

| File | Binding | Declaration |
|------|---------|-------------|
| `MaterialMixCore.glsl` (via `../noise/MixNoise.glsl`) | set 0 binding 14 | `layout(set = 0, binding = 14) uniform sampler2DArray mixNoiseArray;` |
| `MaterialMixCore.glsl` | set 0 binding 15 | `layout(std430, set = 0, binding = 15) readonly buffer MaterialGroups { MaterialGroupGpu materialGroups[]; }` |
| `MaterialMixCore.glsl` | set 0 binding 16 | `layout(std430, set = 0, binding = 16) readonly buffer TerrainMixers { TerrainMixerGpu terrainMixers[]; }` |
| `MaterialMixCore.glsl` | set 0 binding 17 | `layout(std430, set = 0, binding = 17) readonly buffer MaterialMixRefs { MaterialMixRefGpu materialMixRefs[]; }` |
| `MaterialMixCore.glsl` | set 0 binding 18 | `layout(std430, set = 0, binding = 18) readonly buffer TextureMixers { TextureMixerGpu textureMixers[]; }` |

Required before inclusion:

| File | Requirements |
|------|--------------|
| `SolidTesc.glsl` | `ubo`, `Locations.glsl`, `materials[]` / `materialNamed()` |
| `SolidTese.glsl` | `ubo`, `Locations.glsl`, `Textures.glsl`, `Common.glsl`, `Displacement.glsl`; `SHADOW_PASS` selects the depth-only interface |
| `SolidSurface.glsl` | `ubo`, textures, the solid varyings (`fragUV`, `fragNormal`, `fragPosWorld`, `fragPosWorldNotDisplaced`, `fragTexIndices`, `fragTextureTypes`, `fragTexWeights`, `fragHSV`), `solidShadowTrace()`, triplanar helpers, `brush` (set 1 binding 0), `outColor`, `fragSdfAO`, optional `fragSnowCoverage`; it includes `MaterialMixSample.glsl` itself |
| `MaterialMixCore.glsl` | nothing beyond set 0 (it pulls `../noise/MixNoise.glsl`); `materialNamed()` is not required |
| `MaterialMixSample.glsl` | `MaterialMixCore.glsl`, `Textures.glsl` (`albedoArray`, `normalArray`, `heightArray`), `SceneBindings.glsl` (procedural profile table binding 45; omitted under `OCTREE_NO_PROCEDURAL_SDF`), `materials[]` / `materialNamed()`, triplanar helpers (`computeTriplanarAlbedoUVs`, `computeTriplanarNormalBlended`, `computeTriplanarRoughnessDominant`, `computeTriplanarAODominant`), `brushLayer()`, `dominantMappingUV()`, `applyNormalConvention()` |
| `Displacement.glsl` | `materials[]`, `TextureMapping.glsl`, `ubo`, `SceneBindings.glsl` (procedural profile table binding 45; procedural include and branches compiled out under `OCTREE_NO_PROCEDURAL_SDF` or `OCTREE_PROCEDURAL_GEOMETRY_ONLY`) |
| `Triplanar.glsl` | `materials[]`, `Textures.glsl`, `ubo` |
| `TangentBasis.glsl` | none |

## Functions

### Tessellation stages

- `float computeEdgeTess(vec3 a, vec3 b, int brushA, int brushB)` — per-edge tessellation level from distance and the deterministic lower valid brush index (`brushIsValid()` accepts negative procedural brushes); uses `brushBaseIndex()` for the material record; symmetric for adjacent patches.
- `void main()` — `SolidTesc.glsl`: passes varyings through, compresses the three brush indices (MSB preserved) to up to three unique slots, writes per-edge/inside tess levels.
- `void main()` — `SolidTese.glsl`: barycentric interpolation, material displacement, world position/normal/UV and the fragment varyings (or `VARY_POSWORLD` only under `SHADOW_PASS`); preserves full brush indices in `fragTexIndices` and uses `brushBaseIndex()` for material settings.

### Surface shading

- `void shadeSolidSurface(vec3 geomNormalOverride)` — full terrain shading into `outColor`: per-corner hierarchical material evaluation (albedo + albedo alpha/opacity), per-material mapping via the lazy per-mode hit cache (each contribution resolves its own mode; debug helpers use the dominant corner's material mode; Snow_001's own mode drives dynamic snow), dynamic snow (Snow_001 albedo/normal/roughness/AO through its mapped or triplanar path, snow opacity blends alpha toward 1, `snowWetness()` melt-crust darkening/gloss/reflection boost), direct light (including the derived `ubo.moonLight` with physical Moon direction, linear radiance, cloud-shadow transmittance and per-light softness SDF shadows; debug view 126 shows its visibility), SDF/cloud shadows, rough-lobe environment reflection (mirror sky blended toward average sky radiance with a roughness-retained Fresnel floor) and cavity-AO-attenuated direct specular, debug views. A zero `geomNormalOverride` derives the geometric normal by screen-space derivatives (raymarch parity). Snow coverage uses the analytic shading normal (stable across cells) and a derivative-anti-aliased opacity ramp. Snow texture mapping uses a fixed world-space scale, not the per-cell `fragUV`. Writes `outColor.a` as the final material opacity (1 for opaque terrain and debug views). Publishes `rmShadeOpacity` for the octree visibility-weight tests and calls `solidShadowTraceRange(..., RV_CLASS_SHADOW, shadowWeight, ...)` when compiled on the octree path.
- `vec3 applyDisplacement(vec3 localPos, vec3 localNormal, vec3 worldPos, vec3 worldNormal, vec2 uv, ivec3 texIndices, ivec3 texTypes, vec3 weights)` — displacement for the three patch corners: loaded contributions resolve each corner material's own surface mapping mode via the prepared hit cache (`displacementCornerHeight()`), falling back to raw Triplanar/projection UVs; procedural contributions use the bounded scalar `proc3DisplacementMeters()` fallback (terrain rendering itself uses the true 3D SDF CSG path in the octree raymarcher), blended with the same barycentric weights. Under `OCTREE_NO_PROCEDURAL_SDF` or `OCTREE_PROCEDURAL_GEOMETRY_ONLY` the procedural branch is compiled out and the texture-array height blend runs.
- `float displacementCornerHeight(int texIndex, int texType, vec3 worldPos, vec3 worldNormal, vec2 uvScale)` — height sample for one corner using its material's valid mapped UV when selected, else raw triplanar or per-vertex projection.
- `float displacementAngularHeight(int texIndex, int texType, vec3 worldPos, float h)` — applies the legacy Angular pole-cap fade (`textureMappingAngularDerivatives` weight, zero at the spherical poles) to a sampled height so raster TES and raymarched angular displacement agree.
- `float materialDisplacementLod(int texIndex, int texType, vec2 uv, vec3 worldPos, vec3 worldNormal)` — explicit-LOD displacement (metres) used outside the raster stage; resolves the material's own mode via `surfaceMappingEvaluatePoint` and falls back to triplanar/projection on an invalid patch; procedural brushes return `proc3DisplacementMeters()` in the full variants only.

### Hierarchical mixing (`MaterialMixCore.glsl`)

- `MaterialMixResult emptyMaterialMix()` — zeroed result with `group = -1` and `scale = 1`.
- `void mixAccumulate(inout MaterialMixResult r, int material, int group, float weight, float scale)` — keeps the four strongest contributions; `weight <= 1e-5` is ignored; ties keep the earlier entry (deterministic across vendors).
- `void mixNormalize(inout MaterialMixResult r)` — renormalizes to sum 1; produces one fallback contribution when the result is empty or weightless.
- `float mixHeightGate(vec4 height, float worldY)` — `smoothstep(heightMin, heightMax)` faded by `heightInfluence`; influence `0` disables the gate and returns 1.
- `void mixPartition(float a, float b, int count, out float w[4])` — smooth 2/3/4-way partition whose weights sum to 1 by construction.
- `void mixEvaluateGroup(uint groupId, uint pin, vec3 worldPos, vec3 geomN, float worldY, float terrainWeight, bool procedural, inout MaterialMixResult r)` — level 1: shaped noise → partition → per-variation `weight * 2^(2*bias)` → the pinned variation is raised to at least 0.5 and the others scaled by `variationInfluence`, then height-gated and accumulated with the group's `textureScale`; each variation material gets `brushMakeProcedural(base)` when `procedural` is set.
- `MaterialMixResult mixEvaluateBrush(int brush, vec3 worldPos, vec3 geomN, float worldY)` — full resolution of one brush: direct (one contribution), group (level 1), terrain mix (level 2 → level 1 per participating group) or texture mix (explicit authored weights from binding 18). Masks `brushBaseIndex()` for table lookups and propagates `brushIsProcedural()` through direct/group/terrain mixes; explicit Texture Mixer entries may carry per-entry MSB (a procedural brush also propagates the MSB to entries without one). Returns normalized, at most four contributions.
- `int mixPrimaryGroup(int brush)` — primary Material Group id of a brush (`-1` for direct materials; first entry's group for a texture mix); used by the grass tint without re-running the mix; masks the base index.
- `uvec2 mixDebugIds(int brush)` — `{mode, index}` of a brush: mode `0` direct, `1` group (index = group id), `2` terrain mix (index = terrain mixer id), `3` explicit texture mix; masks the base index.
- `vec4 mixTerrainGroupWeights(int brush, vec3 worldPos, vec3 geomN, float worldY)` — level-2 partition weights (debug view 67); `vec4(0)` for non-terrain-mix brushes; masks the base index.
- `vec4 mixGroupVariationWeights(int brush, vec3 worldPos, vec3 geomN, float worldY)` — level-1 variation weights of the primary group (debug view 66); `vec4(0)` for direct brushes; masks the base index.
- `vec4 mixVegetationDensity(int brush, vec3 worldPos, vec3 geomN, float worldY)` — `{grass, bush, ground, tree}` density weighted by the resolved contributions (for texture mixes the mixer entry's own vegetation vector is used); the retained GPU placement path uses component `x`; masks the base index.

### Per-corner sampling (`MaterialMixSample.glsl`)

- `uint surfaceMappingModeMaskForBrush(int brush)` — union of surface-mapping mode bits reachable by a brush's direct/group/terrain-mix/texture-mix contributions (resolved from the mix tables without evaluating noise), used by the shading paths to prepare the per-hit mapping cache.
- **Procedural contributions (`proc3BrushEnabled(m)`) evaluate the live 3D SDF material** via `proc3EvaluateBrushSample(m, pos, uvScale, c.scale)` (ordinary brushes: graph sample from `proceduralLab.definitionGraphs[base]` via `procGraphSampleToProc3(...)` with `procEvaluateMaterial3D` fallback; the reserved lab brush: the `ProceduralTextureLab.glsl` composition evaluator blending per-entry graph (or legacy) samples including albedo/roughness/metallic/AO/water/wet): albedo/roughness/metallic/AO/water and opacity 1 come from the four-component volumetric field plus water film/puddle response, and the contribution keeps the marched SDF hit normal (`surfaceN`) because the 3D field already displaced the geometry. In puddles (`Proc3Sample.water`) the shading normal is partially flattened toward the geometric normal, reflection strength is boosted (`max(material, water*0.92 + wet*0.28)`), and the existing Fresnel sky reflection/direct specular path renders the wet mirror surface. Loaded contributions resolve their own per-material surface mapping mode (`surfaceMappingModeForMaterial(m)`) and use that mode's cached hit coordinate (`uv * uvScale * c.scale`) when valid, otherwise fall back to the raw Triplanar/projection UVs; normal maps are sampled for `weight >= max(dominantWeight * 0.35, 0.02)`, and dominant roughness/AO use the contribution's own mode. Bump-driven mixers resolve the per-contribution mapped UV for their height gate and use `proc3NormalizedHeight()`/`heightArray`. With `OCTREE_NO_PROCEDURAL_SDF` (flat octree shading variant) the entire procedural include/branch is compiled out and every contribution samples the baked texture arrays (selected only for loaded-only frames).
- `vec3 mixGroupDebugColor(int group)` — stable golden-ratio hue per group id (grey for `-1`), used by debug views 65 and 69.

### Triplanar sampling (`Triplanar.glsl`)

- `void computeTriplanarUVs(in vec3 fragPosWorld, in vec3 geomN, in vec2 scale, out vec2 uvX, out vec2 uvY, out vec2 uvZ)` — projection UVs for the three axes.
- `vec4 computeTriplanarAlbedoAlphaUVs(in vec3 triW, in int brushIndex, in vec2 uvX, in vec2 uvY, in vec2 uvZ)` — blended albedo `.rgb` and albedo alpha `.a` from one fetch per projection.
- `vec3 computeTriplanarAlbedoUVs(in vec3 triW, in int brushIndex, in vec2 uvX, in vec2 uvY, in vec2 uvZ)` — blended albedo (`.rgb` of the alpha-aware helper).
- `vec3 sampleNormalTexel(vec2 uv, int brushIndex)` — one normal-map fetch.
- `vec3 transformProjectionNormal(vec3 nSample, vec3 surfaceN)` — projection normal → world.
- `vec3 computeProjectionNormal(vec2 uv, int brushIndex, vec3 surfaceN)` — fetch + transform for one projection.
- `vec3 computeTriplanarNormalBlended(in vec3 triW, in int brushIndex, in vec3 surfaceN, in vec2 uvX, in vec2 uvY, in vec2 uvZ)` — whiteout-blended triplanar normal.
- `float computeTriplanarRoughnessDominant(in vec3 triW, in int brushIndex, in vec2 uvX, in vec2 uvY, in vec2 uvZ)` — roughness of the dominant axis.
- `float computeTriplanarAODominant(in vec3 triW, in int brushIndex, in vec2 uvX, in vec2 uvY, in vec2 uvZ)` — AO of the dominant axis.
- `vec4 computeSurfaceMappedAlbedoAlpha(in int brushIndex, in vec2 uv)` / `vec3 computeSurfaceMappedAlbedo(...)` / `vec3 computeSurfaceMappedNormal(int brushIndex, vec2 uv, vec3 surfaceN)` / `float computeSurfaceMappedRoughness(...)` / `float computeSurfaceMappedAO(...)` / `float sampleSurfaceMappedHeight(int brushIndex, vec2 uv, float lod, bool explicitLod)` — single-mapping fetches at a world-metre mapped UV; `computeSurfaceMappedNormal` reads the per-hit cached result for that material (`surfaceMappingGetForMaterial()`) for its tangent frame, and `sampleSurfaceMappedHeight` applies `mappingHeightUV()`.

### Normal conventions (`TangentBasis.glsl`)

- `vec3 applyNormalConvention(in vec3 n, in vec4 normalParams)` — applies `flipNormalY` (`normalParams.x`) and `swapNormalXZ` (`normalParams.y`).

## Types

Mixing records (std430, sizes asserted by the C++ mirrors in `vulkan/ssbo/`):

| Type | Fields | Notes |
|------|--------|-------|
| `MaterialVariationGpu` | `uint materialIndex`, `float weight`, `float bias`, `uint flags` | 16 B; varies the assigned material's family |
| `GroupMixerGpu` | `vec4 noise`, `vec4 blend`, `vec4 height`, `uvec4 flags` (x enabled, y noiseType, z blendMode), `vec4 voronoi` (cellScale/jitter/border/metric), `vec4 region` (center/width/bumpInfluence) | 96 B; shared by both levels |
| `MaterialGroupGpu` | `GroupMixerGpu mixer`, `MaterialVariationGpu variations[4]`, `uvec4 counts` (x = variation count), `vec4 params` (x = variationInfluence, y = textureScale), `vec4 vegetation` (grass/bush/ground/tree), `vec4 vegetationTint` (rgb tint, w canopy) | 224 B |
| `TerrainGroupEntryGpu` | `uint group`, `uint primaryMaterial`, `float weight`, `uint flags` | 16 B |
| `TerrainMixerGpu` | `GroupMixerGpu mixer`, `TerrainGroupEntryGpu groups[4]`, `uvec4 counts` (x = group count) | 176 B |
| `MaterialMixRefGpu` | `uint mode` (0 direct, 1 group, 2 terrain mix, 3 explicit texture mix), `uint index`, `uint primary`, `uint flags` | 16 B; one per base brush index |
| `TextureMixerEntryGpu` | `uint material`, `float weight`, `uint group`, `uint flags`, `vec4 vegetation`, `vec4 tintCanopy` | 48 B; `material` may carry the procedural MSB per entry |
| `TextureMixerGpu` | `TextureMixerEntryGpu entries[4]`, `uvec4 counts` (x = contribution count) | 208 B; binding 18 |
| `MixContribution` | `int material`, `int group` (`-1` = direct), `float weight`, `float scale` | contribution of the resolved result; `material` may carry the procedural MSB |
| `MaterialMixResult` | `MixContribution contributions[4]`, `int count` | at most `MATERIAL_MIX_MAX_CONTRIBUTIONS` = 4 |
| `CornerMix` | albedo/opacity/normal/roughness/AO, mapping and material parameter vectors, `water`/`wet` procedural response, `foliageWeight`, dominant material/group, group id/weight arrays and the vegetation/canopy fields | per-corner output of `evaluateCornerMix()` (now includes `float metallic`); `opacity` is the albedo-alpha blend; `water`/`wet` are the weighted procedural puddle/film masks used by the `SurfaceWetness` debug view |

The stage interfaces use the location constants from [`../Locations.glsl`](../Locations.glsl); materials/water parameters use [`../../ssbo/API.md`](../../ssbo/API.md) and [`../../types/API.md`](../../types/API.md). The CPU-side authoring types are `materials/MaterialGroup.hpp`, `MaterialVariation.hpp`, `GroupMixerSettings.hpp`, `TerrainGroupMixer.hpp`, `TerrainGroupEntry.hpp` and `MaterialMixReference.hpp`.

## Contracts

- `SolidTesc.glsl` must see `SceneBindings.glsl` and `Locations.glsl`; it declares the `vertices = 3` layout itself. `SolidTese.glsl` must see `Textures.glsl`, `Common.glsl` and `Displacement.glsl`; it declares the `triangles` layout itself.
- Per-corner UV scales (`fragUVScale0/1/2`) are projected with their own scale before the barycentric colour blend; the legacy `fragUV` is the averaged scale and is kept only for debug/displacement consumers. Blending scales before projection creates a cross-term that compresses/stretches the pattern and makes it swim at cell seams.
- `shadeSolidSurface()` also evaluates the Lab preview debug views (129–133) through `procLabDebugSample()` / `ProcLabDebug` and uses the blended metallic value to shift diffuse/specular energy; `shadeSolidSurface()` requires the caller's varyings, `ubo`, textures, `solidShadowTrace()` (and `solidShadowTraceRange()` on the octree path) and the triplanar helpers in scope. It loops every enabled directional/point light in `ubo.lightCounts` (per-light SDF shadows, finite-length for point lights), then adds the derived `ubo.moonLight` directional term using the same solid lighting loop and shadow path (softness from `moonLight.params.y`, active at night/twilight and optional via its enabled/castShadows flags), then writes `outColor` and can return early for debug views.
- Raster fallback and octree paths evaluate the same material profile: loaded TES materials apply `(height - 0.5) * tessHeightScale`; the octree raymarch path evaluates Union/Intersection procedural materials as true 3D SDF CSG volumes (protrusions/carved voids with their own silhouettes/normals) and SurfaceShift procedural materials as a bounded scalar displacement, while the TES helper keeps a bounded scalar fallback (`proc3DisplacementMeters()` via `procMaterial3DShiftWorld`) for non-ray-marched geometry. `materialDisplacementLod()` is the explicit-LOD twin. `evaluateCornerMix()` evaluates procedural contributions from the same profile table and component percentages at the undisplaced world position; loaded contributions preserve surface mapping; procedural water boosts reflection strength and smooths the normal/roughness/AO response.
- `Triplanar.glsl` UV math must match [`../Common.glsl`](../Common.glsl) (`sampleHeightTriplanarW`) so height and albedo align.
- Mixing is **two levels only** and never generates a combined texture. The octree keeps one `int` brush index per vertex; the MSB marks a procedural counterpart (`BrushIndex.glsl`), the base index selects the record through bindings 15–17 and the mix result propagates the MSB (or preserves per-entry MSB in binding 18 texture mixers). A brush with no record resolves as `mode == 0` and costs one contribution. Material records always use `brushBaseIndex()`; texture fetches use `brushLayer()`.
- `mixEvaluateBrush()` must be called with the **undisplaced** world position and the geometric normal; the mask is world-space and chunk-independent, so borders agree. CPU consumers (`materials/MaterialMixEvaluator` / `TextureMaterialMixer`) mirror the same math/slices and validate brush indices with the `types/BrushIndex.hpp` helpers, masking the MSB for tables and preserving it for procedural selection.
- `evaluateCornerMix()` is invoked once per distinct corner by `SolidSurface.glsl`: identical `(brush, mapping mode)` corners and zero-weight corners reuse an evaluated corner, so uniform patches cost one evaluation and real seams at most three. The per-hit mapping cache is prepared at the top of `shadeSolidSurface()` from `surfaceMappingModeMaskForBrush()` for all active corner materials (plus the snow material when dynamic snow is enabled), so every contribution and debug view reads its own material's prepared table result. Its `CornerMix.water`/`.wet` accumulate `Proc3Sample.water`/`.wet` by contribution weight and feed the `SurfaceWetness` diagnostic (R snow melt wetness, G procedural wet film, B standing puddle).
- Contributions are normalized and capped at four; albedo blends all of them, normals only those carrying at least `max(dominantWeight * 0.35, 0.02)`, and roughness/AO only the dominant one. Material parameters are weighted per corner and barycentric-blended by `shadeSolidSurface()`, never inherited from a single material. Procedural component percentages (`componentA`) are resolved per procedural contribution, and the hierarchical mix weights multiply them across biome/ground contributions.
- The four mixing bindings must always be written, even before `MaterialMixManager` is ready: `SceneRenderer` binds valid fallbacks at init (the texture arrays and materials buffer) and replaces them on the texture-refresh path.
- Related API: [`../API.md`](../API.md), [`../noise/API.md`](../noise/API.md), [`../octree/API.md`](../octree/API.md), [`../brush/API.md`](../brush/API.md), [`../../ssbo/API.md`](../../ssbo/API.md).
