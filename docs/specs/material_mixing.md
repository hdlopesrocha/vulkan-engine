# Hierarchical material mixing and material-driven vegetation

Two-level, noise-driven terrain material blending evaluated on the GPU, plus
the vegetation coupling that turns the same blend result into grass, bush,
ground-cover and tree density.

**Two levels only.** Level 1 blends the explicitly authored texture variations
of one Material Group with its own noise slice. Level 2 blends the resulting
group contributions with a second, independent noise slice. There is no third
level, no pre-combined layer and no per-pixel material search.

**No pre-combined textures.** The engine no longer generates a blended terrain
layer per seam. Both levels evaluate at shade time from the authored layers, so
editing a group or a mixer never requires a texture rebuild.

**Octree unchanged.** A vertex still stores exactly one `int` brush index. The
mix hierarchy is resolved through small tables indexed by that int.

**Noise uploaded once.** Both levels sample a precomputed, seamless R8
`sampler2DArray` created at bring-up. Nothing is regenerated per frame, per
chunk or per edit.

Related documentation: [`src/geometry/materials/`](../../materials/) owns the authoring data,
[`src/world/vegetation/`](../../vegetation/) the placement rules,
[`src/render/gpu/resources/MaterialMixManager.hpp`](../../vulkan/resources/MaterialMixManager.hpp)
the GPU upload, [`shaders/includes/solid/README.md`](../../shaders/includes/solid/README.md)
the shader core, [`src/world/scenes/README.md`](../../scenes/README.md) the built-in library.

---

## Goal

The terrain palette used to be a flat list of material layers plus 33
pre-generated "mixer" layers baked by `TextureMixer`. That approach had three
limits:

- every new seam needed a new combined texture (memory + authoring cost),
- the blend was frozen into texels, so a palette edit meant a rebake,
- vegetation had no idea which material family a surface belonged to, so grass
  ended at hard brush boundaries.

The hierarchical design replaces the baked layers with two reusable levels:

1. A **Material Group** is a family of related materials (Grass, Rock, Soil,
   Sand, Mud, Forest Floor, Moss, Gravel, Leaves, Snow, Paving, ...). It owns an
   authored variation list and one **Group Mixer** that interpolates among those
   variations around whatever material the Land Brush assigned.
2. A **Terrain Group Mixer** combines the outputs of two to four groups with a
   second, independent noise field. It never bypasses a group: every
   participating group runs its own level-1 mixer first.

The octree brush index remains the single source of truth for "what is here".
Everything else is table lookup plus noise.

---

## Architecture

```
 authoring (Vulkan-free)                     runtime upload                 shading
 ───────────────────────                     ──────────────                 ───────
 SceneMaterialGroups.cpp
   buildSceneMaterialMixLibrary()
     ├─ 15 MaterialGroup ────────────┐
     │    variations[4] + mixer      │
     ├─ 33 slot + 3 extra mixers ────┤
     │    groups[4] + mixer          ├──► MaterialMixLibrary   (CPU, revision)
     └─ MaterialMixDefinition        │          │
          (brush -> terrain mixer)   │          │ initialize() / uploadIfDirty()
                                     │          ▼
                              MaterialMixManager (Vulkan)
                                ├─ groupBuffer_          MaterialGroupGpu[]
                                ├─ terrainMixerBuffer_    TerrainMixerGpu[]
                                ├─ mixRefBuffer_          MaterialMixRefGpu[]
                                └─ noise_                 NoiseTextureLibrary
                                                             R8 256x256 x 8 slices

 set 0 (written for every pipeline, fallbacks before the manager is ready)
   14  sampler2DArray   mixNoiseArray          MixNoise.glsl
   15  SSBO             MaterialGroupGpu[]     MaterialMixCore.glsl
   16  SSBO             TerrainMixerGpu[]
   17  SSBO             MaterialMixRefGpu[]

 shading                                           placement
 ───────                                           ─────────
 SolidSurface.glsl                                 app::VegetationSampler::buildVegetationSamples()
   evaluateCornerMix() per patch corner              MaterialVegetationContext
     mixEvaluateBrush(brush, worldPos, geomN)          MaterialMixEvaluator  (same math)
       level 2 -> mixEvaluateGroup() per group         VegetationDistribution (rules)
         level 1 -> variations                        grass::placeInstances()
     <= 4 contributions, normalized                    terrain material -> instance .w
                                                       blade FS samples albedoArray + group tint

 VegetationRenderer.frag                                (retained, not live)
   mixPrimaryGroup(brush) -> vegetationTint             VegetationPlacement.comp
                                                          includes MaterialMixCore.glsl,
                                                          bindings 14-17, same density
```

---

## Data model

All records are `std430`-safe and sized so a shader loop is statically bounded.
The CPU and GPU mirrors are asserted by `static_assert` in `src/render/gpu/ssbo/*.hpp`
and by `tests/material_mix_test.cpp`.

### Material Group (`MaterialGroup`, `MaterialGroupGpu`, 224 B)

| CPU field (`src/geometry/materials/MaterialGroup.hpp`) | GPU field | Meaning |
|---|---|---|
| `name` | — | Authoring label only |
| `variations[<=4]` | `variations[4]` (16 B each) | Authored texture variations; `kMaxVariations = 4` |
| `mixer` | `mixer` (64 B) | Level-1 `GroupMixerSettings` |
| `variationInfluence` | `params.x` | How strongly non-assigned variations participate, `[0..1]` |
| `textureScale` | `params.y` | Multiplier applied to the group's base UVs |
| `id` | implicit index | Stable group id, assigned by the library |
| `vegetationDensity` | `vegetation` (xyzw = grass/bush/ground/tree) | Aggregate density signals |
| `vegetationTint` | `vegetationTint` (rgb tint, w canopy) | Tint + canopy coverage |
| — | `counts.x` | Uploaded variation count (clamped to `1..4`) |

A Material Group never selects a texture by itself. The Land Brush assigns one
member material (the **pin**); the group mixer only adds natural variation
around it, and `variationInfluence = 0` reproduces the legacy one-material look
exactly.

### Variations (`MaterialVariation`, `MaterialVariationGpu`, 16 B)

| Field | Use |
|---|---|
| `materialIndex` | Existing brush/material index: selects the texture layer and per-material shading parameters through the brush map |
| `weight` | Relative participation, `>= 0` |
| `bias` | Per-variation gain in `[-1..1]`, applied as `2^(2*bias)`; lets an artist favour a variation without reordering the list |
| `flags` | Reserved (slope gating); present in both records so the layout can grow without touching the octree |

Variations are authored, never sampled randomly. `MaterialMixLibrary::validate()`
reports variations past the four-entry upload budget instead of silently
truncating them.

### Terrain Group Mixer (`TerrainGroupMixer`, `TerrainMixerGpu`, 176 B)

| CPU field | GPU field | Meaning |
|---|---|---|
| `name` | — | Authoring label |
| `groups[<=4]` | `groups[4]` (16 B each) | Participating `TerrainGroupEntry` records |
| `mixer` | `mixer` (64 B) | Independent level-2 `GroupMixerSettings` |
| `id` | implicit index | Stable mixer id |
| — | `counts.x` | Uploaded group count (clamped to `1..4`) |

`TerrainGroupEntry` / `TerrainGroupEntryGpu` (16 B): `group` (group id),
`primaryMaterial` (the variation the Land Brush assigned, `0` = the group's
first variation), `weight` (relative group participation), `flags` (reserved
slope/biome gates).

Because a terrain mixer is shared data, dozens of brush indices and chunks can
reference the same record. A mix definition (`MaterialMixDefinition`) simply
points at a terrain mixer and keeps a `fallbackMaterial` for consumers that
cannot evaluate the hierarchy (the Blender exporter).

### Mix reference (`MaterialMixReference`, `MaterialMixRefGpu`, 16 B)

| Field | Meaning |
|---|---|
| `mode` | `0` direct (legacy single material), `1` group (level 1 only), `2` terrain mix (level 2 with level 1 inside), `3` explicit Texture Mixer weights |
| `index` | Group id or terrain mixer id |
| `primary` | Material index whose layer and shading parameters stay authoritative |
| `flags` | Reserved |

The table has exactly one record per addressable brush index, so it is
`brushCount * 16` bytes of state total — not per vertex, not per chunk.

### Built-in library

`src/world/scenes/SceneMaterialGroups.cpp` builds the shipped palette:

- **15 groups**: Grass, Rock, Soil, Sand, Mud, Forest Floor, Moss, Gravel,
  Wet Gravel, Wet Rock, Leaves, Snow, Paving, Canyon Rock, Ground Grass.
  Wet Gravel and Wet Rock are single-variation groups so dry highland gravel or
  rock can never blend them in away from the water line; the Mud group contains
  only mud/wet variations and is only painted at the shore.
- **33 terrain mixer slots** (`kSceneMixerCount`) at the exact brush indices the
  old pre-generated `TextureMixer` layers used, so LandBrush, scenes, saved
  octrees and exports keep working unchanged. Each slot keeps the legacy source
  pair as its two pinned groups and adds each family's own variation mixer.
- Every plain terrain material is registered with
  `setBrushGroup(m, group, m)`, i.e. its own assignment is the group's pinned
  primary variation.
- `GroupMixerSettings` at level 2 uses a wider scale (`0.008`) and softer width
  (`0.55`) than level 1, so the family transition reads as broad terrain shape
  while the variation breakup stays fine-grained.

---

## Octree impact

**Zero extra bytes per vertex, zero extra chunks, zero new octree fields.**

- `Vertex::brushIndex` is still a single `int`; its most-significant bit selects a procedural texture counterpart (`src/core/types/BrushIndex.hpp`) and is masked only for material/material-group lookups while propagating to every contribution of a mixed brush. The GPU mesher, serialization,
  the Land Brush, the Blender exporter and every existing consumer are unchanged.
- Brush indices with no registered reference resolve to `MaterialMixMode::Direct`
  and shade exactly like the legacy path.
- A brush that resolves to a group or terrain mix costs no additional geometry
  data: only the shared tables grow, and they grow with the palette, not with
  the terrain.
- `MaterialMixManager::uploadIfDirty()` re-uploads only when
  `MaterialMixLibrary::revision()` changes. The steady state performs zero
  writes, and no update invalidates a brush index.

This is also why the design scales to the streamed octree: chunk identity,
octree topology, chunk meshes and the GPU raymarch table are all untouched by a
palette or mixer edit.

---

## Noise system

Both levels sample `mixNoiseArray` (set 0, binding 14): a precomputed,
**seamless** R8 `sampler2DArray` produced by
[`src/render/gpu/resources/NoiseTextureLibrary`](../../services/NoiseTextureLibrary.hpp) from
`src/core/math/TileablePerlinNoise`. Defaults: 256×256 per slice, 8 slices, deterministic
per seed. The built-in library uses exactly those 8 slices
(`kSceneNoiseSliceCount`); groups and mixers may share a slice freely and
decorrelate with their own scale/offset.

The array is created once at bring-up and uploaded once. Nothing regenerates
noise per frame, per chunk or per edit — a mixer edit changes a table entry, not
an image.

`mixNoiseShaped()` (in `shaders/includes/noise/MixNoise.glsl`) is the single
shape function for both levels:

| `GroupMixerSettings` | Shader field | Effect |
|---|---|---|
| `noiseLayer` | `noise.x` | Slice index (clamped against `textureSize(...).z`) |
| `noiseScale` | `noise.y` | World-space frequency |
| `noiseOffset` | `noise.zw` | Per-mixer offset so shared slices never repeat |
| `blendIntensity` | `blend.x` | Overall strength; `0` collapses the mask to the first entry |
| `blendContrast` | `blend.y` | Contrast around the 0.5 midpoint |
| `blendWidth` | `blend.z` | Smoothstep transition band (sharp vs. interpenetrating seams) |
| `octaves` | `blend.w` | 1..4 fBm octaves from the same slice |
| `persistence` | `height.w` | Octave amplitude falloff |
| `heightInfluence/min/max` | `height.xyz` | Optional world-height gate (`mixHeightGate`), applied by the caller |

Two implementation details matter for correctness:

- **Projection.** `mixNoiseProject()` samples the world projection that matches
  the surface orientation — XZ for floors, YZ/XY for walls — so a cliff does not
  stretch the mask and the pattern stays consistent with the triplanar texture
  mapping. It is chunk-independent: world position in, same mask out.
- **Second partition coordinate.** A 3- or 4-way mix needs a second shaped
  coordinate. Instead of uploading another texture, `mixNoiseShaped()` accepts a
  `coordIndex` and offsets the sample position by a fixed irrational-looking
  pair (`37.17`, `-19.31`), decorrelating the two coordinates from one slice.

`src/core/math/NoiseFieldCpu` mirrors the GPU array bit-for-bit and
`MaterialMixEvaluator::shapedNoise()` runs the same shaping, so CPU placement
and the rendered surface agree.

---

## Shader flow

### Where it lives

| File | Role |
|---|---|
| `shaders/includes/noise/MixNoise.glsl` | Binding 14, `mixNoiseProject()`, `mixNoiseShaped()` |
| `shaders/includes/solid/MaterialMixCore.glsl` | GPU record structs, bindings 15–17, `mixEvaluateBrush()` and the level-1/level-2 evaluation, `mixVegetationDensity()`, debug helpers |
| `shaders/includes/solid/MaterialMixSample.glsl` | `CornerMix` + `evaluateCornerMix()`: resolves the mix once and fetches the maps |
| `shaders/includes/solid/SolidSurface.glsl` | Per-corner evaluation, barycentric blend, debug views |
| `shaders/renderer/vegetation/VegetationRenderer.frag` | Blade tint from the terrain material and its group |
| `shaders/computation/vegetation/VegetationPlacement.comp` | Retained GPU placement: same density function |

### `mixEvaluateBrush()`

One call resolves a brush to at most four normalized contributions:

1. `mode == 0` — one contribution: the brush itself, weight 1, scale 1.
2. `mode == 1` — `mixEvaluateGroup(ref.index, ref.primary, ...)` at full
   terrain weight, then `mixNormalize()`.
3. `mode == 2` — evaluate the terrain mixer's level-2 partition, distribute the
   gate-weighted group weights, run each participating group's level-1 mixer,
   then `mixNormalize()`. If every group is empty (a fully disabled mixer) the
   primary material is accumulated as a single fallback contribution instead of
   producing an empty result.

Level-1 weighting inside `mixEvaluateGroup()`:

- The partition comes from `mixPartition(a, b, count, w)` — a smooth 2/3/4-way
  split built from one or two shaped coordinates. Its weights sum to 1 by
  construction, which is what keeps the blend energy-preserving.
- Each variation is scaled by `weight * 2^(2*bias)`.
- The pinned variation is made authoritative: its weight is raised to at least
  `0.5`, every other variation is multiplied by `variationInfluence`, and the
  set is renormalized. The assigned material is therefore always present, and
  `variationInfluence = 0` leaves only the pin.
- `mixHeightGate()` fades the whole group out below `heightMin` and in above
  `heightMax` (influence `0` disables it, which is also the CPU fast path).

`mixAccumulate()` keeps the **four strongest** contributions. The insertion is
deterministic (ties keep the earlier contribution), so identical inputs produce
identical shading on every vendor. `mixNormalize()` renormalizes and guarantees
a single fallback contribution rather than a zero-weight result.

### Per-corner evaluation (`evaluateCornerMix`)

- `mixEvaluateBrush()` is called **once per patch corner**, using the
  undisplaced world position and the geometric normal. This keeps the mask
  consistent across chunk borders and matches the triplanar basis.
- **Albedo blends every contribution.** Each contribution's triplanar /
  projected UVs are the corner's shared UVs multiplied by the contribution's
  `scale` (= the group's `textureScale`). The triplanar UVs themselves stay
  shared: groups differ in scale, not in projection.
- **Procedural geometry and appearance coupling.** Procedural contributions
  evaluated by `proc3EvaluateBrushSampleAndHeightLod()` use the profile's
  continuous 3D coordinate transform (world or local rigid frame) and shared
  final-field normals; their `Proc3Sample.emissive` (lava/crystal profile
  emission) is accumulated weight-proportionally into `CornerMix.emissive`
  alongside Surface Effects emission. Geometry for procedural/Lab fields is
  already weighted per material contribution (`procProceduralBrushGeometry`
  sums `w * h_i` for active Lab entries; `displacementInfluence` sharpens this
  weight as `w^(1+influence)`, always `<= w` so conservative bounds remain
  valid), and effective displacement bounds include asymmetric gains, strength,
  multi-scale/subtype detail and coordinate frequency. Material
  Groups/Terrain Mixers/Texture Mixers continue to weight every contribution
  while the shared field/normal contract keeps seams continuous.
- **Normals** are only sampled for contributions carrying
  `weight >= max(dominantWeight * 0.35, 0.02)` and renormalized afterwards, which
  keeps the mixed path at roughly two normal fetches while albedo still blends
  all four variations. Non-triplanar corners keep the existing screen-space TBN.
- **Roughness and AO** use the dominant contribution only (one fetch each), the
  same optimization the legacy single-material path used.
- Material parameters — `materialFlags`, `roughnessAOParams`, `specularParams`,
  `mappingEnabled`, `reflectionStrength` and the `Foliage`-kind weight — are
  weighted per corner inside `CornerMix` and then **barycentric-blended** across
  the three patch corners by `SolidSurface.glsl`. Rock-to-grass seams therefore
  keep the correct ambient/roughness response instead of inheriting one
  material's constants.
- Debug bookkeeping accumulates the participating group ids/weights, the
  vegetation density vector and the canopy coverage in the same pass, so the
  debug views cost no extra evaluation.

### Corner aliasing

`SolidSurface.glsl` evaluates at most three corners and skips redundant work:

- Uniform patches (the common case) evaluate **once**. A corner whose brush and
  mapping mode equal an already-evaluated corner reuses that `CornerMix`
  (`c1Same`, `c2Same0`, `c2Same1`).
- Corners with zero barycentric weight reuse `c0`, because their output is
  multiplied by zero anyway.

So a legacy or flat patch costs one evaluation, and a real three-material seam
costs at most three, each of which returns at most four contributions.

### Include order

`SolidSurface.glsl` includes `MaterialMixSample.glsl`, which includes
`MaterialMixCore.glsl`, which includes `../noise/MixNoise.glsl`. The solid and
raymarch shading paths and the retained vegetation placement compute shader
therefore share one implementation of the hierarchy — there is no second
spelling of the blend weights.

---

## Vegetation coupling

### Live path: CPU placement, texture-driven blade colour

`app::VegetationSampler::buildVegetationSamples()` produces the immutable
placement buckets consumed by both grass representations: the default
`GrassMode::Sdf` path groups them into SDF-repetition patches in
`SdfVegetationSceneBuilder` (source-material palettes, wind-reactive
`SDF_PRIM_GRASS`), while the legacy/selectable `GrassMode::Bladed` path runs
`grass::placeInstances()` and the bladed renderer described below.

```
OctreeRaymarchTable (surface nodes)
  -> app::VegetationSampler::buildVegetationSamples(): resolveVertexMaterial + sceneGrassBrushMask
       (+ existing n.y >= 0.35 cliff gate)
  -> MaterialVegetationContext::sampleAt(brush, position, normal)
       MaterialMixEvaluator  (same two-level masks as the shader)
       VegetationDistribution (authored rules -> density, tint, forest config)
  -> per-node density factor scales the sample count
  -> grass::placeInstances(...) -> Instance { position, normal, variant,
       rotation, material }
  -> 32-byte GPU instance record
       vec4(position, variant + rotationFraction)
       vec4(normal, float(dominantBrush))
```

- Density is evaluated **once per surface node**, not per blade and not per
  pixel. A grass-to-rock transition therefore thins the field out instead of
  ending at a hard brush boundary.
- `n.y >= 0.35` still keeps cliffs bare, and the dominant-vertex brush test still
  rejects rock/mix faces, so material-driven density thins rather than
  relocates.
- The blade vertex shader reads the material from the instance normal's `.w`
  and passes it to the fragment stage as `VARY_VEG_MATERIAL` (location 27, flat
  `int`).
- The blade fragment shader (`VegetationRenderer.frag`) samples `albedoArray`
  at the tuft's world XZ (`inWorldPos.xz * 0.20`) and divides by the texel
  luminance before clamping, so the adopted hue **preserves luminance**: a dry
  yellow layer yields dry yellow blades and a dark green layer yields dark
  blades. That hue is then multiplied by the owning group's
  `vegetationTint.rgb` (via `mixPrimaryGroup()`), keeping authored grass
  families distinct. **No global green tint is applied.**
- `VegetationRendererDepth.frag` and `ImpostorCapture.frag` declare the same
  `VARY_VEG_MATERIAL` input so the depth and capture pipelines keep matching
  vertex/fragment interfaces (the value is unused in both; the depth pass writes
  every blade fragment and the capture pass bakes the unlit palette colour).

Instance stride remains `kInstanceStride = sizeof(glm::vec4) * 2` = **32 bytes**.
No new per-instance field was added; material rides in the normal's `.w`.

### Tree placement

`GlobalTrees::setVegetationContext()` forwards the same context into
`sceneforest::BuildSettings::vegetation` and `treeimpostor::findBiomeForests()`.
A tree candidate is accepted only when the mixed surface carries a tree density
and `MaterialVegetationContext::treeCandidateAccepted()` passes the group's
`ForestConfiguration` (clearings + clustering). Species pick, spacing, scale and
rotation remain the placement caller's job.

### Retained GPU placement path

`shaders/computation/vegetation/VegetationPlacement.comp` still includes
`MaterialMixCore.glsl`, declares the same bindings 14–17 and applies the same
`mixVegetationDensity()` acceptance test, with the instance record written as
`vec4(pos, variant + rotationFraction)` / `vec4(normal, float(dominantBrush))`.
The pipeline and descriptor layout are built by
`VegetationRenderer::ensurePlacementPipeline()`.

It is **not the live path**: `VegetationRenderer::init()` sets
`useGpuPlacement = false` because terrain no longer has a GPU chunk mesh — the
packed solid pools the dispatch reads no longer contain terrain. The CPU path
above is what renders. The compute path is kept because the density math and the
descriptor layout are the reference implementation for any future GPU placement,
and because the material records it consumes are already bound.

---

## Debug modes

IDs 65–77 are appended after every earlier view so saved mode numbers keep
their meaning. Host-side names live in `src/render/gpu/includes/debug/DebugMode.hpp`;
the shader constants live in `shaders/includes/DebugModes.glsl`; the solid
dispatch is in `SolidSurface.glsl`.

| ID | Name | View |
|---|---|---|
| 65 | `MaterialGroup` | Dominant Material Group of the fragment as a stable hue (`mixGroupDebugColor`, golden-ratio hue per group id; grey = direct material). |
| 66 | `GroupMixerMask` | Level-1 variation weights of the primary group, RGB = first three variations. |
| 67 | `TerrainMixerMask` | Level-2 group partition, RGB = first three participating groups. |
| 68 | `FinalBlendWeights` | The final normalized contributions after both levels, RGB = the three strongest group shares. |
| 69 | `MaterialVariation` | Dominant material index (the specific texture variation), rendered with the same stable-hue palette. |
| 70 | `VegetationGrassDensity` | Grass-tuft density from the mixed surface (grayscale). |
| 71 | `VegetationBushDensity` | Bush / understory density. |
| 72 | `VegetationGroundDensity` | Ground-cover density. |
| 73 | `VegetationTreeDensity` | Tree density. |
| 74 | `VegetationCanopy` | Canopy coverage that attenuates understory growth. |
| 75 | `VegetationType` | Dominant vegetation kind as a flat colour: grass green, bush dark green, ground-cover yellow-green, tree brown. |
| 76 | `ForestCoverage` | Green where the shaded material is one of the Forest Floor Material Group packs (67/68/69) that the OSM woodland brushes paint, dark red outside; the green channel carries the blended coverage so a mixed fragment reads as a blend. Works on both the raster and the raymarch solid path. |
| 77 | `HitLod` | Octree raymarch only: the accepted hit's stored-cell level (`log2(rootSize / hitSize)`) as one hue per level, darkened with depth and hatched for the non-leaf (pruned/stack-exhausted) fallback. Shows the distance LOD gate and `RM_WATER_LOD_SCALE` as flat bands (terrain leaves read as one band, water cells another). |

**Distinguishing mixing bugs from placement bugs.** The density views (70–75)
show exactly the group-compatibility values the placement path consumes, but
they are evaluated from the *shader's* mix. Compare them with the density the
CPU path produced for the same node:

- View 65–69 disagree between the shader and the CPU evaluator (or the mask
  shows a hard, unmixed boundary where a smooth partition is expected) → a
  **mixing** problem: a group's mixer settings, the pin, the noise slice/scale,
  or the uploaded tables.
- Views 70–75 look correct but the visible tufts do not follow them (grass over
  a rock patch, bare ground on a dense zone) → a **placement** problem: the
  node density factor, the grass brush mask, the cliff gate, or the CPU
  evaluator's inputs.
- Views 70–75 are themselves wrong in the same place the shader albedo is wrong
  → mixing; if the shader albedo is right and the visible blades are not, the
  blade tint path (`VARY_VEG_MATERIAL`, `mixPrimaryGroup()`, `vegetationTint`)
  is the suspect.

`mixTerrainGroupWeights()` and `mixGroupVariationWeights()` are the debug-only
helpers behind views 66–68; they re-run one level without the full corner
evaluation and are referenced only by the debug branches, never by the shading
path.

---

## Performance

The hierarchy is not free: a fully mixed corner samples up to four albedo maps
instead of one, and level 2 can run two shaped-noise fetches per level. The
per-corner evaluation cap, the normal cutoff, the dominant-only roughness/AO and
the corner aliasing above are all there to bound that cost.

Measured A/B on the grass test camera, 90 frames, using the built-in A/B switch
(`VULKAN_MATERIAL_MIX=0` collapses both levels to the assigned material by
zeroing `variationInfluence` and both `blendIntensity` values, which keeps the
data path identical and only removes the mixing):

| Metric | `VULKAN_MATERIAL_MIX=0` (legacy) | Mixing enabled | Delta |
|---|---|---|---|
| Solid pass | 8.8 ms | 17.0 ms | +8.2 ms (+93%) |
| Whole frame | 104.4 ms | 112.3 ms | +7.9 ms (+7.6%) |

Reading the numbers:

- The solid pass dominates the delta because that is the only pass whose
  per-fragment shading changed; the frame cost is `solid + everything else`, and
  the rest of the frame (vegetation, sky, post, video) is unchanged.
- The +93% on the solid pass is the worst case: it is the fully mixed path with
  four albedo fetches, two normal fetches (the dominant 35% cutoff above) and up
  to two shaped-noise evaluations per corner. The first measurement, before
  that normal cutoff, was 23.0 ms (+117%); skipping low-weight normal samples
  recovered ~6 ms. Trivial patches that resolve to one contribution cost one
  fetch per map, exactly like before.
- Memory cost is O(palette), not O(terrain): 15 groups × 224 B + 37 mixers ×
  176 B + brushes × 16 B of tables, plus one 256×256×8 R8 noise array. There is
  no per-vertex or per-chunk growth and no generated combined texture.
- The A/B switch is headless and data-only, so it can be used to re-measure any
  change to the mix core without editing shaders.

Practical tuning levers when the solid pass budget matters (in order of effect):
lower `variationInfluence`, fewer `octaves`, narrower `blendWidth`, `Direct`
mode for brushes that do not need a family, and a `variationInfluence` of zero
for decorative groups.

---

## Headless overrides

| Variable | Effect |
|---|---|
| `VULKAN_MATERIAL_MIX=0` | Collapses both levels to the assigned material (A/B cost baseline). |
| `VULKAN_FOREST_DENSITY=sparse\|medium\|dense\|verydense` | Replaces the four forest-bearing groups' `ForestConfiguration` with the named archetype (trees must be enabled). |
| `VULKAN_FOREST_SEED=<uint>` | Sets the deterministic clearing/clustering seed of `MaterialVegetationContext` (default 1337). |
| `VULKAN_TREES_PER_FAMILY=<n>` | Existing forest budget override; works with the material-driven placement. |

---

## Test coverage

`scripts/test_material_mix.sh` builds and runs
[`tests/material_mix_test.cpp`](../../tests/material_mix_test.cpp) with plain
`g++ -std=c++20`. It links only the Vulkan-free sources
(`src/core/math/TileablePerlinNoise.cpp`, `src/core/math/NoiseFieldCpu.cpp`,
`src/geometry/materials/*`, `src/world/scenes/SceneMaterialGroups.cpp`,
`src/world/scenes/SceneVegetationRules.cpp`, `src/world/vegetation/*`) and asserts the invariants
the GPU shader relies on:

- every blend is normalized (energy preserving) at both levels,
- every resolved contribution references an in-range material,
- a direct brush resolves to exactly one contribution,
- `variationInfluence = 0` reproduces the assigned material only,
- both precomputed noise levels are seamless and deterministic,
- `Vertex::brushIndex` is still a single 32-bit field and the GPU records match
  their `static_assert` sizes,
- the material-group → vegetation rule table produces sensible, ordered
  densities,
- forest placement is deterministic and density-ordered,
- every required transition combination (Grass+Sand, Grass+Rock, Grass+Soil,
  Rock+Soil, Soil+Mud, Grass+Forest Floor, Rock+Moss) resolves to two
  participating groups and normalized weights on a synthetic brush,
- LandBrush places mud, mud rocks and every wet material only at or below 6 m
  above the water line, and never classifies the stone-path materials.

Current result: **3847 mix checks + 56004 land-brush checks, 0 failures**.

Shader correctness on the GPU is verified by eye through the debug views above,
plus the usual validation-layer run (`make run-debug`, and
`VULKAN_GPU_ASSISTED=1 make run-debug` for descriptor/bounds checks on the new
bindings).

---

## Explicit Texture Material Mixers (`TextureMix`)

The noise-driven hierarchy is ideal for natural seams, but some authored
surfaces need exact weights (“50% Grass + 50% Sand”, “40% Sand + 35% Grass +
25% Rock”). `TextureMaterialMixer` (`src/geometry/materials/TextureMaterialMixer.hpp`) is a
reusable definition of those weights with **no texture data**: entries are
existing material ids plus normalized weights (≤4). Each entry inherits its
Material Group, vegetation density and tint from the group that owns the
material, so the GPU still samples only the existing texture arrays.

The octree representation does not change: a node stores one `int` brush index.
`MaterialMixLibrary::bindTextureMixer()` allocates a bounded shared brush index
(32 slots in the app) per mixer and writes a `MaterialMixReference` with
`mode == TextureMix`, `index == mixer id`. `MaterialMixCore.glsl` evaluates that
mode from a new shared record at set 0 binding 18; the result is folded into the
same four-contribution `MaterialMixResult`, so albedo/normal/roughness/AO,
triplanar mapping, vegetation density and debug views need no second path.
Because weights are constants, neighbouring nodes and LOD levels see identical
values — transitions come from the existing barycentric corner blend and the
per-contribution weighted procedural geometry relief, not from re-stamping
nodes or changing octree topology.

Consecutive strokes are predictable: when the node already carries a texture
mix, `src/geometry/brushes/brush/TextureMixerBrush` blends the existing weights with the
incoming mixer (default factor 0.5) and registers the combined definition via
`MaterialMixLibrary::getOrCreateTextureMixer()`. Identical combinations share
one record; the mixer budget (128 definitions) bounds the table. Painting over
a normal single-material node replaces its index with the mixer's index.

Memory comparison (per terrain node): an inline `uint32_t[4] + float[4]` would
cost 32 bytes *per node*; the shared mixer table costs 208 bytes *per unique
combination* plus 16 bytes in the existing per-brush reference table — with
hundreds of thousands of nodes and a bounded mixer budget, the shared form is
cheaper and avoids per-node allocations and serialization changes.

CPU vegetation uses the same contributions: `MaterialMixEvaluator` emits the
authored materials with their weights, so `VegetationDistribution::sample()`
applies each group's grass/tree rules proportionally (70/30 grass/sand differs
from 30/70). GPU `mixVegetationDensity()` and `mixPrimaryGroup()` read the
mixer record directly, keeping grass density and blade tint consistent.

`scripts/test_texture_mixer.sh` covers validation, normalization, dedup and
lifetime, consecutive blends, weighted vegetation density and CPU/GPU layout
parity; `scripts/test_material_mix.sh` still passes unchanged.

---

## Noise selection, bump dominance and multi-scale UVs

`GroupMixerSettings::noiseType` selects either the precomputed Perlin fBm slices
(default) or an analytic **Voronoi** F1 mask. Voronoi keeps all of its knobs
per mixer — cell scale, seed jitter, border width and distance metric (Euclidean
or Manhattan) — and reuses the same contrast/width/intensity shaping as Perlin.
`MixNoise.glsl` implements both and `MaterialMixEvaluator::shapedNoise()` mirrors
them; the CPU and GPU formulas use the same hash and smoothstep curves. The editor presents these three options as one **Mixing Function** choice —
Perlin, Voronoi or Bump height — instead of two independent selectors:
`MixerNoiseControls` maps that choice onto the two settings fields and
dispatches to `PerlinMixControls`, `VoronoiMixControls` or `BumpMixControls`, so
only the active function's parameters are shown.

`GroupMixerSettings::blendMode` can select **Bump height** instead of noise. In
that mode the shader samples `heightArray` for every contribution at its own
scaled UVs, applies the material's `bumpMixScale` / `bumpMixBias` /
`bumpMixTransition`, and uses the mixer's `regionCenter` / `regionWidth` /
`bumpInfluence` to decide which texture is visibly higher. This is a
shading-only dominance override: `MaterialMixSampleCpu` weights — and therefore
vegetation density and forest rules — stay driven by the authored mixer.

Corner UV scales are no longer blended before projection. `rmBlendAtHit()`
publishes each unique corner scale through `RmSurfaceBlend::uvScales[3]`;
`shadeSolidSurface()` projects each corner with its own scale and blends the
sampled results barycentrically. Interpolating two different scales before
projection introduced a cross-term (`P · ds/dp`) that compressed or reversed
the pattern inside a triangle and made the texture swim at cell seams.
`fragUV` remains the averaged scale for debug views and displacement.

The Texture Mixer window is a single panel (`src/ui/widgets/mixer/MixerPanel.cpp`).
Its navigator uses the same paginated texture picker as the Textures panel
(three rows per page with page navigation) for **all three mixer families** —
material groups, terrain mixers and explicit texture mixers — each with a live
CPU **mask** thumbnail: black selects the source, white the target and grey is the blend.
The mask comes from the selected Perlin, Voronoi or Bump setting; the panel's
controls change to match that mask type. Each side of the mixer is chosen in a
material selector that shows every material's albedo thumbnail; a side can be a
single texture material or a `MaterialGroup`. Mixers can be created and renamed
in the same panel, and every edit calls `MaterialMixLibrary::touch()`.
The mask preview is a cheap sRGB-space authoring aid, not a pixel-exact render
of the shader result.

The Textures window (`src/ui/widgets/textures/`) has a **Groups** tab for the level-1
`MaterialGroup` records: it creates a group from the currently selected material,
shows every group's weighted albedo preview in one grid, and edits the selected
group's name, variations (material, weight, bias), influence, texture scale,
Mixing Function and vegetation signals. Edits call `MaterialMixLibrary::touch()`.
The former single Textures panel is unchanged as the **Materials** tab
(`src/ui/widgets/textures/MaterialsTab.cpp`).

The legacy baked `TextureMixerWidget` and two-SDF `BrushInterpolationWidget`
were removed; the reusable material mixer UI lives in `src/ui/widgets/mixer/MixerWidget`
with its components in `src/ui/widgets/mixer/components/` (`PerlinMixControls`,
`VoronoiMixControls`, `BumpMixControls`, `MixerNoiseControls` and
`MixerTexturePreview`).

---

## Extension guide

### Add a material

1. Add the layer to `assets/materials/scene.vktextures` (loaded by `sceneTextureTriples()`) and its procedural variables to `assets/materials/scene.vkprocedural` (`src/geometry/materials/SceneMaterialTable.cpp`) —
   the creator, blend and PBR triple must keep the existing layer order, because
   `BrushMap`/`brushLayer()` and the Land Brush palettes index by it.
2. Append it to the owning group's `variations` in
   `src/world/scenes/SceneMaterialGroups.cpp` (max four uploaded; more is reported by
   `validate()`), and add its index to the matching `assignGroup(...)` list so
   the Land Brush pin resolves.
3. If it is a new family, add a `MaterialGroup` and a `setBrushGroup()` entry.

No shader edit, no texture bake, no octree change.

### Add a variation

Append a `var(material, weight, bias)` to the group's list in
`buildSceneMaterialMixLibrary()`. Use `bias` to favour it without reordering,
and `weight` for a permanent share. Keep the total at four per group.

### Add a group

1. `MaterialGroup g; g.name = "..."; g.variations = {...}; g.mixer = mixer(...);`
   then `lib.addGroup(g)` — the returned id is stable and is what vegetation
   rules and terrain mixers reference.
2. Set `variationInfluence`, `textureScale`, `vegetationDensity` and
   `vegetationTint` to the family's intent.
3. Wire brushes with `setBrushGroup(brush, id, primaryMaterial)`.

### Add a terrain mixer

1. Build a `TerrainGroupMixer`, push `TerrainGroupEntry{group, primaryMaterial,
   weight}` for two to four groups, and give it its own `mixer(...)` settings
   (a different noise slice and a wider scale than level 1 reads as terrain
   shape rather than variation breakup).
2. `lib.addTerrainMixer(...)`, then a `MaterialMixDefinition` pointing at it, then
   `setBrushMix(brush, definitionId)` for each brush in the seam.
3. If the seam must keep an existing brush index (as the 33 built-in slots do),
   register it at that index instead of appending.

### Add a vegetation type

1. Append the kind to `VegetationType`
   ([`src/world/vegetation/VegetationType.hpp`](../../vegetation/VegetationType.hpp)) and give it
   a display label wherever the UI lists types.
2. Author `VegetationRule` entries in `src/world/scenes/SceneVegetationRules.cpp`
   (`density`, `minContribution`, `transitionSharpness`, `minSlope`/`maxSlope`,
   height gate, `tint`, `colourInfluence`).
3. Teach the spawner that produces it to consume
   `VegetationSample`. No material-library change is required: the
   rules are data keyed by group id.

The four GPU-side aggregates (`vegetation.xyzw`) stay fixed at
grass/bush/ground/tree; a new type maps onto one of those slots for the density
views and placement, and carries its own species/behaviour on the CPU side.

### Add or retune a forest configuration

`ForestConfiguration` ([`src/world/vegetation/ForestConfiguration.hpp`](../../vegetation/ForestConfiguration.hpp))
is plain data: density, spacing, clustering, canopy coverage, scale/rotation
variation, understory densities, canopy attenuation, clearings, slope gate and
the species list. Attach it to the group's `MaterialVegetationRules::forest` and
`GlobalTrees` picks it up through `MaterialVegetationContext`. Placement is
deterministic per (terrain seed, configuration), so the same inputs reproduce the
same forest. The four archetypes in `sceneForestConfigurations()` are starting
points, not presets.

### After any edit

`MaterialMixLibrary` bumps `revision()` on mutation;
`MaterialMixManager::uploadIfDirty()` rebuilds the three tables. Nothing else
needs to be told — descriptors already point at the buffers, and the noise
array is never rebuilt.

---

## Known limits

- **Blender exporter still bakes legacy pair blends.** `src/world/scenes/export/BlenderExport.cpp`
  cannot evaluate the hierarchy, so it exports the mix definitions' legacy
  source pairs (`sceneMixerDescs()`) and the `fallbackMaterial`. A group with
  more than two authored variations, or a mixer with more than two groups,
  exports as the pinned pair only. See
  [`blender_export.md`](blender_export.md).
- **GPU placement path retained but unused.** `VegetationPlacement.comp` and its
  pipeline stay in the tree and stay correct, but `useGpuPlacement` is forced
  off because the solid packed pools no longer carry terrain geometry. The live
  path is the CPU placement above.
- **Four-variation and four-group budgets.** Groups upload at most four
  variations and terrain mixers at most four groups; `validate()` reports the
  rest. Deeper hierarchies are not supported by design — two levels only.
- **Four-contribution cap per corner.** `mixAccumulate()` keeps the four
  strongest contributions. In a pathological seam where more than four
  variations carry weight, the weakest are dropped (deterministically) and the
  remainder is renormalized.
- **Height gate is a smoothstep, not a curve editor.** Only
  `heightInfluence/min/max` exist; per-material height response is not authored
  in the mixer.
- **`flags` fields are reserved.** `MaterialVariationGpu::flags`,
  `TerrainGroupEntryGpu::flags` and `MaterialMixRefGpu::flags` are uploaded but
  not evaluated yet (future slope/biome gating). They exist so the record layout
  can grow without touching the octree.
- **Vegetation type → GPU density mapping is fixed.** The shader-side density
  vector is grass/bush/ground/tree; a new `VegetationType` has to map onto one
  of the four to appear in the debug views and in GPU placement.
- **No per-pixel material search.** The hierarchy is driven by the brush index;
  a fragment cannot select a family that the brush does not reference.
