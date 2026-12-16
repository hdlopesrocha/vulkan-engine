# GPU procedural textures, brushIndex MSB, Material Groups and Dynamic Materials

A GPU-only procedural material system covering every one of the 113 source
materials in the engine material table, integrated into the existing
`MaterialManager` / `BrushMap` / Material Group / five-array texture
architecture. Every procedural material is a **true volumetric 3D SDF
composition** of four components (primary solid, secondary solid, joint/crevice
and accent) built from rounded boxes, ellipsoids, capsules, hex prisms, tori,
CSG and periodic 3D noise on integer-periodic lattices. The octree raymarcher
evaluates this 3D composition at every world-space march sample as true
union/carve CSG with the base terrain (protruding component solids and carved
joint voids change silhouettes, overhangs, normals and shadows); the solid
shading path evaluates the same composition for world-space albedo,
roughness, AO and component weights.
Component percentages and an organic blend control the composite and how biome
or ground contributions mix. The GPU generator additionally bakes a
representative 3D slice into the existing five texture arrays as preview and
legacy/raster fallback; it never creates texture data on the CPU and the normal
path never reads texture data back to the CPU.

Long-form report: [`procedural_material_generator.tex`](procedural_material_generator.tex).
Widget: `widgets/ProceduralMaterialsWidget.*` (exact title
**Procedural Materials**). Scene type: `dynamic-materials` (display name
**Dynamic Materials**).

---

## Core design

### Procedural brushIndex most-significant bit

The octree still stores one 32-bit `int brushIndex` per vertex. Bit 31 marks a
procedural lookup and bits 0–30 are the normal base brush/material index
(`types/BrushIndex.hpp`, mirror `shaders/includes/BrushIndex.glsl`):

| Definition | Value / behaviour |
|---|---|
| `kProceduralBrushBit` | `0x80000000` |
| `brushBaseIndex(b)` | low 31 bits |
| `makeProceduralBrush(base)` | `base | 0x80000000` |
| `isProceduralBrush(b)` | bit 31 set, excluding the `-1` discard sentinel |
| `isValidBrush(b)` | painted brush, including valid negative procedural indices |
| `kProceduralBrushMapOffset` | `4096` (reserved BrushMap table range) |
| `kProceduralExtraPoolLayers` | `8` appended cache reserve layers |

Loaded-texture indices are unchanged (MSB clear). A procedural brush resolves as
follows:

* `materials[...]`, `materialMixRefs[...]`, `materialGroups[...]`,
  `terrainMixers[...]` and `textureMixers[...]` are always indexed by the base
  index (`brushBaseIndex()` in GLSL, `brushBaseIndex()` in C++ helpers).
* `BrushMap[kProceduralBrushMapOffset + base]` stores `{Image, cacheLayer}`; the
  generator rewrites it when a base material is assigned to a cache slot and
  resets it to the loaded source layer `base` when evicted. Shader
  `brushLayer(brush)` checks the MSB and resolves the procedural cache layer
  through this map; MSB-clear brushes keep the existing per-brush map.
* Land/Normal brush sentinels keep their values; a procedural sentinel
  (`makeProceduralBrush(LAND_BRUSH_INDEX)`) is classified by the same Land
  Brush palette and the MSB is preserved on the classified material.
* Solid tessellation, raymarch prelude/shading, displacement, brush preview,
  vegetation placement and the CPU octree/tessation paths all validate brush
  indices with `isValidBrush`/`brushIsValid` and mask only for material lookups.

### Material Groups are first-class

`mixEvaluateGroup()` propagates the incoming brush's procedural flag to every
variation contribution; terrain mixer fallbacks preserve it; direct groups and
explicit Texture Mixers are handled too. Explicit `TextureMixerEntry::material`
can also carry the MSB itself, allowing a single mixer to blend a loaded entry
and a procedural entry (used by multi-material Test shapes). The CPU mirror
`MaterialMixEvaluator` and validation mask the bit for lookups. When a
procedural brush is prepared, `ProceduralMaterialGenerator::ensureBrush()`
walks the `MaterialMixLibrary` (direct, group variations, terrain mixer groups,
texture mixer entries) and assigns cache slots for every base material the
shader may sample. All 32 distinct variations of the built-in Material Groups
fit simultaneously in the 41-layer cache.

### CPU model and catalogue

| File | Role |
|---|---|
| `services/ProceduralTextureFamily.hpp/.cpp` | 13 families and their subtype name tables |
| `services/ProceduralTextureSettings.hpp/.cpp` | Complete profile struct (colours, structure, imperfections, surface, component percentages/organic mix/3D relief), reset/pack/equality helpers |
| `services/ProceduralTextureCatalog.hpp/.cpp` | 113-entry catalogue in `SceneMaterialTable` order (name, family, default subtype) |
| `vulkan/ssbo/ProceduralTextureParamsGpu.hpp` | 224-byte std430 mirror (`header`, `colorA-D`, `shapeA-D`, `surfaceA-B`, `extraA`, `componentA-B`) |

Every profile exposes: subtype, seed; four colour roles (primary, secondary,
joint/crevice, accent/moss/rust/glaze); colour variation, secondary mix, joint
tint, accent amount; pattern scale/aspect, junction width/depth, detail scale,
warp, erosion, bump amplitude; grain scale, porosity, cracks, moss/lichen,
strata scale, bevel, edge wear, relief; roughness, shininess, metallic look,
wetness, AO strength, micro detail, roughness variation, glaze; macro scale,
fibre scale, cell jitter, hue jitter; and the 3D composition controls:
`primaryFraction`, `secondaryFraction`, `jointFraction`, `accentFraction`
(percentages normalized by the evaluator), `organicBlend` (widens/noises
component boundaries), `sdfRelief` (physical relief depth in metres, scaled by
`relief * bumpAmplitude`) and `sdfEnabled` (master switch for the live 3D SDF
path).

`shaders/includes/procedural/ProceduralSdf.glsl` is the shared seamless 3D
primitive library: periodic 3D gradient noise/fBm (`procTilePerlin3`,
`procTileFbm3`), 3D Voronoi (`procTileVoronoi3`), SDF primitives
(`procSdRoundBox`, `procSdSphere`, `procSdEllipsoid`, `procSdCapsule`,
`procSdVerticalCapsule`, `procSdCylinder`, `procSdTorus`, `procSdHexPrism`,
`procSdHexagon2`), smooth CSG operators (`procOpSmoothUnion`,
`procOpSmoothSubtraction`, `procOpSmoothIntersection`), top-cap helpers and
cavity/AO helpers.

`shaders/includes/procedural/ProceduralMaterial3D.glsl` is the single source of
truth for all 13 families and every subtype. It is pure GLSL 460 with no
bindings, taking the `ProceduralTextureParamsGpu` record by value and a
world-space tile coordinate `q = worldPos * worldUVScale`. Each family computes
a `Proc3Fields` record containing real 3D signed fields:

* **Ground / soil / leaf litter**: continuous periodic 3D wave body plus
  embedded 3D ellipsoid pebbles/clods or flattened leaf cards.
* **Grass**: continuous soil wave field + angled 3D vertical capsules for
  blades.
* **Rock**: strata-modulated periodic 3D wave body, fractured cell-lattice
  cracks and embedded ellipsoid boulders/mineral chunks.
* **Sand**: 3D rippled wave field (periodic in all three axes) plus granular
  ellipsoid pebbles/shells on coarse/pebbled subtypes.
* **Mud**: rounded-box 3D plates with real cell gaps, 3D wave body, embedded
  stones on rocky/clay subtypes and puddle accent biases.
* **Gravel**: one real 3D ellipsoid or rounded angular pebble per cell, sized
  and jittered per cell hash.
* **Masonry**: 3D rounded-box bricks/blocks with interleaved bond lattices
  (along Y each alternating layer shifts by half a brick in both X and Z, so
  junctions are covered by a full brick above and every vertical face reads as
  running bond), recessed mortar joints, rubble/cobble ellipsoids, hex paver
  prisms, corner erosion and raised 3D chips.
* **Tile / roof / ceramic**: rounded-box tiles, cylinder/barrel roof tiles,
  extruded hex prisms, azulejo pattern bosses and opened joints.
* **Wood**: elongated rounded-box planks, anisotropic 3D fibre fields, 3D knots
  (torus/ellipsoid bosses), hex wood prisms and a continuous raw-grain field.
* **Bark**: vertical 3D capsule ridges with furrows, rounded 3D pine plates and
  peeling/cork accent biases.
* **Metal**: brushed 3D streak field, rounded-plate panels, 3D sphere rivets,
  diamond-plate lozenges, corrosion-pit sphere/subtraction carving, mesh
  through-hole box subtraction and greeble bars.
* **Coating / floor**: periodic 3D wave plaster/concrete bodies, cracked
  cell-lattice slabs, asphalt aggregate ellipsoids, flush terrazzo chip
  ellipsoids and pavement-stone rounded boxes.
* **Organic / crystal**: 3D swirling/wavy band fields, soft cellular ellipsoid
  blobs, lava-crust plates with joint fissures, faceted crystal shard
  intersections, marble veins, woven bar unions and ring cross-sections.

Every structural field is wrapped into a component composite:
`Proc3Fields.sdSolid` (negative inside solids, positive in joints/gaps),
`sdAccent` (periodic 3D wave blobs biased into crevices from the accent
percentage and moss amount) and an optional `bump` feature field (rivets, knots,
bosses). Structural geometry uses cheap analytic periodic 3D waves (integer
frequencies, three cross-coupled integer-harmonic sine terms, exact tile wrap)
and 3D SDF primitives so the raymarcher evaluates
the full field per step without texture/hash noise cost; the richer 3D fBm
(`procTileFbm3`) is used for shading detail colour/roughness micro-detail, with
the grain channel using the analytic periodic `proc3Wave1` (one 2-octave fBm
instead of two).
`procMaterial3DField()` returns the signed normalized relief in `[-1,1]`;
`procEvaluateMaterial3D()` additionally resolves the component weights with
`proc3ComponentWeights()`, mixes the four colour roles, roughness, metallic/
wet/glaze response and cavity AO, and exposes the four resolved component
percentages. The explicit percentages set the secondary-solid threshold, the
accent coverage and the joint visibility, while `organicBlend` widens and
noise-perturbs their boundaries. Under Material Groups, Terrain Group Mixers and
explicit Texture Mixers the hierarchical contribution weights multiply these
per-material component mixes, so biome/ground transitions blend organically and
select the correct component percentages per contribution.

**Geometry-only procedural trace and flat octree variants.** The procedural
evaluator is split at compile time for the octree shaders. Trace and march
telemetry define `OCTREE_PROCEDURAL_GEOMETRY_ONLY`: `proc3FamilyFields` emits
only the structural solid/accent SDF and macro values (shading-only bump and
accent-mask writes compiled out), `proc3Fbm`/`Proc3Sample`/`proc3ReliefField`/
`proc3ComponentWeights`/`procMaterial3DField`/`procMaterial3DHeight`/
`procEvaluateMaterial3D` and the scalar `proc3DisplacementMeters`/
`proc3NormalizedHeight` scene helpers are excluded, so the trace never
evaluates shading fBm. The full procedural shading modules (`OctreeRaymarchShade`,
`OctreeRaymarchWaterShade`) keep the complete evaluator and evaluate
`proc3FamilyFields` once per `procEvaluateMaterial3D` call, reusing it for
weights, relief, albedo, roughness and AO. Flat octree modules
(`OctreeRaymarch*Flat.frag.spv`, `-DOCTREE_NO_PROCEDURAL_SDF`) exclude the
procedural include and all `d.procedural`/`proc3*` branches completely and
sample the baked texture arrays; the renderer selects flat modules for
loaded-only frames and procedural shading modules for active procedural
brushes (trace remains flat in Minimal flat because CSG geometry is disabled;
procedural trace is used only when live procedural CSG is active). The
renderer builds flat pipelines eagerly and procedural pipelines lazily, logging
the selected `trace=<flat|procedural> shade=<flat|procedural>` variant once.

`ProceduralMaterialScene.glsl` bridges brush indices and the world-space
profile table (set 0 binding 45), computing `q = worldPos * proc3WorldScale`,
`proc3ReliefMeters()` and the fallback scalar helpers. The octree raymarcher
consumes the procedural material as a **true 3D SDF CSG volume**, not a scalar
displacement/POM offset. With `R = proc3ReliefMeters(profile)` and the material
solid SDF `P(p)` in world metres, the field evaluated in `rmBaseFieldEx()` is:

```
shell   = abs(d_base(p)) - R
add     = min(d_base(p), max(P(p), shell))    // union with solid components
F(p)    = max(add, min(P(p), -shell))         // subtract gap/void components
```

`add` unions real protruding 3D component solid volumes with the base terrain,
clipped to a shell of thickness `R` around the base surface; the second `max`
carves the material's gap/joint void volume to the same depth, creating real
walls, floors, overhangs and silhouette changes. In `rmBaseFieldEx()` the field
is flagged as a CSG field; `rmHitAllowed()`/`rmResolveHitShading()` use the
four-tap combined-field gradient (`rmCsgNormal`) as the true surface normal and
skip the displacement inverse mapping; shadows, water secondary rays, SDF AO
and `rmCanSkipDisplacedChild()` all sample the exact same CSG field. The solid
shading path's `evaluateCornerMix()` evaluates `procEvaluateMaterial3D()` at
the true CSG hit point for each procedural contribution and skips the baked
array fetch, so bricks/mortar/moss/pebbles/leaves have both real geometry and
matching component appearance. The raster TES displacement helper remains a
bounded scalar fallback for non-ray-marched geometry (terrain rendering uses
the octree raymarcher). Surface mapping remains active for loaded textures and
dynamic snow, while the procedural 3D volume uses a world-anchored isotropic
coordinate that is inherently coherent across octree cells and charts.

The live 3D CSG geometry is gated by `Settings::displacementEnabled`. The
default **Minimal** graphics preset sets it (and tessellation) off, so its
primary octree march is a **flat base surface** while the solid shading pass
still evaluates the 3D material for albedo/roughness/AO. **Maximum** enables the
master, restoring true 3D CSG marching; the Raymarch widget's **True
displacement master** or `VULKAN_DISPLACEMENT=1` overrides the preset
(`VULKAN_DISPLACEMENT=0` forces the flat march). `MyApp::preRenderPass()` now
feeds `ProceduralMaterialGenerator::setActiveSceneBrushes()` from the
published raymarch table's raw referenced brush indices
(`OctreeRaymarchTable::activeBrushIndices`, collected while building/splicing
the table). The generator expands procedural brushes and explicit Texture Mixer
entries with per-entry MSB through `MaterialMixLibrary`, with a conservative
all-profile fallback only when unconfigured or an active procedural brush cannot
be resolved. `hasActiveProceduralMaterials()` selects the
full procedural shading modules whenever an active procedural profile is
enabled; `hasActiveSdfMaterials()`/`maxSdfReliefMeters()` gate
`ubo.displacementEnabled`/`displacementMaxBound` and the procedural trace
variant (procedural CSG active). Loaded-only scenes therefore stay on the flat
octree shader variants instead of activating every default profile.

`ProceduralTextureFields.glsl` is now a thin binding-free generator adapter: it
evaluates the same `procEvaluateMaterial3D()` at the canonical slice
`q = (u, v, 0.5)` and returns `ProcTexSample` for the surface -> normal ->
preview compute chain plus the material-picker thumbnail pass. The baked arrays
and thumbnails are therefore previews/fallbacks of the true 3D material, not a
separate 2D pattern definition. `ProceduralPreview.glsl` holds the shared
`kProceduralPreviewNormalScale` slope factor and `procPreviewLighting()` fixed
studio-light/gamma helper used by both `ProceduralTexturePreview.comp` and
`ProceduralTextureThumbnail.comp`.

The 13 families and subtype cadence cover every source texture name:

* **Ground** — soil, dirt, forest floor, leaf litter, wet ground, snow, mossy
  ground, peat.
* **Grass** — lush, dry, short turf, tall, forest.
* **Rock** — stratified, granite, basalt columns, layered sandstone, slate,
  pitted limestone, canyon strata, mossy, wet, chipped boulder.
* **Sand** — dune ripples, fine, coarse beach, wet tidal, pebbled.
* **Mud** — wet smooth, dry cracked, rocky, clay, slurry.
* **Gravel** — rounded pebbles, angular, wet, mixed cobble, fine.
* **Masonry** — running-bond brick, herringbone, basket weave, stacked block,
  rubble, cobblestone, flagstone, concrete block, Portuguese wave paving,
  brick pavers, hex concrete pavers (junction depth/width, mortar tint, brick
  colours, per-brick hue/value jitter, moss in joints, erosion, edge wear,
  shininess, roughness).
* **Tile / Roof / Ceramic** — square, terracotta floor, curved roof, flat roof,
  Japanese roof, wooden roof shingle, blue azulejo, patterned azulejo, hex,
  octagon, glazed quarry, terracotta wall, patchwork accent tile.
* **Wood** — horizontal/vertical planks, parquet, weathered, polished, rough
  timber, shingles, raw continuous wood grain, hex wood tiles.
* **Bark** — furrowed, ridged, smooth, peeling, pine plate, cork, grey
  weathered.
* **Metal / Tech** — brushed, patterned, riveted plates, panels, greeble,
  sci-fi armor/floor/wall, diamond plate, rusted steel, plastic mesh.
* **Coating / Floor** — smooth plaster, rough stucco, cracked plaster,
  asphalt, linoleum, terrazzo, painted concrete, pavement stone, concrete.
* **Organic / Crystal** — swirling/cellular/wavy abstract, flesh, lava crust,
  sapphire crystal, crystal metal, marble vein, plaid abstract, concentric
  rings.

The catalogue defaults are further refined per source texture by authored
palette/scale/surface overrides (for example the basket-weave
`Pavement_Brick_001`, checkerboard `Linoleum_Floor_001`, hexagonal
`Concrete_Blocks_013`/`Wood_012_Tiles`, dry cracked `Mud_001`, patched
`Tiles_028`/`Tiles_027`, patterned azulejo variants, warm wet rocks, teal
Japanese roof tiles and orange/cyan metal plates) so each procedural default
tracks its loaded source texture's look while remaining fully editable.

### GPU generation

```
ProceduralTextureSettings (CPU profile, widget-edited)
  -> packProceduralTextureParameters() -> 224 B record
       -> host-coherent scene table (113 records, set 0 binding 45)
       -> 224 B generator parameter SSBO (compute binding 0)
  -> Stage 1 ProceduralTextureSurface.comp
       procEvaluateMaterial3D(procTex, vec3(uv, 0.5))  [same 3D evaluator]
       -> albedoOut (RGBA8) and surfaceTex (RGBA32F: R height, G roughness,
          B SDF cavity AO)
  -> Stage 2 ProceduralTextureNormal.comp
       wrapped height gradient -> normal; two-radius height cavity combined
       with stored SDF cavity AO -> AO; writes normal/height/roughness/AO
       (the five existing layers)
  -> Stage 3 ProceduralTexturePreview.comp (when selected)
       lit preview from the actual generated layers -> shared RGBA8 preview
  -> Material-picker thumbnail pass ProceduralTextureThumbnail.comp
       one dispatch (z = 113): procEvaluateTexture() centre + 4 wrapped height
       neighbours -> shared normal/cavity + procPreviewLighting() -> 64x64
       RGBA8 image2DArray layer per procedural base
```

Transactions use one Synchronization2 command buffer via
`runSingleTimeCommands()`: host-write→compute barrier; surface dispatch;
storage barrier; normal dispatch; optional preview dispatch; output layer
transitions `GENERAL -> TRANSFER_DST_OPTIMAL`, mip generation and
`SHADER_READ_ONLY_OPTIMAL`; persistent `RGBA32F` intermediate (16 MiB at
1024²), one shared `RGBA8` preview (4 MiB) and the 64x64x113 `RGBA8` thumbnail
array (1.8 MiB). Set 0 bindings: 0 parameter SSBO, 1 `surfaceTex`, 2 albedo,
3 normal, 4 height, 5 roughness, 6 AO, 7 preview image; the thumbnail pass
uses its own two-binding set (0 all 113 profiles, 1 write-only
`image2DArray`). All patterns use integer-frequency periodic noise/Voronoi from
`shaders/includes/noise/ProceduralNoise.glsl` and periodic 3D noise/Voronoi/SDF
primitives from `shaders/includes/procedural/ProceduralSdf.glsl`, keeping every
material seamless and repeatable.

Every field has an effect across families: family-specific evaluators consume
their pattern controls, and a shared final pass applies subtle global micro-
junctions (pattern scale/aspect, junction width/depth, bevel, edge wear, joint
tint), colour variation/secondary mix, accent/moss, erosion, pores, cracks,
strata, fibres, cell/hue jitter, grain/detail and surface response so no
control is a dead field for any texture.

### Cache, throttling and resolution

The generator reuses the 33 legacy mixer array layers (`[113,146)`, already
allocated and unused for sampling because Material Groups/Terrain Group Mixers
are GPU-evaluated) plus 8 appended reserve layers (`[148,156)`). The default
array shape is therefore 156 layers at 1024² (source 113, mixer/cache 33, paint
margin 2, reserve 8). Cache slots are assigned by base material, pinned while
referenced, and LRU-evicted only when the 41-slot cache overflows. Mapping
pairs remain fallback-safe (evicted base falls back to its loaded layer).

`ProceduralMaterialGenerator::update()` coalesces edits (80 ms throttle / 30 ms
settle) and dispatches at most one pending base per frame: profile edits run
surface + normal (+ preview when selected), selection of an already generated
base only re-runs preview, and steady state does no work. The generator owns
one host-visible 224-byte parameter buffer, one host-coherent scene-wide
113-record profile table (25.3 KiB), 41 compute descriptor sets (one per
cache slot, persistent storage layer views), lazily registered sampled-image
ImGui descriptors (`ImGui_ImplVulkan_AddTexture`) for the shared preview and
thumbnails, and
optional 4-query timestamp profiling. `onTextureArraysRecreated()` rebuilds
intermediates/views/descriptors and `regenerateAssignedNow()` regenerates
assigned slots after a resolution change. Resolution follows
`Settings::textureArraySize` (512/1024/2048 selector).

### Existing channels preserved

| Array | Written content |
|---|---|
| `albedoArray` | linear RGB + alpha 1 |
| `normalArray` | encoded `n*0.5+0.5`, neutral `(0.5,0.5,1)` |
| `heightArray` | normalized height in `.r` |
| `roughnessArray` | roughness in `.r` (shininess/glaze/metallic/wetness reduce it) |
| `aoArray` | cavity AO in `.r`, 1 = open |

No extra channel, material kind or PBR model was added. The generated
`roughnessArray` modulates existing specular exponent/shine; `metallic` is
expressed through gloss/roughness response.

---

## Widget (`Procedural Materials`)

`widgets/ProceduralMaterialsWidget.*` borrows the generator, array manager,
`Settings`, brush manager and material-mix library.

* Material selector over all 113 catalogue entries; shows base brush index,
  procedural brush index (`0x80000000 | base`), cache slot, array layer,
  generation status, family/subtype, and Material Group membership with quick
  jump buttons for the group's variants.
* Buttons: **Use as Procedural Brush**, **Use as Loaded Brush**, **Reset to
  Catalogue Defaults**.
* Subtype combo per family and seed control.
* All colour, structure/junction, imperfection/organic and surface-response
  sliders/colour editors listed above.
* **3D SDF Components & Biome Mixing** section: primary/secondary/joint/accent
  percentages, organic mixing, 3D SDF relief depth (metres) and the live 3D SDF
  material toggle.
* Seven preview tabs using actual GPU resources: Combined GPU lit preview
  (generator preview descriptor), Albedo, Normal, Height, Roughness, AO and
  Loaded Albedo (source array layer).
* Resolution selector + profiling: generation/dispatch/preview/eviction
  counters, per-stage GPU timestamps, CPU wall/avg, update latency, intermediate
  and preview bytes, cache slot occupancy.

No restart or scene/terrain rebuild is needed for edits; the same `notifyEdited`
/ `update` path is used headlessly.

---

## Test scene material pickers

The Test scene's default and first dropdown entry is **Cube**
(`TestShape::Cube = 0`): a 128 m `BoxDistanceFunction` stamped with triplanar
mapping and the default Main texture brush (7, `Rough_rock_021`). Its
three-quarter camera pose frames all three visible faces for immediate
loaded/procedural A/B comparison. All pre-existing `TestShape` values keep
their relative order after Cube (their enum index shifts by one).

`scenes/TestShapeMaterials.hpp/.cpp` describes per-shape material roles:
video-only shapes expose none; most shapes expose one **Main texture** (or
**Bark texture** for trees); `GrassSandSphere` and `CompositeBlend` expose two
pickers (**Material A / Material B**) blended through the shared explicit
Texture Mixer. `TestSceneWidget` renders one 4-row paginated thumbnail picker
per role (`ImGuiComponents::PaginatedTexturePicker`, like the Textures panel)
sorted by **base brushIndex id ignoring the MSB**: tile pairs list the loaded
entry (`0x00000000|base`, source albedo layer via
`TextureArrayManager::getImTexture`) and procedural entry (`0x80000000|base`,
GPU-generated by `ProceduralTextureThumbnail.comp` into a 64x64 lit RGBA8
array with a `P` badge) adjacently for quick A/B comparison. Hover shows the
base/name/family/brush; the current-material readout states whether the pick
is the shape default, loaded or procedural; a **Reset Material Picks** button
clears overrides. `MyApp` requests thumbnails when a Test scene loads/switches
and the picker also requests them while visible; profile edits refresh the
array in one dispatch after the edit debounce settles. Picks persist across shape
changes in `MyApp` and are snapshotted into `LoadOptions`/`SceneTab`
(`testMaterialBrushes`, sentinel `kNoTestMaterialOverride = 0x7fffffff`).

`TestObjectCatalog` routes every brush (SimpleBrush, SvgBrush, tree bark,
pattern materials, SDF-Given cube) through `materialBrush(role, default)`.
`MyApp::prepareLoadOptions()` warms procedural picks synchronously
(`ensureBrush(..., true)`), configures per-entry MSB materials for the shared
multi-material mixer, and ensures all group variations before Dynamic
Materials loads. Headless hooks:
`VULKAN_TEST_MATERIAL_BASE`/`VULKAN_TEST_MATERIAL_PROC` and
`VULKAN_TEST_MATERIAL2_BASE`/`VULKAN_TEST_MATERIAL2_PROC`.

---

## Dynamic Materials scene

`scene::kDynamicMaterialsType = "dynamic-materials"`, display name **Dynamic
Materials**. `DynamicMaterialsLoader` derives from `OpenWorldLoader` and sets
`terrainBrushIndex = makeProceduralBrush(LAND_BRUSH_INDEX)` (MSB | 255 =
-2147483393; base 255). Open World still defaults to `-1`, preserving its
original behavior exactly. Dynamic Materials reuses Open World's terrain SDF,
water volume, camera pose, far plane, light preset, weather/environment and
global forest, but the Land Brush classification returns base materials with
the MSB preserved; every terrain surface then samples the procedural cache
layer through the material-group hierarchy. `prepareLoadOptions()` calls
`ensureAllGroupMaterials(true)` before the build so all 32 group variations are
resident on frame 0. No octree or terrain rebuild is needed for widget edits.

---

## Validation

`scripts/test_procedural_materials.sh` runs:

1. CPU test `tests/procedural_material_test.cpp` (224 B layout and
   component offsets, MSB encoding/validity, families/subtypes, all 113
   catalogue entries, default-value sanity including component percentages and
   3D SDF defaults, known mappings, field packing, equality/reset, and the
   Minimal/Maximum preset displacement gates: Minimal ray-marches the flat base
   SDF, Maximum restores tessellation and true displacement / 3D SDF CSG).
2. Headless Test scene loaded vs procedural brick (`base 57`) in the default Cube:
   both load once, validation clean, screenshots differ; the flat trace SPIR-V
   size guard passes; loaded-only stays `trace=flat shade=flat` and never builds
   procedural modules, while procedural Minimal flat selects
   `trace=flat shade=procedural` (live 3D shading with the fast flat march).
   The headless logs also assert the material-picker thumbnail pass ran
   (`[ProceduralMaterials] thumbnails refreshed bases=113 size=64`) and that a
   live profile edit refreshed it again.
   `scripts/bench_procedural_testshape.sh` additionally runs the eight-case
   loaded/procedural × default/fullscreen × Minimal-flat/`VULKAN_DISPLACEMENT=1`
   TestShape matrix with trace/GPU budgets and variant assertions.
3. Live brick parameter edit: no scene rebuild, regenerate ≥2 times via the
   throttled pump.
4. Multi-material Grass/Sand Sphere: procedural entry A + loaded entry B
   through the explicit mixer, validation clean.
5. One representative of all 13 families generated on the GPU.
6. All 113 source textures generated on the GPU including cache eviction.
7. Dynamic Materials scene: procedural LandBrush base 255, all Material Group
   variations generated (≥33 including startup base 0), Open World root budget
   reused, validation clean.

Other env hooks: `VULKAN_PROCEDURAL_TEST_EDIT=brick|color|group|all_families|all_bases|preview|resolution`,
`VULKAN_PROCEDURAL_STATS` (state summary logging).

Representative measurements (AMD RADV Rembrandt, 1024², debug build,
timestamps quantized to ~0.5–1 ms): one 113-family texture generation runs
surface+normal in ~1–7 ms GPU / ~5–10 ms CPU; all 113 bases generate cleanly in
one run (with 72 cache evictions since 41 slots < 113). The 33 Dynamic
Materials group generations complete cleanly before the scene build. Memory:
array allocation 156 layers × 5 maps = 4160 MiB at 1024² (baseline 148 layers
= 3947 MiB; the 8 extra reserve layers add 213 MiB, while 33 mixer layers are
reused rather than added), generator scratch = 16 MiB RGBA32F intermediate +
4 MiB shared preview + 1.8 MiB 64x64x113 thumbnail array; the picker thumbnail
pass is one compute dispatch on first Test-scene request and after settled
profile edits (immediately presented as sampled-image ImGui descriptors).

### Known limitations

* Procedural defaults are authored procedural approximations of each loaded
  source texture (3D SDF geometry class, palette, scale and surface response),
  not pixel-identical copies; every profile remains editable.
* Procedural settings are app-global per base material and are not saved in
  `.scene` bundles; a saved scene keeps its brushIndex (with/without MSB) and
  resolves to the regenerated procedural counterpart.
* The live procedural path is a true 3D SDF CSG volume evaluated per march
  sample and per shaded contribution; the five texture arrays remain a baked
  z=0.5 slice generated from the same 3D evaluator for preview and fallback
  when the live 3D path or global displacement is disabled. Material solid and
  gap components are combined with the base terrain through real union/carve
  CSG inside a bounded shell `|d_base| <= R`; the shell bound is what keeps
  the periodic 3D material from filling empty space away from the surface.
  Components therefore protrude, carve, overhang at their own SDF boundaries
  and change silhouettes/shadows; there is no implicit inverse-height mapping
  or screen-space POM.
* Live 3D CSG field evaluation costs more than a baked texture fetch because
  the material volume and shell composition are evaluated per sample; structural
  geometry uses cheap analytic periodic waves and conservative 8-corner
  Empty/Solid child skipping. Reducing `sdfRelief` (shell thickness/feature
  size), editing component percentages, or disabling the live SDF toggle per
  material trades detail for traversal speed.
* The world-space 3D field uses the per-vertex UV scale as its tile frequency
  (isotropic in metres); changing that scale changes the physical feature size
  and relief wavelength consistently with the loaded texture path. Surface
  mapping is preserved for loaded textures/snow and raster displacement, while
  procedural 3D coordinates are inherently coherent across charts.
* The 41-slot cache fits all 32 Material Group variations plus 9 direct
  textures. Painting more than 41 distinct procedural materials simultaneously
  in one scene evicts the LRU slot (evicted brushes fall back to loaded source
  layers until regenerated).
* The existing five-map channel set is preserved: no separate metallic or
  specular map exists; shininess/metallic/gloss modulate the roughness map and
  existing engine shading.
* Preview is a fixed-light GPU composite of the actual generated maps, not the
  live scene lighting.
* The 128-bit baked grass-blade mask is indexed by base material, so procedural
  grass brushes (MSB set) now seed blades using their base index; group
  vegetation rules remain keyed to the existing groups.
