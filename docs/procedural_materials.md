# GPU procedural textures, brushIndex MSB, Material Groups and Dynamic Materials

A GPU-only procedural texture generator covering every one of the 113 source
materials in the engine material table, integrated into the existing
`MaterialManager` / `BrushMap` / Material Group / five-array texture
architecture. Procedural materials are true seamless 3D SDF-built materials
(volumetric periodic noise/Voronoi fields plus rounded boxes, ellipsoids,
barrels, hex prisms, dome plates and capsule solids on integer-periodic
lattices); the visible top surface and cavity/AO of each solid field are baked
on the GPU into the existing five texture arrays. The generator never creates
texture data on the CPU and the normal path never reads texture data back to
the CPU.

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
| `services/ProceduralTextureSettings.hpp/.cpp` | 40-field profile struct, reset/pack/equality helpers |
| `services/ProceduralTextureCatalog.hpp/.cpp` | 113-entry catalogue in `SceneMaterialTable` order (name, family, default subtype) |
| `vulkan/ssbo/ProceduralTextureParamsGpu.hpp` | 192-byte std430 mirror (`header`, `colorA-D`, `shapeA-D`, `surfaceA-B`, `extraA`) |

Every profile exposes: subtype, seed; four colour roles (primary, secondary,
joint/crevice, accent/moss/rust/glaze); colour variation, secondary mix, joint
tint, accent amount; pattern scale/aspect, junction width/depth, detail scale,
warp, erosion, bump amplitude; grain scale, porosity, cracks, moss/lichen,
strata scale, bevel, edge wear, relief; roughness, shininess, metallic look,
wetness, AO strength, micro detail, roughness variation, glaze; macro scale,
fibre scale, cell jitter, hue jitter.

`shaders/includes/procedural/ProceduralSdf.glsl` is the shared seamless 3D
material library. It provides periodic 3D gradient noise and fBm
(`procTilePerlin3`, `procTileFbm3`, `procSliceFbm`), 3D Voronoi
(`procTileVoronoi3`), SDF primitives (`procSdRoundBox`, `procSdSphere`,
`procSdEllipsoid`, `procSdCapsule`, `procSdVerticalCapsule`, `procSdCylinder`,
`procSdTorus`, `procSdHexPrism`, `procSdHexagon2`), SDF operators
(`procOpSmoothUnion`, `procOpSmoothSubtraction`, `procOpSmoothIntersection`),
analytic top-surface helpers (`procRoundBoxTop`, `procSphereTop`,
`procEllipsoidTop`, `procDomeTop`, `procBarrelTop`, `procHexTop`) and
cavity/AO helpers (`procJointAO`, `procGapAO`, `procSdfOcclusion`).

The family evaluators (`shaders/includes/procedural/ProceduralTextureFields.glsl`)
use these primitives to build real 3D geometry rather than a painted 2D
pattern:

* **Masonry / tile / wood / metal** faces are rounded boxes (real rim bevels
  and recessed joint gaps), roof tiles are half-cylinders (`procBarrelTop`),
  hex tiles are extruded hex prisms (`procSdHexagon2`/`procHexTop`), rivets are
  hemispheres (`procSphereTop`), diamond-plate lozenges are rounded prisms and
  wood/raw grain uses anisotropic 3D fBm (`procTileFbm3`).
* **Rock / sand / gravel / mud / ground / asphalt / concrete** solids are
  periodic lattices of jittered ellipsoid boulders, pebbles, sand grains, clods,
  plates and plates-with-real-cracks; continuous soil/rock/sand bodies use
  depth slices of 3D fBm (`procSliceFbm`), so they vary with depth and remain
  seamless.
* **Grass / bark / foliage** surfaces are capsules/barrels (blades, bark ridges,
  flutes) and lifted flakes; **organic/crystal** materials are domed plates,
  faceted shards, woven bars and ring tori-like ridges.

Each primitive's analytic top cap is the height field and its joint/gap/flank
occlusion is the AO field, so geometry, normal and cavity agree. Every lattice
uses integer cells per tile and every noise wraps by its integer period, so all
materials are exactly repeatable at the texture edge. The visible top surface
and cavity of this volumetric field are baked into the existing height/AO
channels (keeping the texture-array sampling and cache architecture intact)
instead of adding 3D texture arrays or per-pixel material evaluation.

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
  -> packProceduralTextureParameters() -> 192 B parameter SSBO
  -> Stage 1 ProceduralTextureSurface.comp
       evaluates 3D SDF family/subtype + shared micro-junction/erosion/moss/controls
       -> albedoOut (RGBA8) and surfaceTex (RGBA32F: R height, G roughness,
          B SDF cavity AO)
  -> Stage 2 ProceduralTextureNormal.comp
       wrapped height gradient -> normal; two-radius height cavity combined
       with stored SDF cavity AO -> AO; writes normal/height/roughness/AO
       (the five existing layers)
  -> Stage 3 ProceduralTexturePreview.comp (when selected)
       lit preview from the actual generated layers -> shared RGBA8 preview
```

Transactions use one Synchronization2 command buffer via
`runSingleTimeCommands()`: host-write→compute barrier; surface dispatch;
storage barrier; normal dispatch; optional preview dispatch; output layer
transitions `GENERAL -> TRANSFER_DST_OPTIMAL`, mip generation and
`SHADER_READ_ONLY_OPTIMAL`; persistent `RGBA32F` intermediate (16 MiB at
1024²) and one shared `RGBA8` preview (4 MiB). Set 0 bindings: 0 parameter
SSBO, 1 `surfaceTex`, 2 albedo, 3 normal, 4 height, 5 roughness, 6 AO, 7
preview image. All patterns use integer-frequency periodic noise/Voronoi from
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
one host-visible 192-byte parameter buffer, 41 compute descriptor sets (one per
cache slot, persistent storage layer views), one preview sampler set, and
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
Texture Mixer. `TestSceneWidget` renders one combo per role sorted by **base
brushIndex id ignoring the MSB**, listing the loaded entry (`0x00000000|base`)
and procedural entry (`0x80000000|base`) adjacently for quick A/B comparison.
A **Reset Material Picks** button clears overrides. Picks persist across shape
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

1. CPU test `tests/procedural_material_test.cpp` (1889 checks: 192 B layout,
   MSB encoding/validity, families/subtypes, all 113 catalogue entries,
   default-value sanity, known mappings, field packing, equality/reset).
2. Headless Test scene loaded vs procedural brick (`base 57`) in the default Cube:
   both load once, validation clean, screenshots differ.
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
4 MiB shared preview.

### Known limitations

* Procedural defaults are authored procedural approximations of each loaded
  source texture (3D SDF geometry class, palette, scale and surface response),
  not pixel-identical copies; every profile remains editable.
* Procedural settings are app-global per base material and are not saved in
  `.scene` bundles; a saved scene keeps its brushIndex (with/without MSB) and
  resolves to the regenerated procedural counterpart.
* Materials are volumetric 3D SDF fields, but the generator bakes their visible
  top surface and cavity into the existing five 2D texture-array maps at
  generation time rather than ray-marching the field per pixel. Undercuts and
  overhangs of the field are not represented in the baked top surface; this
  keeps the sampling/cache architecture unchanged and generation costs 2–3
  dispatches per material.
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
